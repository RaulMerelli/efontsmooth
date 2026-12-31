#include "fontengine/reader/DwfFontReaderInternal.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define DWF_HEADER_SIZE 84u
#define DWF_MAX_DIMENSION 4096u

static void initialize_font(DwfParsedFont *font, uint32_t variant, uint32_t name_length, uint32_t width,
                            uint32_t height)
{
    memset(font, 0, sizeof(*font));
    font->variant = variant;
    font->fixed_width = 1u;
    font->name_offset = 0x60u;
    font->name_length = name_length;
    font->font_width = (int32_t)width;
    font->font_height = (int32_t)height;
}

static int parse_single_glyph(const unsigned char *bytes, uint32_t byte_count, DwfParsedFont *font)
{
    const uint32_t name_length = fe_dwf_read_le16(bytes, 6u);
    uint32_t field, record, record_size, width, height, stride, bitmap_size, bitmap_offset;
    int32_t left, right, advance, ascent, descent;
    DwfGlyphRecord glyph;
    if (byte_count < 0x60u || name_length == 0 || name_length > byte_count - 0x60u)
        return 0;
    field = 0x60u + name_length + 0x30u;
    if (!fe_dwf_range_fits(field, 8u, byte_count))
        return 0;
    record = fe_dwf_read_le32(bytes, field);
    record_size = fe_dwf_read_le32(bytes, field + 4u);
    if (record < 0xb0u || !fe_dwf_range_fits(record, 15u, byte_count) ||
        fe_dwf_read_le16(bytes, record) != 4u || fe_dwf_read_le16(bytes, record + 2u) != 0xffffu)
        return 0;
    left = fe_dwf_read_signed_le16(bytes, record + 4u);
    right = fe_dwf_read_signed_le16(bytes, record + 6u);
    advance = fe_dwf_read_signed_le16(bytes, record + 8u);
    ascent = fe_dwf_read_signed_le16(bytes, record + 10u);
    descent = fe_dwf_read_signed_le16(bytes, record + 12u);
    width = (uint32_t)(right - left);
    height = (uint32_t)(ascent + descent);
    if (right <= left || ascent + descent <= 0 || advance < 0 || width != fe_dwf_read_le16(bytes, 0x16u) ||
        height != fe_dwf_read_le16(bytes, 0x14u) || width > DWF_MAX_DIMENSION || height > DWF_MAX_DIMENSION)
        return 0;
    stride = (width + 7u) / 8u;
    bitmap_size = stride * height;
    bitmap_offset = record + 15u;
    if (!fe_dwf_range_fits(bitmap_offset, bitmap_size, byte_count) || record_size != 15u + bitmap_size ||
        bitmap_offset + bitmap_size != byte_count)
        return 0;
    initialize_font(font, FE_DWF_VARIANT_COMPX10, name_length, width, height);
    font->ascent = ascent;
    font->descent = descent;
    memset(&glyph, 0, sizeof(glyph));
    glyph.codepoint = 0u;
    glyph.bitmap_offset = bitmap_offset;
    glyph.bitmap_size = bitmap_size;
    glyph.bit_format = FE_DWF_BITS_ROW_MSB;
    glyph.width = (int32_t)width;
    glyph.height = (int32_t)height;
    glyph.bearing_x = left;
    glyph.bearing_y = ascent;
    glyph.advance = advance;
    return fe_dwf_add_glyph(font, &glyph);
}

