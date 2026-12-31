#include "fontengine/reader/MacFondReader.h"

#include <stdlib.h>
#include <string.h>

#define MAC_FOND_MIN_BYTES 54u
#define MAC_FOND_MAX_BYTES (16u * 1024u * 1024u)
#define MAC_FOND_MAX_ASSOCIATIONS 4096u

typedef struct MacFondMetrics {
    uint32_t flags;
    uint32_t family_id;
    uint32_t first_character;
    uint32_t last_character;
    uint32_t fond_version;
    uint32_t association_count;
    uint32_t association_offset;
    uint32_t width_table_count;
    uint32_t width_table_offset;
    uint32_t width_entry_bytes;
    uint32_t kern_table_count;
    uint32_t kern_table_offset;
} MacFondMetrics;

struct FontEngineMacFondView {
    const unsigned char *bytes;
    uint32_t byte_count;
    MacFondMetrics metrics;
};

static uint16_t read_be16(const unsigned char *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t read_be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static int range_fits(uint64_t offset, uint64_t length, uint32_t total)
{
    return offset <= total && length <= (uint64_t)total - offset;
}

static int table_offset_fits(uint32_t offset, uint32_t minimum, uint32_t table_end, uint32_t byte_count)
{
    return offset == 0u || (offset >= table_end && range_fits(offset, minimum, byte_count));
}

static int looks_like_other_format(const unsigned char *bytes, uint32_t byte_count)
{
    const int psf1 = byte_count >= 2u && bytes[0] == 0x36u && bytes[1] == 0x04u;
    const int psf2 =
        byte_count >= 4u && bytes[0] == 0x72u && bytes[1] == 0xb5u && bytes[2] == 0x4au && bytes[3] == 0x86u;
    const int vfont = byte_count >= 2570u &&
                      ((bytes[0] == 0x01u && bytes[1] == 0x1eu) || (bytes[0] == 0x1eu && bytes[1] == 0x01u));
    const int amiga_contents =
        byte_count >= 2u && bytes[0] == 0x0fu && (bytes[1] == 0u || bytes[1] == 2u || bytes[1] == 3u);
    const int amiga_strike = byte_count >= 4u && read_be32(bytes) == 0x000003f3u;
    const int amiga_anim =
        byte_count >= 12u && memcmp(bytes, "FORM", 4u) == 0 && memcmp(bytes + 8u, "ANIM", 4u) == 0;
    return psf1 || psf2 || vfont || amiga_contents || amiga_strike || amiga_anim;
}

typedef struct MacFondStyleString {
    const unsigned char *data;
    uint32_t length;
} MacFondStyleString;

static uint32_t fond_style_end(const FontEngineMacFondView *view, uint32_t offset)
{
    uint32_t end = view->byte_count;
    uint32_t width = read_be32(view->bytes + 16u);
    uint32_t kern = read_be32(view->bytes + 20u);
    if (width > offset && width < end)
        end = width;
    if (kern > offset && kern < end)
        end = kern;
    return end;
}

/* Index zero denotes a derived plain face. The first Pascal string is the
   base name and subsequent strings are suffix-index lists or literal suffixes. */
static FontEngineStatus fond_style_strings(const FontEngineMacFondView *view, uint32_t offset,
                                              MacFondStyleString strings[256], uint32_t *out_count)
{
    uint32_t end = fond_style_end(view, offset), cursor, count, i, encoding;
    if (!range_fits(offset, 60u, end))
        return FONT_ENGINE_INVALID_FONT;
    encoding = read_be32(view->bytes + offset + 2u);
    cursor = offset + 60u;
    if (encoding != 0u) {
        if (encoding < 60u || !range_fits(offset, (uint64_t)encoding + 2u, end))
            return FONT_ENGINE_INVALID_FONT;
        end = offset + encoding;
    }
    count = read_be16(view->bytes + offset + 58u);
    if (count == 0u)
        return FONT_ENGINE_INVALID_FONT;
    for (i = 1u; i <= count; ++i) {
        uint32_t length;
        if (!range_fits(cursor, 1u, end))
            return FONT_ENGINE_INVALID_FONT;
        length = view->bytes[cursor++];
        if (!range_fits(cursor, length, end))
            return FONT_ENGINE_INVALID_FONT;
        if (i < 256u) {
            strings[i].data = view->bytes + cursor;
            strings[i].length = length;
        }
        cursor += length;
    }
    *out_count = count;
    return FONT_ENGINE_OK;
}

static FontEngineStatus fond_style_name(const FontEngineMacFondView *view, uint32_t style,
                                           FontEngineMacFondStyleInfo *out_info, unsigned char *name,
                                           uint32_t capacity, uint32_t *out_required)
{
    MacFondStyleString strings[256], selected;
    FontEngineMacFondStyleInfo info;
    FontEngineStatus status;
    uint32_t offset, code, index, count, length, i, pos;
    if (view == 0 || out_info == 0 || out_required == 0 || out_info->struct_size < sizeof(info) ||
        out_info->version != FONT_ENGINE_MAC_FOND_STYLE_ABI_VERSION || style > 0x7fu)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    code = (style & 3u) | ((style >> 1u) & 0x3cu);
    if (code >= 48u)
        return FONT_ENGINE_UNSUPPORTED;
    offset = read_be32(view->bytes + 24u);
    if (offset == 0u)
        return FONT_ENGINE_NOT_FOUND;
    if (view->metrics.width_table_offset != 0u && view->metrics.width_table_offset <= offset &&
        (uint64_t)view->metrics.width_table_offset + 2u +
                (uint64_t)view->metrics.width_table_count * view->metrics.width_entry_bytes >
            offset)
        return FONT_ENGINE_INVALID_FONT;
    status = fond_style_strings(view, offset, strings, &count);
    if (status != FONT_ENGINE_OK)
        return status;
    index = view->bytes[offset + 10u + code];
    if (index > count)
        return FONT_ENGINE_INVALID_FONT;
    length = strings[1].length;
    if (length == 0u || length >= 255u)
        return FONT_ENGINE_INVALID_FONT;
    if (index > 1u) {
        selected = strings[index];
        for (i = 0u; i < selected.length; ++i) {
            uint32_t suffix = selected.data[i];
            if (suffix == 0u || suffix > count || strings[suffix].length >= 255u - length)
                return FONT_ENGINE_INVALID_FONT;
            length += strings[suffix].length;
        }
    }
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_MAC_FOND_STYLE_ABI_VERSION;
    info.font_class = read_be16(view->bytes + offset);
    info.style_code = code;
    info.name_index = index;
    info.plain_fallback = index == 0u;
    *out_info = info;
    *out_required = length;
    if (name == 0 || capacity < length)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    memcpy(name, strings[1].data, strings[1].length);
    pos = strings[1].length;
    if (index > 1u) {
        selected = strings[index];
        for (i = 0u; i < selected.length; ++i) {
            uint32_t suffix = selected.data[i];
            memcpy(name + pos, strings[suffix].data, strings[suffix].length);
            pos += strings[suffix].length;
        }
    }
    return FONT_ENGINE_OK;
}

const FontEngineMacFondStyleAbi *font_engine_mac_fond_style_get_abi(uint32_t requested_version)
{
    static const FontEngineMacFondStyleAbi abi = {(uint32_t)sizeof(FontEngineMacFondStyleAbi),
                                                     FONT_ENGINE_MAC_FOND_STYLE_ABI_VERSION,
                                                     fond_style_name};
    return requested_version == FONT_ENGINE_MAC_FOND_STYLE_ABI_VERSION ? &abi : 0;
}

static int parse_kern_table(const unsigned char *bytes, uint32_t offset, uint32_t end,
                            MacFondMetrics *metrics)
{
    uint32_t count, cursor, index;
    metrics->kern_table_count = 0u;
    metrics->kern_table_offset = 0u;
    if (offset == 0u)
        return 1;
    if (!range_fits(offset, 2u, end))
        return 0;
    count = (uint32_t)read_be16(bytes + offset) + 1u;
    if (count > MAC_FOND_MAX_ASSOCIATIONS)
        return 0;
    cursor = offset + 2u;
    for (index = 0u; index < count; ++index) {
        uint32_t pairs;
        if (!range_fits(cursor, 4u, end))
            return 0;
        pairs = read_be16(bytes + cursor + 2u);
        cursor += 4u;
        if (!range_fits(cursor, (uint64_t)pairs * 4u, end))
            return 0;
        cursor += pairs * 4u;
    }
    metrics->kern_table_count = count;
    metrics->kern_table_offset = offset;
    return 1;
}

static FontEngineStatus parse_fond(const unsigned char *bytes, uint32_t byte_count,
                                      MacFondMetrics *metrics)
{
    uint32_t width_offset;
    uint32_t kerning_offset;
    uint32_t style_offset;
    uint32_t association_end;
    uint32_t association_bytes;

    if (bytes == 0 || metrics == 0 || byte_count < MAC_FOND_MIN_BYTES || byte_count > MAC_FOND_MAX_BYTES ||
        looks_like_other_format(bytes, byte_count))
        return FONT_ENGINE_INVALID_FONT;
    width_offset = read_be32(bytes + 16u);
    kerning_offset = read_be32(bytes + 20u);
    style_offset = read_be32(bytes + 24u);
    metrics->flags = read_be16(bytes);
    metrics->family_id = read_be16(bytes + 2u);
    metrics->first_character = read_be16(bytes + 4u);
    metrics->last_character = read_be16(bytes + 6u);
    metrics->fond_version = read_be16(bytes + 50u);
    metrics->association_count = (uint32_t)read_be16(bytes + 52u) + 1u;
    if (metrics->family_id > 32767u || metrics->first_character > metrics->last_character ||
        metrics->association_count > MAC_FOND_MAX_ASSOCIATIONS)
        return FONT_ENGINE_INVALID_FONT;
    association_bytes = metrics->association_count * 6u;
    association_end = MAC_FOND_MIN_BYTES + association_bytes;
    if (!range_fits(MAC_FOND_MIN_BYTES, association_bytes, byte_count) ||
        !table_offset_fits(width_offset, 2u, association_end, byte_count) ||
        !table_offset_fits(kerning_offset, 4u, association_end, byte_count) ||
        !table_offset_fits(style_offset, 58u, association_end, byte_count))
        return FONT_ENGINE_INVALID_FONT;
    metrics->association_offset = MAC_FOND_MIN_BYTES;
    metrics->width_table_count = 0u;
    metrics->width_table_offset = 0u;
    metrics->width_entry_bytes = 0u;
    if (width_offset != 0u) {
        const uint32_t width_count = (uint32_t)read_be16(bytes + width_offset) + 1u;
        const uint64_t width_entry_bytes =
            ((uint64_t)metrics->last_character - metrics->first_character + 4u) * 2u;
        const uint64_t width_table_bytes = 2u + (uint64_t)width_count * width_entry_bytes;
        if (width_count > MAC_FOND_MAX_ASSOCIATIONS ||
            !range_fits(width_offset, width_table_bytes, byte_count))
            return FONT_ENGINE_INVALID_FONT;
        metrics->width_table_count = width_count;
        metrics->width_table_offset = width_offset;
        metrics->width_entry_bytes = (uint32_t)width_entry_bytes;
    }
    if (style_offset != 0u) {
        const uint32_t encoding_offset = read_be32(bytes + style_offset + 2u);
        if (encoding_offset != 0u &&
            (encoding_offset < 58u || !range_fits((uint64_t)style_offset + encoding_offset, 2u, byte_count)))
            return FONT_ENGINE_INVALID_FONT;
    }
    if (kerning_offset != 0u) {
        uint32_t end = byte_count;
        if (width_offset == kerning_offset || style_offset == kerning_offset)
            return FONT_ENGINE_INVALID_FONT;
        if (width_offset > kerning_offset && width_offset < end)
            end = width_offset;
        if (style_offset > kerning_offset && style_offset < end)
            end = style_offset;
        if (!parse_kern_table(bytes, kerning_offset, end, metrics))
            return FONT_ENGINE_INVALID_FONT;
    } else {
        metrics->kern_table_count = 0u;
        metrics->kern_table_offset = 0u;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_open_mac_fond(const unsigned char *bytes, uint32_t byte_count,
                                                  FontEngineMacFondView **out_view)
{
    FontEngineMacFondView *view;
    FontEngineStatus status;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    view = (FontEngineMacFondView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    status = parse_fond(bytes, byte_count, &view->metrics);
    if (status != FONT_ENGINE_OK) {
        free(view);
        return status;
    }
    view->bytes = bytes;
    view->byte_count = byte_count;
    *out_view = view;
    return FONT_ENGINE_OK;
}

void font_engine_close_mac_fond(FontEngineMacFondView *view)
{
    free(view);
}

FontEngineStatus font_engine_mac_fond_info(const FontEngineMacFondView *view,
                                                  FontEngineMacFondInfo *out_info)
{
    FontEngineMacFondInfo info;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.flags = view->metrics.flags;
    info.family_id = view->metrics.family_id;
    info.first_character = view->metrics.first_character;
    info.last_character = view->metrics.last_character;
    info.fond_version = view->metrics.fond_version;
    info.association_count = view->metrics.association_count;
    info.width_table_count = view->metrics.width_table_count;
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_mac_fond_association(const FontEngineMacFondView *view, uint32_t index,
                                                         FontEngineMacFondAssociation *out_info)
{
    FontEngineMacFondAssociation info;
    const unsigned char *entry;
    uint16_t resource_id;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->metrics.association_count)
        return FONT_ENGINE_NOT_FOUND;
    entry = view->bytes + view->metrics.association_offset + index * 6u;
    resource_id = read_be16(entry + 4u);
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.point_size = read_be16(entry);
    info.style = read_be16(entry + 2u);
    info.resource_id = resource_id >= 0x8000u ? (int32_t)resource_id - 65536 : resource_id;
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_mac_fond_width_entry(const FontEngineMacFondView *view, uint32_t index,
                                                         FontEngineMacFondWidthInfo *out_info,
                                                         uint16_t *widths, uint32_t capacity,
                                                         uint32_t *out_required)
{
    FontEngineMacFondWidthInfo info;
    const unsigned char *entry;
    uint32_t width_count;
    uint32_t width_index;
    if (view == 0 || out_info == 0 || out_required == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    if (view->metrics.width_table_count == 0u || index >= view->metrics.width_table_count)
        return FONT_ENGINE_NOT_FOUND;
    width_count = view->metrics.last_character - view->metrics.first_character + 2u;
    entry = view->bytes + view->metrics.width_table_offset + 2u + index * view->metrics.width_entry_bytes;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.style = read_be16(entry);
    info.width_count = width_count;
    info.unused_word = read_be16(entry + view->metrics.width_entry_bytes - 2u);
    *out_info = info;
    *out_required = width_count;
    if (widths == 0 || capacity < width_count)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    for (width_index = 0u; width_index < width_count; ++width_index)
        widths[width_index] = read_be16(entry + 2u + width_index * 2u);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_mac_fond_kern_entry(const FontEngineMacFondView *view, uint32_t index,
                                                        FontEngineMacFondKernInfo *out_info,
                                                        FontEngineMacFondKernPair *pairs,
                                                        uint32_t capacity, uint32_t *out_required)
{
    FontEngineMacFondKernInfo info;
    const unsigned char *entry;
    uint32_t cursor, current, count, pair;
    if (view == 0 || out_info == 0 || out_required == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    if (index >= view->metrics.kern_table_count)
        return FONT_ENGINE_NOT_FOUND;
    cursor = view->metrics.kern_table_offset + 2u;
    for (current = 0u; current < index; ++current)
        cursor += 4u + (uint32_t)read_be16(view->bytes + cursor + 2u) * 4u;
    entry = view->bytes + cursor;
    count = read_be16(entry + 2u);
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.style_count = view->metrics.kern_table_count;
    info.style = read_be16(entry);
    info.pair_count = count;
    *out_info = info;
    *out_required = count;
    if (count != 0u && (pairs == 0 || capacity < count))
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    for (pair = 0u; pair < count; ++pair) {
        const unsigned char *record = entry + 4u + pair * 4u;
        uint16_t width = read_be16(record + 2u);
        pairs[pair].first_code = record[0];
        pairs[pair].second_code = record[1];
        /* Apple Tech Note 26 recommends treating implausibly negative 4.12 values
           as sign and magnitude; the version field alone is unreliable. */
        if (width >= 0x8000u && width < 0x8fffu)
            pairs[pair].width_4_12 = -(int32_t)(width & 0x7fffu);
        else
            pairs[pair].width_4_12 = width >= 0x8000u ? (int32_t)width - 65536 : (int32_t)width;
    }
    return FONT_ENGINE_OK;
}
