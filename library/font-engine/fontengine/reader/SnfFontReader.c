#include "fontengine/reader/SnfFontReader.h"
#include "fontengine/reader/BdfCjk.h"
#include "fontengine/reader/BdfFontReaderInternal.h"

#include <stdlib.h>
#include <string.h>

#define SNF_HEADER_SIZE 108u
#define SNF_GLYPH_SIZE 16u
#define SNF_PROPERTY_SIZE 12u
#define SNF_INK_METRICS_LITTLE_ENDIAN 0x00000008u
#define SNF_INK_METRICS_BIG_ENDIAN 0x10000000u
#define SNF_MAX_BYTES (32u * 1024u * 1024u)
#define SNF_MAX_PROPERTIES 4096u
#define SNF_MAX_STRING_BYTES (1024u * 1024u)

typedef struct SnfGlyph {
    uint32_t codepoint;
    uint32_t bitmap_offset;
    int32_t left, right, advance, ascent, descent;
    uint32_t exists;
} SnfGlyph;

struct FontEngineSnfView {
    uint32_t first_code, last_code, slot_count, glyph_count, property_count;
    uint32_t name_length, little_endian;
    int32_t ascent, descent;
    const unsigned char *bytes;
    uint32_t bitmap_data_offset, bitmap_data_bytes;
    SnfGlyph *glyphs;
    uint32_t *unicode_slots;
    unsigned char name[FONT_ENGINE_READER_NAME_CAPACITY];
};