int fe_dwf_parse_compx10(const unsigned char *bytes, uint32_t byte_count, DwfParsedFont *out_font)
{
    const uint32_t marker = bytes[0x54u];
    const uint32_t glyph_count = fe_dwf_read_le32(bytes, 0x4cu);
    const uint32_t first_code = fe_dwf_read_le32(bytes, 0x44u);
    const uint32_t font_height = fe_dwf_read_le16(bytes, 0x14u);
    const uint32_t name_length = fe_dwf_read_le16(bytes, 6u);
    uint32_t best_offsets[256];
    uint32_t table;
    uint32_t last_table;
    uint32_t declared_table = 0u;
    uint32_t best_count = 0u;
    uint32_t i;
    if (byte_count < 0x60u || marker < 4u || marker > 6u || glyph_count == 0 || glyph_count > 256u ||
        first_code > 255u || glyph_count > 256u - first_code || glyph_count * 2u > byte_count)
        return 0;
    if (glyph_count == 1u)
        return parse_single_glyph(bytes, byte_count, out_font);
    if (font_height == 0 || font_height > DWF_MAX_DIMENSION || name_length == 0 ||
        name_length > byte_count - 0x60u || ((marker == 4u || marker == 5u) && bytes[0x60u] == '-'))
        return 0;
    last_table = byte_count - glyph_count * 2u;
    if (last_table > 0x1000u)
        last_table = 0x1000u;
    /* Compiled X11 fonts declare the index after a property string. */
    for (table = DWF_HEADER_SIZE; table <= last_table && table <= byte_count - 9u; ++table) {
        const uint32_t start = fe_dwf_read_le32(bytes, table + 1u);
        const uint32_t length = fe_dwf_read_le32(bytes, table + 5u);
        if (bytes[table] == 0 && start == table + 9u && start <= byte_count && length == byte_count - start &&
            fe_dwf_range_fits(start, glyph_count * 2u, byte_count)) {
            declared_table = start;
            break;
        }
    }
    for (table = DWF_HEADER_SIZE; table <= last_table; ++table) {
        uint32_t base_adjustment;
        if (declared_table != 0u && table != declared_table)
            continue;
        for (base_adjustment = 0u; base_adjustment <= 2u; base_adjustment += 2u) {
            uint32_t offsets[256];
            uint32_t populated = 0u;
            uint32_t previous_end = 0u;
            int candidate_valid = 1;
            if (declared_table != 0u && base_adjustment != 0u)
                continue;
            for (i = 0u; i < glyph_count; ++i) {
                const uint32_t offset = fe_dwf_read_le16(bytes, table + i * 2u);
                uint32_t target, width, ascent, descent, height, bitmap_size;
                offsets[i] = UINT_MAX;
                if (offset == 0 || offset == 0xffffu)
                    continue;
                target = table + base_adjustment + offset;
                if (target < table + glyph_count * 2u || target > byte_count - 5u) {
                    candidate_valid = 0;
                    break;
                }
                width = bytes[target + 1u];
                ascent = bytes[target + 3u];
                descent = bytes[target + 4u];
                height = ascent + descent;
                bitmap_size = (width * height + 7u) / 8u;
                if (bytes[target] != 0u || width == 0 || width > 256u || height == 0 || height > 256u ||
                    (marker != 6u && height != font_height) || bitmap_size > byte_count - target - 5u) {
                    candidate_valid = 0;
                    break;
                }
                if (populated != 0u && target < previous_end) {
                    candidate_valid = 0;
                    break;
                }
                previous_end = target + 5u + bitmap_size;
                offsets[i] = target;
                ++populated;
            }
            if (!candidate_valid)
                continue;
            if (populated > best_count) {
                best_count = populated;
                memcpy(best_offsets, offsets, glyph_count * sizeof(best_offsets[0]));
            }
        }
    }
    if (best_count < (glyph_count < 2u ? glyph_count : 2u))
        return 0;
    initialize_font(out_font, FE_DWF_VARIANT_COMPX10, name_length, fe_dwf_read_le16(bytes, 0x16u),
                    font_height);
    if ((uint32_t)out_font->font_width > DWF_MAX_DIMENSION)
        return 0;
    for (i = 0u; i < glyph_count; ++i) {
        const uint32_t target = best_offsets[i];
        DwfGlyphRecord glyph;
        const uint32_t width = target == UINT_MAX ? 0u : bytes[target + 1u];
        const uint32_t advance = target == UINT_MAX ? 0u : bytes[target + 2u];
        const uint32_t ascent = target == UINT_MAX ? 0u : bytes[target + 3u];
        const uint32_t descent = target == UINT_MAX ? 0u : bytes[target + 4u];
        uint32_t next = byte_count, bitmap_size;
        uint32_t j;
        if (target == UINT_MAX)
            continue;
        memset(&glyph, 0, sizeof(glyph));
        glyph.codepoint = first_code + i;
        glyph.bitmap_offset = target + 5u;
        bitmap_size = (width * (ascent + descent) + 7u) / 8u;
        for (j = i + 1u; j < glyph_count; ++j)
            if (best_offsets[j] != UINT_MAX) {
                next = best_offsets[j];
                break;
            }
        /* Some compiled fonts pad the metric header to an even byte. */
        if (next - glyph.bitmap_offset == bitmap_size + 1u)
            ++glyph.bitmap_offset;
        glyph.bitmap_size = bitmap_size;
        glyph.bit_format = FE_DWF_BITS_STREAM_LSB;
        glyph.width = (int32_t)width;
        glyph.height = (int32_t)(ascent + descent);
        glyph.bearing_y = (int32_t)ascent;
        glyph.advance = (int32_t)advance;
        if (!fe_dwf_add_glyph(out_font, &glyph))
            return 0;
        if ((int32_t)width > out_font->font_width)
            out_font->font_width = (int32_t)width;
        if ((int32_t)ascent > out_font->ascent)
            out_font->ascent = (int32_t)ascent;
        if ((int32_t)descent > out_font->descent)
            out_font->descent = (int32_t)descent;
        if (out_font->glyph_count > 1u &&
            glyph.advance != out_font->glyphs[out_font->glyph_count - 2u].advance)
            out_font->fixed_width = 0u;
    }
    return 1;
}
