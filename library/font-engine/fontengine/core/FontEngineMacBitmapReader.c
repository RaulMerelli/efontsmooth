#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineSfntMacBitmap.h"
#include "fontengine/reader/SfntDirectory.h"
#include "fontengine/reader/SfntFontInfo.h"

#include <math.h>
#include <string.h>

#define TAG(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))
#define MAC_BITMAP_MAX_PIXELS 16777216u
#define MAC_BITMAP_MAX_OUTPUT_BYTES 268435456u

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int16_t read_bes16(const unsigned char *bytes)
{
    return (int16_t)read_be16(bytes);
}

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int range_fits(uint64_t offset, uint64_t length, uint64_t total)
{
    return offset <= total && length <= total - offset;
}

static int sfnt_mac_bitmap_tables(const unsigned char *bytes, uint32_t byte_count,
                                  SfntDirectory *directory, const SfntTable **bloc,
                                  const SfntTable **bdat, const SfntTable **maxp);

static int parse_bitmap_glyph(const unsigned char *bloc, uint32_t bloc_length, const unsigned char *bdat,
                              uint32_t bdat_length, uint32_t glyph_id, uint32_t glyph_count,
                              double target_ppem, FontEngineMacBitmapGlyph *out_glyph)
{
    uint32_t strike_count;
    uint32_t strike_index;
    int found = 0;
    double best_distance = 1.0e300;
    FontEngineMacBitmapGlyph best;
    if (bloc_length < 8u || bdat_length < 4u || read_be32(bloc) != 0x00020000u ||
        read_be32(bdat) != 0x00020000u)
        return -1;
    strike_count = read_be32(bloc + 4u);
    if (strike_count == 0u || strike_count > 128u ||
        !range_fits(8u, (uint64_t)strike_count * 48u, bloc_length))
        return -1;
    memset(&best, 0, sizeof(best));
    for (strike_index = 0u; strike_index < strike_count; ++strike_index) {
        const unsigned char *size_table = bloc + 8u + strike_index * 48u;
        uint32_t array_offset = read_be32(size_table);
        uint32_t array_size = read_be32(size_table + 4u);
        uint32_t subtable_count = read_be32(size_table + 8u);
        uint32_t color_ref = read_be32(size_table + 12u);
        uint16_t first_glyph = read_be16(size_table + 40u);
        uint16_t last_glyph = read_be16(size_table + 42u);
        uint32_t ppem = size_table[45];
        uint32_t bit_depth = size_table[46];
        uint32_t flags = size_table[47];
        uint32_t sub_index;
        int strike_bad = 0;
        if (subtable_count == 0u || subtable_count > 65536u || color_ref != 0u || bit_depth != 1u ||
            (flags & 2u) != 0u || (flags & ~3u) != 0u || first_glyph > last_glyph ||
            last_glyph >= glyph_count || ppem == 0u ||
            !range_fits(array_offset, (uint64_t)subtable_count * 8u, bloc_length) ||
            array_size > bloc_length - array_offset)
            continue;
        for (sub_index = 0u; sub_index < subtable_count; ++sub_index) {
            const unsigned char *entry = bloc + array_offset + sub_index * 8u;
            uint16_t first = read_be16(entry);
            uint16_t last = read_be16(entry + 2u);
            uint32_t relative = read_be32(entry + 4u);
            uint64_t sub_offset = (uint64_t)array_offset + relative;
            uint16_t index_format;
            uint16_t image_format;
            uint32_t image_data_offset;
            uint32_t target;
            uint32_t start;
            uint32_t end;
            uint32_t row_bytes;
            uint32_t width;
            uint32_t height;
            int32_t bearing_x;
            int32_t bearing_y;
            uint32_t advance;
            uint32_t image_length;
            uint32_t bit_packed;
            double distance;
            if (first > last || first < first_glyph || last > last_glyph ||
                !range_fits(sub_offset, 8u, bloc_length) ||
                sub_offset >= (uint64_t)array_offset + array_size) {
                strike_bad = 1;
                break;
            }
            if (glyph_id < first || glyph_id > last)
                continue;
            index_format = read_be16(bloc + (uint32_t)sub_offset);
            image_format = read_be16(bloc + (uint32_t)sub_offset + 2u);
            image_data_offset = read_be32(bloc + (uint32_t)sub_offset + 4u);
            if (index_format == 1u || index_format == 3u) {
                uint32_t entry_bytes = index_format == 1u ? 4u : 2u;
                uint64_t offsets_size = (uint64_t)(last - first + 2u) * entry_bytes;
                uint32_t local = glyph_id - first;
                if (!range_fits(sub_offset + 8u, offsets_size, (uint64_t)array_offset + array_size)) {
                    strike_bad = 1;
                    break;
                }
                if (index_format == 1u) {
                    start = read_be32(bloc + (uint32_t)sub_offset + 8u + local * 4u);
                    end = read_be32(bloc + (uint32_t)sub_offset + 12u + local * 4u);
                } else {
                    start = read_be16(bloc + (uint32_t)sub_offset + 8u + local * 2u);
                    end = read_be16(bloc + (uint32_t)sub_offset + 10u + local * 2u);
                }
                if (end < start) {
                    strike_bad = 1;
                    break;
                }
                target = image_data_offset + start;
                image_length = end - start;
                if (target < image_data_offset || !range_fits(target, image_length, bdat_length)) {
                    strike_bad = 1;
                    break;
                }
                if (image_format == 1u || image_format == 2u) {
                    if (image_length < 5u) {
                        strike_bad = 1;
                        break;
                    }
                    height = bdat[target];
                    width = bdat[target + 1u];
                    bearing_x = (int8_t)bdat[target + 2u];
                    bearing_y = (int8_t)bdat[target + 3u];
                    advance = bdat[target + 4u];
                    target += 5u;
                    image_length -= 5u;
                    bit_packed = image_format == 2u;
                } else if (image_format == 6u || image_format == 7u) {
                    if (image_length < 8u) {
                        strike_bad = 1;
                        break;
                    }
                    height = bdat[target];
                    width = bdat[target + 1u];
                    bearing_x = (int8_t)bdat[target + 2u];
                    bearing_y = (int8_t)bdat[target + 3u];
                    advance = bdat[target + 4u];
                    target += 8u;
                    image_length -= 8u;
                    bit_packed = image_format == 7u;
                } else {
                    continue;
                }
            } else if (index_format == 2u && image_format == 5u) {
                uint32_t image_size;
                uint32_t local = glyph_id - first;
                if (!range_fits(sub_offset + 8u, 12u, (uint64_t)array_offset + array_size)) {
                    strike_bad = 1;
                    break;
                }
                image_size = read_be32(bloc + (uint32_t)sub_offset + 8u);
                height = bloc[(uint32_t)sub_offset + 12u];
                width = bloc[(uint32_t)sub_offset + 13u];
                bearing_x = (int8_t)bloc[(uint32_t)sub_offset + 14u];
                bearing_y = (int8_t)bloc[(uint32_t)sub_offset + 15u];
                advance = bloc[(uint32_t)sub_offset + 16u];
                if (image_size == 0u || (uint64_t)local * image_size > 0xffffffffu) {
                    strike_bad = 1;
                    break;
                }
                start = local * image_size;
                end = start + image_size;
                if (end < start ||
                    !range_fits((uint64_t)image_data_offset + start, image_size, bdat_length)) {
                    strike_bad = 1;
                    break;
                }
                target = image_data_offset + start;
                image_length = image_size;
                bit_packed = 1u;
            } else {
                continue;
            }
            if (width > 4096u || height > 4096u || (uint64_t)width * height > MAC_BITMAP_MAX_PIXELS) {
                strike_bad = 1;
                break;
            }
            row_bytes = (width + 7u) / 8u;
            if ((bit_packed != 0u ? ((uint64_t)width * height + 7u) / 8u : (uint64_t)row_bytes * height) >
                image_length) {
                strike_bad = 1;
                break;
            }
            distance = target_ppem > 0.0 ? (double)ppem - target_ppem : 0.0;
            if (distance < 0.0)
                distance = -distance;
            if (!found || (target_ppem > 0.0 && distance < best_distance) ||
                (target_ppem > 0.0 && distance == best_distance && ppem > best.ppem) ||
                (target_ppem <= 0.0 && ppem > best.ppem)) {
                best.width = width;
                best.height = height;
                best.bearing_x = bearing_x;
                best.bearing_y = bearing_y;
                best.advance = advance;
                best.ppem = ppem;
                best.pixels = bdat;
                best.pixel_offset = target;
                best.row_bytes = row_bytes;
                best.bit_packed = bit_packed;
                best_distance = distance;
                found = 1;
            }
            break;
        }
        if (strike_bad)
            continue;
    }
    if (!found)
        return 0;
    *out_glyph = best;
    return 1;
}