static uint16_t read16(const unsigned char *bytes, int little_endian)
{
    return little_endian ? (uint16_t)(bytes[0] | ((uint16_t)bytes[1] << 8))
                         : (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t read32(const unsigned char *bytes, int little_endian)
{
    if (little_endian)
        return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) |
               ((uint32_t)bytes[3] << 24);
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int fits(uint64_t offset, uint64_t length, uint64_t total)
{
    return offset <= total && length <= total - offset;
}

static int string_at(const unsigned char *strings, uint32_t length, uint32_t offset,
                     const unsigned char **out_string, uint32_t *out_length)
{
    uint32_t end = offset;
    if (offset >= length)
        return 0;
    while (end < length && strings[end] != 0u)
        ++end;
    if (end == length)
        return 0;
    *out_string = strings + offset;
    *out_length = end - offset;
    return 1;
}

static int map_charset(FontEngineSnfView *view, uint32_t code_page)
{
    uint32_t index;
    if (!code_page) return 1;
    view->unicode_slots = (uint32_t *)calloc(65536u, sizeof(*view->unicode_slots));
    if (!view->unicode_slots) return 0;
    for (index = 0u; index < view->slot_count; ++index) {
        uint32_t code = fe_bdf_codepage_unicode(code_page, (int32_t)view->glyphs[index].codepoint);
        if (view->glyphs[index].exists && code < 65536u && !view->unicode_slots[code])
            view->unicode_slots[code] = index + 1u;
    }
    return 1;
}

static int glyph_index(const FontEngineSnfView *view, uint32_t code, uint32_t *index)
{
    uint32_t column;
    if (view->unicode_slots) {
        if (code >= 65536u || !view->unicode_slots[code]) return 0;
        *index = view->unicode_slots[code] - 1u;
        return 1;
    }
    column = code & 255u;
    if (code < view->first_code || code > view->last_code || column < (view->first_code & 255u) ||
        column > (view->last_code & 255u)) return 0;
    *index = ((code >> 8) - (view->first_code >> 8)) *
             ((view->last_code & 255u) - (view->first_code & 255u) + 1u) +
             column - (view->first_code & 255u);
    return *index < view->slot_count;
}

static int parse_snf(const unsigned char *bytes, uint32_t byte_count, int little_endian,
                     FontEngineSnfView *view)
{
    BdfCharsetState charset;
    uint32_t code_page;
    uint32_t first_column, last_column, first_row, last_row, glyph_bytes;
    uint32_t property_count, string_bytes, glyph_offset, property_offset, string_offset, flags;
    uint32_t index;
    uint64_t rows, columns, glyph_count, rounded_glyph_bytes, expected_end;

    if (byte_count < SNF_HEADER_SIZE || byte_count > SNF_MAX_BYTES || read32(bytes, little_endian) != 4u ||
        read32(bytes + 104u, little_endian) != 4u)
        return 0;
    first_column = read32(bytes + 28u, little_endian);
    last_column = read32(bytes + 32u, little_endian);
    first_row = read32(bytes + 36u, little_endian);
    last_row = read32(bytes + 40u, little_endian);
    property_count = read32(bytes + 44u, little_endian);
    string_bytes = read32(bytes + 48u, little_endian);
    glyph_bytes = read32(bytes + 92u, little_endian);
    glyph_bytes = little_endian ? glyph_bytes & 0x00ffffffu : glyph_bytes >> 8;
    if (first_column > last_column || last_column > 255u || first_row > last_row || last_row > 255u ||
        property_count > SNF_MAX_PROPERTIES || string_bytes > SNF_MAX_STRING_BYTES)
        return 0;
    rows = (uint64_t)last_row - first_row + 1u;
    columns = (uint64_t)last_column - first_column + 1u;
    glyph_count = rows * columns;
    if (glyph_count == 0u || glyph_count > 65536u)
        return 0;
    glyph_offset = SNF_HEADER_SIZE;
    rounded_glyph_bytes = ((uint64_t)glyph_bytes + 3u) & ~(uint64_t)3u;
    if (glyph_count > (UINT64_MAX - glyph_offset) / SNF_GLYPH_SIZE)
        return 0;
    property_offset = glyph_offset + (uint32_t)(glyph_count * SNF_GLYPH_SIZE);
    if (rounded_glyph_bytes > UINT32_MAX - property_offset)
        return 0;
    property_offset += (uint32_t)rounded_glyph_bytes;
    if (property_count > (UINT32_MAX - property_offset) / SNF_PROPERTY_SIZE)
        return 0;
    string_offset = property_offset + property_count * SNF_PROPERTY_SIZE;
    if (!fits(glyph_offset, glyph_count * SNF_GLYPH_SIZE, byte_count) ||
        !fits(glyph_offset + glyph_count * SNF_GLYPH_SIZE, rounded_glyph_bytes, byte_count) ||
        !fits(property_offset, (uint64_t)property_count * SNF_PROPERTY_SIZE, byte_count) ||
        !fits(string_offset, string_bytes, byte_count))
        return 0;
    flags = read32(bytes + 24u, little_endian);
    expected_end = (uint64_t)string_offset + string_bytes;
    if ((little_endian && (flags & SNF_INK_METRICS_LITTLE_ENDIAN) != 0u) ||
        (!little_endian && (flags & SNF_INK_METRICS_BIG_ENDIAN) != 0u))
        expected_end += (glyph_count + 2u) * SNF_GLYPH_SIZE;
    if (expected_end != byte_count)
        return 0;
    view->glyphs = (SnfGlyph *)calloc((size_t)glyph_count, sizeof(*view->glyphs));
    if (view->glyphs == 0)
        return -1;
    view->first_code = first_row * 256u + first_column;
    view->last_code = last_row * 256u + last_column;
    view->slot_count = (uint32_t)glyph_count;
    view->property_count = property_count;
    view->ascent = (int32_t)read32(bytes + 60u, little_endian);
    view->descent = (int32_t)read32(bytes + 56u, little_endian);
    view->little_endian = (uint32_t)little_endian;
    for (index = 0u; index < (uint32_t)glyph_count; ++index) {
        const unsigned char *record = bytes + glyph_offset + index * SNF_GLYPH_SIZE;
        uint32_t packed = read32(record + 12u, little_endian);
        uint32_t bitmap_offset = little_endian ? packed & 0x00ffffffu : packed >> 8;
        uint32_t exists = little_endian ? (packed >> 24) & 1u : (packed >> 7) & 1u;
        SnfGlyph *glyph = &view->glyphs[index];
        if (bitmap_offset > glyph_bytes)
            return 0;
        glyph->codepoint =
            (first_row + index / (uint32_t)columns) * 256u + first_column + index % (uint32_t)columns;
        glyph->bitmap_offset = bitmap_offset;
        glyph->exists = exists;
        if (!exists)
            continue;
        glyph->left = (int16_t)read16(record, little_endian);
        glyph->right = (int16_t)read16(record + 2u, little_endian);
        glyph->advance = (int16_t)read16(record + 4u, little_endian);
        glyph->ascent = (int16_t)read16(record + 6u, little_endian);
        glyph->descent = (int16_t)read16(record + 8u, little_endian);
        if (glyph->right < glyph->left)
            return 0;
        ++view->glyph_count;
    }
    memset(&charset, 0, sizeof(charset));
    for (index = 0u; index < property_count; ++index) {
        const unsigned char *record = bytes + property_offset + index * SNF_PROPERTY_SIZE;
        const unsigned char *name, *value;
        uint32_t name_length, value_length, name_offset, value_offset, indirect;
        name_offset = read32(record, little_endian);
        value_offset = read32(record + 4u, little_endian);
        indirect = read32(record + 8u, little_endian);
        if (indirect > 1u ||
            !string_at(bytes + string_offset, string_bytes, name_offset, &name, &name_length))
            return 0;
        if (indirect == 1u &&
            !string_at(bytes + string_offset, string_bytes, value_offset, &value, &value_length))
            return 0;
        if (indirect == 1u && name_length == 4u && memcmp(name, "FONT", 4u) == 0) {
            if (value_length >= FONT_ENGINE_READER_NAME_CAPACITY)
                value_length = FONT_ENGINE_READER_NAME_CAPACITY - 1u;
            memcpy(view->name, value, value_length);
            view->name_length = value_length;
        }
        if ((name_length == 16u && memcmp(name, "CHARSET_REGISTRY", 16u) == 0) ||
            (name_length == 16u && memcmp(name, "CHARSET_ENCODING", 16u) == 0)) {
            if (!indirect || fe_bdf_read_charset_string(name, name_length, value, value_length, &charset) < 0)
                return 0;
        }
    }
    code_page = fe_bdf_xlfd_codepage(view->name, view->name_length);
    if ((charset.have_registry || charset.have_encoding) && fe_bdf_resolve_charset(&charset, &code_page) < 0)
        return -2;
    return map_charset(view, code_page) ? 1 : -1;
}

FontEngineStatus font_engine_open_snf(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineSnfView **out_view)
{
    FontEngineSnfView *view;
    int result;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count == 0u || byte_count > SNF_MAX_BYTES)
        return FONT_ENGINE_INVALID_ARGUMENT;
    view = (FontEngineSnfView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    result = parse_snf(bytes, byte_count, 1, view);
    if (result == 0) {
        free(view->glyphs);
        memset(view, 0, sizeof(*view));
        result = parse_snf(bytes, byte_count, 0, view);
    }
    if (result != 1) {
        free(view->glyphs);
        free(view->unicode_slots);
        free(view);
        return result == -1 ? FONT_ENGINE_OUT_OF_MEMORY : result == -2 ? FONT_ENGINE_UNSUPPORTED
                                                                         : FONT_ENGINE_INVALID_FONT;
    }
    view->bytes = bytes;
    view->bitmap_data_offset = SNF_HEADER_SIZE + view->slot_count * SNF_GLYPH_SIZE;
    view->bitmap_data_bytes = view->little_endian ? read32(bytes + 92u, 1) & 0x00ffffffu
                                                   : read32(bytes + 92u, 0) >> 8;
    *out_view = view;
    return FONT_ENGINE_OK;
}

void font_engine_close_snf(FontEngineSnfView *view)
{
    if (view != 0) {
        free(view->glyphs);
        free(view->unicode_slots);
        free(view);
    }
}

FontEngineStatus font_engine_snf_info(const FontEngineSnfView *view, FontEngineSnfInfo *out_info)
{
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->first_code = view->first_code;
    out_info->last_code = view->last_code;
    out_info->glyph_slot_count = view->slot_count;
    out_info->glyph_count = view->glyph_count;
    out_info->property_count = view->property_count;
    out_info->name_length = view->name_length;
    out_info->ascent = view->ascent;
    out_info->descent = view->descent;
    out_info->little_endian = view->little_endian;
    memcpy(out_info->name, view->name, view->name_length);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_snf_glyph(const FontEngineSnfView *view, uint32_t codepoint,
                                              FontEngineSnfGlyphInfo *out_info)
{
    uint32_t index;
    const SnfGlyph *glyph;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!glyph_index(view, codepoint, &index))
        return FONT_ENGINE_NOT_FOUND;
    glyph = &view->glyphs[index];
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->codepoint = codepoint;
    out_info->exists = glyph->exists;
    out_info->left_bearing = glyph->left;
    out_info->right_bearing = glyph->right;
    out_info->advance = glyph->advance;
    out_info->ascent = glyph->ascent;
    out_info->descent = glyph->descent;
    return glyph->exists ? FONT_ENGINE_OK : FONT_ENGINE_NOT_FOUND;
}

static int valid_bitmap_format(const FontEngineSnfBitmapFormat *format)
{
    if (format == 0 || format->struct_size < sizeof(*format) ||
        format->version != FONT_ENGINE_SNF_BITMAP_FORMAT_VERSION ||
        (format->bit_order != FONT_ENGINE_SNF_ORDER_MSB_FIRST &&
         format->bit_order != FONT_ENGINE_SNF_ORDER_LSB_FIRST) ||
        (format->byte_order != FONT_ENGINE_SNF_ORDER_MSB_FIRST &&
         format->byte_order != FONT_ENGINE_SNF_ORDER_LSB_FIRST) ||
        (format->glyph_pad != 1u && format->glyph_pad != 2u && format->glyph_pad != 4u &&
         format->glyph_pad != 8u) ||
        (format->scan_unit != 1u && format->scan_unit != 2u && format->scan_unit != 4u) ||
        format->scan_unit > format->glyph_pad)
        return 0;
    return 1;
}

static uint32_t read_bitmap_unit(const unsigned char *bytes, uint32_t byte_count, uint32_t offset,
                                 uint32_t unit_bytes, uint32_t byte_order, int *valid)
{
    uint32_t value = 0u;
    uint32_t index;
    if (offset > byte_count || unit_bytes > byte_count - offset) {
        *valid = 0;
        return 0u;
    }
    if (byte_order == FONT_ENGINE_SNF_ORDER_MSB_FIRST) {
        for (index = 0u; index < unit_bytes; ++index)
            value = (value << 8) | bytes[offset + index];
    } else {
        for (index = 0u; index < unit_bytes; ++index)
            value |= (uint32_t)bytes[offset + index] << (index * 8u);
    }
    return value;
}

FontEngineStatus font_engine_snf_glyph_pixels(
    const FontEngineSnfView *view, uint32_t codepoint,
    const FontEngineSnfBitmapFormat *format, FontEngineSnfGlyphInfo *out_info,
    unsigned char *pixels, uint32_t capacity, uint32_t *out_required)
{
    FontEngineSnfGlyphInfo info;
    const SnfGlyph *glyph;
    uint32_t index, width, height, row_bytes, stride, required, row, column;
    uint32_t unit_bits;
    int valid;
    FontEngineStatus status;

    if (view == 0 || out_info == 0 || out_required == 0 || !valid_bitmap_format(format) ||
        out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = font_engine_snf_glyph(view, codepoint, &info);
    if (status != FONT_ENGINE_OK)
        return status;
    if (!glyph_index(view, codepoint, &index)) return FONT_ENGINE_NOT_FOUND;
    glyph = &view->glyphs[index];
    width = (uint32_t)(glyph->right - glyph->left);
    height = (uint32_t)(glyph->ascent + glyph->descent);
    if (width > 65535u || height > 65535u || (width != 0u && height > 0xffffffffu / width))
        return FONT_ENGINE_INVALID_FONT;
    required = width * height;
    row_bytes = (width + 7u) / 8u;
    stride = (row_bytes + format->glyph_pad - 1u) / format->glyph_pad * format->glyph_pad;
    if (height != 0u && stride > 0xffffffffu / height)
        return FONT_ENGINE_INVALID_FONT;
    if (glyph->bitmap_offset > view->bitmap_data_bytes || stride * height > view->bitmap_data_bytes - glyph->bitmap_offset)
        return FONT_ENGINE_INVALID_FONT;
    *out_required = required;
    *out_info = info;
    if (capacity < required)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    if (required != 0u && pixels == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    unit_bits = format->scan_unit * 8u;
    for (row = 0u; row < height; ++row) {
        const unsigned char *scanline = view->bytes + view->bitmap_data_offset + glyph->bitmap_offset + row * stride;
        for (column = 0u; column < width; ++column) {
            uint32_t unit_index = column / unit_bits;
            uint32_t in_unit = column % unit_bits;
            uint32_t unit, bit;
            valid = 1;
            unit = read_bitmap_unit(scanline, stride, unit_index * format->scan_unit,
                                    format->scan_unit, format->byte_order, &valid);
            bit = format->bit_order == FONT_ENGINE_SNF_ORDER_MSB_FIRST
                      ? unit_bits - 1u - in_unit
                      : in_unit;
            if (!valid)
                return FONT_ENGINE_INVALID_FONT;
            pixels[row * width + column] = ((unit >> bit) & 1u) != 0u ? 255u : 0u;
        }
    }
    return FONT_ENGINE_OK;
}