static int sfnt_mac_bitmap_tables(const unsigned char *bytes, uint32_t byte_count,
                                  SfntDirectory *directory, const SfntTable **bloc,
                                  const SfntTable **bdat, const SfntTable **maxp)
{
    if (!fe_sfnt_directory_parse(bytes, byte_count, 0u, directory))
        return 0;
    *bloc = fe_sfnt_directory_find(directory, TAG('b', 'l', 'o', 'c'));
    *bdat = fe_sfnt_directory_find(directory, TAG('b', 'd', 'a', 't'));
    *maxp = fe_sfnt_directory_find(directory, TAG('m', 'a', 'x', 'p'));
    return *bloc != 0 && *bdat != 0 && *maxp != 0 && (*maxp)->length >= 6u;
}

FontEngineStatus font_engine_mac_bitmap_sfnt_open(const unsigned char *bytes, uint32_t byte_count,
                                                         FontEngineMacBitmapSfntView *out_view)
{
    const SfntTable *maxp;
    if (bytes == 0 || out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_view, 0, sizeof(*out_view));
    if (!sfnt_mac_bitmap_tables(bytes, byte_count, &out_view->directory, &out_view->bloc, &out_view->bdat,
                                &maxp))
        return FONT_ENGINE_NOT_FOUND;
    if (read_be32(bytes + out_view->bloc->offset) != 0x00020000u ||
        read_be32(bytes + out_view->bdat->offset) != 0x00020000u)
        return FONT_ENGINE_INVALID_FONT;
    out_view->glyph_count = read_be16(bytes + maxp->offset + 4u);
    if (out_view->glyph_count == 0u)
        return FONT_ENGINE_INVALID_FONT;
    out_view->cmap = fe_sfnt_directory_find(&out_view->directory, TAG('c', 'm', 'a', 'p'));
    out_view->info.glyph_count = (uint16_t)out_view->glyph_count;
    if (!fe_sfnt_cmap_select(&out_view->directory, out_view->cmap, &out_view->info))
        return FONT_ENGINE_INVALID_FONT;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_mac_bitmap_sfnt_view_glyph(const FontEngineMacBitmapSfntView *view,
                                                               uint32_t glyph_id, double target_ppem,
                                                               FontEngineMacBitmapGlyph *out_glyph)
{
    int decoded;
    if (view == 0 || out_glyph == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (glyph_id >= view->glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    decoded = parse_bitmap_glyph(view->directory.bytes + view->bloc->offset, view->bloc->length,
                                 view->directory.bytes + view->bdat->offset, view->bdat->length, glyph_id,
                                 view->glyph_count, target_ppem, out_glyph);
    if (decoded < 0)
        return FONT_ENGINE_INVALID_FONT;
    return decoded == 0 ? FONT_ENGINE_NOT_FOUND : FONT_ENGINE_OK;
}

FontEngineStatus font_engine_mac_bitmap_sfnt_view_map(const FontEngineMacBitmapSfntView *view,
                                                             uint32_t codepoint, double target_ppem,
                                                             uint32_t *out_glyph, uint32_t *out_advance,
                                                             uint32_t *out_ppem)
{
    uint16_t glyph = 0u;
    int mapped;
    FontEngineMacBitmapGlyph bitmap;
    FontEngineStatus status;
    if (view == 0 || out_glyph == 0 || out_advance == 0 || out_ppem == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (view->cmap == 0)
        return FONT_ENGINE_INVALID_FONT;
    mapped = fe_sfnt_cmap_glyph_for_codepoint(&view->directory, &view->info, codepoint, &glyph);
    if (!mapped || glyph == 0u)
        return FONT_ENGINE_NOT_FOUND;
    status = font_engine_mac_bitmap_sfnt_view_glyph(view, glyph, target_ppem, &bitmap);
    if (status != FONT_ENGINE_OK)
        return status;
    *out_glyph = glyph;
    *out_advance = bitmap.advance;
    *out_ppem = bitmap.ppem;
    return FONT_ENGINE_OK;
}

static uint32_t mac_bitmap_max_ppem(const unsigned char *bloc, uint32_t bloc_length)
{
    uint32_t count;
    uint32_t index;
    uint32_t best = 0u;
    if (bloc_length < 8u || read_be32(bloc) != 0x00020000u)
        return 0u;
    count = read_be32(bloc + 4u);
    if (count == 0u || count > 128u || !range_fits(8u, (uint64_t)count * 48u, bloc_length))
        return 0u;
    for (index = 0u; index < count; ++index) {
        const unsigned char *strike = bloc + 8u + index * 48u;
        uint32_t ppem = strike[45];
        if (ppem > best)
            best = ppem;
    }
    return best;
}

static uint16_t mac_bitmap_name_id(const unsigned char *bytes, uint32_t length,
                                   const unsigned char **out_value, uint16_t *out_length)
{
    uint32_t count;
    uint32_t strings;
    uint32_t index;
    uint16_t fallback_length = 0u;
    const unsigned char *fallback = 0;
    uint16_t preferred_length = 0u;
    const unsigned char *preferred = 0;
    if (length < 6u)
        return 0u;
    count = read_be16(bytes + 2u);
    strings = read_be16(bytes + 4u);
    if (count > 4096u || count > (length - 6u) / 12u || strings > length)
        return 0u;
    for (index = 0u; index < count; ++index) {
        const unsigned char *record = bytes + 6u + index * 12u;
        uint16_t platform = read_be16(record);
        uint16_t name_id = read_be16(record + 6u);
        uint16_t size = read_be16(record + 8u);
        uint16_t offset = read_be16(record + 10u);
        uint64_t target = (uint64_t)strings + offset;
        if ((platform != 0u && platform != 3u) || (name_id != 1u && name_id != 16u) || (size & 1u) != 0u ||
            !range_fits(target, size, length) || size == 0u)
            continue;
        if (name_id == 16u && preferred == 0) {
            preferred = bytes + (uint32_t)target;
            preferred_length = size;
        } else if (name_id == 1u && fallback == 0) {
            fallback = bytes + (uint32_t)target;
            fallback_length = size;
        }
    }
    if (preferred != 0) {
        *out_value = preferred;
        *out_length = preferred_length;
        return 16u;
    }
    if (fallback != 0) {
        *out_value = fallback;
        *out_length = fallback_length;
        return 1u;
    }
    return 0u;
}

FontEngineStatus font_engine_mac_bitmap_sfnt_source_info(const unsigned char *bytes,
                                                                uint32_t byte_count,
                                                                FontEngineCachedFace *out_face)
{
    static const uint16_t fallback_name[] = {'A', 'p', 'p', 'l', 'e', ' ', 'b', 'i', 't',
                                             'm', 'a', 'p', ' ', 'S', 'F', 'N', 'T'};
    static const uint16_t regular_name[] = {'R', 'e', 'g', 'u', 'l', 'a', 'r'};
    SfntDirectory directory;
    const SfntTable *bloc;
    const SfntTable *bdat;
    const SfntTable *maxp;
    const SfntTable *name;
    const unsigned char *family_bytes = 0;
    uint16_t family_bytes_length = 0u;
    uint16_t name_id;
    uint32_t units;
    uint32_t index;
    if (bytes == 0 || out_face == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!sfnt_mac_bitmap_tables(bytes, byte_count, &directory, &bloc, &bdat, &maxp))
        return FONT_ENGINE_UNSUPPORTED;
    if (read_be32(bytes + bloc->offset) != 0x00020000u || read_be32(bytes + bdat->offset) != 0x00020000u ||
        read_be16(bytes + maxp->offset + 4u) == 0u)
        return FONT_ENGINE_INVALID_FONT;
    units = mac_bitmap_max_ppem(bytes + bloc->offset, bloc->length);
    if (units == 0u)
        return FONT_ENGINE_INVALID_FONT;
    memset(out_face, 0, sizeof(*out_face));
    out_face->source_kind = FONT_ENGINE_SOURCE_MAC_BITMAP_SFNT;
    out_face->info.struct_size = (uint32_t)sizeof(out_face->info);
    out_face->info.version = FONT_ENGINE_ABI_VERSION;
    out_face->info.face_index = 0u;
    out_face->info.flags = FONT_ENGINE_FACE_INFO_UNICODE | FONT_ENGINE_FACE_INFO_BITMAP;
    out_face->info.units_per_em = (double)units;
    out_face->info.ascent = 0.0;
    out_face->info.descent = 0.0;
    out_face->info.width = 1.0;
    out_face->info.weight = 400u;
    name = fe_sfnt_directory_find(&directory, TAG('n', 'a', 'm', 'e'));
    if (name != 0)
        name_id = mac_bitmap_name_id(bytes + name->offset, name->length, &family_bytes, &family_bytes_length);
    else
        name_id = 0u;
    if (name_id != 0u) {
        uint32_t units_count = family_bytes_length / 2u;
        if (units_count > FONT_ENGINE_READER_NAME_CAPACITY)
            units_count = FONT_ENGINE_READER_NAME_CAPACITY;
        for (index = 0u; index < units_count; ++index)
            out_face->family[index] = read_be16(family_bytes + index * 2u);
        while (units_count != 0u && out_face->family[units_count - 1u] == 0x20u)
            --units_count;
        out_face->family_length = (uint16_t)units_count;
    }
    if (out_face->family_length == 0u) {
        out_face->family_length = (uint16_t)(sizeof(fallback_name) / sizeof(fallback_name[0]));
        memcpy(out_face->family, fallback_name, sizeof(fallback_name));
    }
    out_face->style_length = 7u;
    memcpy(out_face->style, regular_name, sizeof(regular_name));
    for (index = 0u; index < read_be32(bytes + bloc->offset + 4u); ++index) {
        const unsigned char *strike = bytes + bloc->offset + 8u + index * 48u;
        uint32_t ppem = strike[45];
        if (ppem == units) {
            int16_t ascent = read_bes16(strike + 16u);
            int16_t descent = read_bes16(strike + 18u);
            out_face->info.ascent = ascent;
            out_face->info.descent = descent < 0 ? -(double)descent : (double)descent;
            out_face->info.line_gap = 0.0;
            break;
        }
    }
    return FONT_ENGINE_OK;
}
