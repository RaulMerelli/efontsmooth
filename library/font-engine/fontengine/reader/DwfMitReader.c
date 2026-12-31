#include "fontengine/reader/DwfFontReaderInternal.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define DWF_MAX_DIMENSION 4096u

static int compare_u32(const void *left, const void *right)
{
    const uint32_t a = *(const uint32_t *)left;
    const uint32_t b = *(const uint32_t *)right;
    return a < b ? -1 : a > b ? 1 : 0;
}

static uint16_t read_be16(const unsigned char *bytes, uint32_t offset)
{
    return (uint16_t)(((uint16_t)bytes[offset] << 8) | bytes[offset + 1u]);
}

static int find_property(const unsigned char *bytes, uint32_t byte_count, uint32_t *out_end)
{
    static const unsigned char property[] = "Public domain font.";
    uint32_t offset;
    for (offset = 0u; offset + sizeof(property) <= byte_count; ++offset) {
        if (memcmp(bytes + offset, property, sizeof(property) - 1u) == 0) {
            uint32_t end = offset + (uint32_t)sizeof(property) - 1u;
            while (end < byte_count && bytes[end] != 0u)
                ++end;
            if (end < byte_count && byte_count - end >= 9u) {
                *out_end = end;
                return 1;
            }
        }
    }
    return 0;
}

static void init_font(DwfParsedFont *font, const unsigned char *bytes, uint32_t byte_count)
{
    const uint32_t name_length = fe_dwf_read_le16(bytes, 6u);
    memset(font, 0, sizeof(*font));
    font->variant = FE_DWF_VARIANT_MIT_X11;
    font->fixed_width = 1u;
    font->font_height = fe_dwf_read_le16(bytes, 0x14u);
    font->font_width = fe_dwf_read_le16(bytes, 0x16u);
    if (byte_count >= 0x60u && name_length != 0u && name_length <= byte_count - 0x60u) {
        font->name_offset = 0x60u;
        font->name_length = name_length;
    }
}

static int add_mit_glyph(DwfParsedFont *font, uint32_t codepoint, uint32_t bitmap_offset,
                         uint32_t bitmap_size, uint32_t bit_format, int32_t left, int32_t right,
                         int32_t advance, int32_t ascent, int32_t descent)
{
    DwfGlyphRecord glyph;
    memset(&glyph, 0, sizeof(glyph));
    glyph.codepoint = codepoint;
    glyph.bitmap_offset = bitmap_offset;
    glyph.bitmap_size = bitmap_size;
    glyph.bit_format = bit_format;
    glyph.width = right - left;
    glyph.height = ascent + descent;
    glyph.bearing_x = left;
    glyph.bearing_y = ascent;
    glyph.advance = advance;
    if (glyph.width < 0 || glyph.height < 0 || !fe_dwf_add_glyph(font, &glyph))
        return 0;
    if (glyph.width > font->font_width)
        font->font_width = glyph.width;
    if (ascent > font->ascent)
        font->ascent = ascent;
    if (descent > font->descent)
        font->descent = descent;
    if (font->glyph_count > 1u && glyph.advance != font->glyphs[font->glyph_count - 2u].advance)
        font->fixed_width = 0u;
    return 1;
}

static int parse_indexed_layout(const unsigned char *bytes, uint32_t byte_count, uint32_t data_end,
                                uint32_t first_code, uint32_t glyph_count, const uint32_t *offsets,
                                const uint32_t *records, uint32_t record_count, uint32_t metric_bytes,
                                int wide, DwfParsedFont *out_font)
{
    DwfParsedFont candidate;
    uint32_t i;
    init_font(&candidate, bytes, byte_count);
    for (i = 0u; i < glyph_count; ++i) {
        const uint32_t record = offsets[i];
        uint32_t rec_index, next, bitmap_length, row_bytes, width, height;
        uint32_t bitmap_offset, bit_format;
        int32_t left, right, advance, ascent, descent;
        uint64_t row_size, packed_size;
        int last_record, row_padded, tightly_packed;
        if (record == UINT_MAX)
            continue;
        for (rec_index = 0u; rec_index < record_count && records[rec_index] != record; ++rec_index) {
        }
        next = rec_index + 1u == record_count ? data_end : records[rec_index + 1u];
        last_record = rec_index + 1u == record_count;
        if (next <= record || next - record < metric_bytes)
            return 0;
        if (wide) {
            left = fe_dwf_read_signed_le16(bytes, record);
            right = fe_dwf_read_signed_le16(bytes, record + 2u);
            advance = fe_dwf_read_signed_le16(bytes, record + 4u);
            ascent = fe_dwf_read_signed_le16(bytes, record + 6u);
            descent = fe_dwf_read_signed_le16(bytes, record + 8u);
        } else {
            left = fe_dwf_read_signed8(bytes, record);
            right = fe_dwf_read_signed8(bytes, record + 1u);
            advance = fe_dwf_read_signed8(bytes, record + 2u);
            ascent = fe_dwf_read_signed8(bytes, record + 3u);
            descent = fe_dwf_read_signed8(bytes, record + 4u);
        }
        width = (uint32_t)(right - left);
        height = (uint32_t)(ascent + descent);
        if (right <= left || ascent + descent <= 0 || width > DWF_MAX_DIMENSION ||
            height > DWF_MAX_DIMENSION || advance < 0)
            return 0;
        row_bytes = (width + 7u) / 8u;
        row_size = (uint64_t)row_bytes * height;
        packed_size = ((uint64_t)width * height + 7u) / 8u;
        bitmap_length = next - record - metric_bytes;
        row_padded = row_size <= bitmap_length &&
                     (bitmap_length - row_size <= 1u || (last_record && row_size == packed_size));
        tightly_packed = packed_size <= bitmap_length && (bitmap_length - packed_size <= 1u || last_record);
        if (!row_padded && !tightly_packed)
            return 0;
        bitmap_offset = record + metric_bytes;
        bit_format = row_padded ? FE_DWF_BITS_ROW_MSB_PADDED : FE_DWF_BITS_STREAM_MSB;
        if (!add_mit_glyph(&candidate, first_code + i, bitmap_offset, bitmap_length, bit_format, left, right,
                           advance, ascent, descent))
            return 0;
    }
    if (candidate.glyph_count == 0u)
        return 0;
    *out_font = candidate;
    return 1;
}

static int parse_indexed(const unsigned char *bytes, uint32_t byte_count, DwfParsedFont *out_font)
{
    const uint32_t first_code = fe_dwf_read_le32(bytes, 0x44u);
    const uint32_t last_code = fe_dwf_read_le32(bytes, 0x4cu);
    const uint32_t glyph_count = last_code - first_code + 1u;
    uint32_t property_end, table_start, data_length, data_end, table_end, i;
    uint32_t offsets[256], records[256], record_count = 0u;
    DwfParsedFont best_font;
    uint32_t best_count = 0u;
    static const uint32_t metric_sizes[2] = {5u, 10u};
    if (first_code > last_code || last_code > 255u || !find_property(bytes, byte_count, &property_end))
        return 0;
    table_start = fe_dwf_read_le32(bytes, property_end + 1u);
    data_length = fe_dwf_read_le32(bytes, property_end + 5u);
    if (table_start < 84u || table_start > byte_count || data_length > byte_count - table_start)
        return 0;
    data_end = table_start + data_length;
    if (!fe_dwf_range_fits(table_start, glyph_count * 2u, data_end))
        return 0;
    table_end = table_start + glyph_count * 2u;
    for (i = 0u; i < glyph_count; ++i) {
        const uint32_t relative = fe_dwf_read_le16(bytes, table_start + i * 2u);
        const uint64_t target = (uint64_t)table_start + relative;
        offsets[i] = UINT_MAX;
        if (relative == 0u || relative == 0xffffu)
            continue;
        if (target < table_end || target >= data_end)
            return 0;
        offsets[i] = (uint32_t)target;
        records[record_count++] = (uint32_t)target;
    }
    if (record_count == 0u)
        return 0;
    qsort(records, record_count, sizeof(records[0]), compare_u32);
    {
        uint32_t unique_count = 0u;
        for (i = 0u; i < record_count; ++i)
            if (unique_count == 0u || records[i] != records[unique_count - 1u])
                records[unique_count++] = records[i];
        record_count = unique_count;
    }
    for (i = 0u; i < 2u; ++i) {
        DwfParsedFont candidate;
        if (parse_indexed_layout(bytes, byte_count, data_end, first_code, glyph_count, offsets, records,
                                 record_count, metric_sizes[i], i == 1u, &candidate) &&
            candidate.glyph_count > best_count) {
            best_count = candidate.glyph_count;
            best_font = candidate;
        }
    }
    if (best_count == 0u)
        return 0;
    *out_font = best_font;
    return 1;
}

static int parse_unindexed(const unsigned char *bytes, uint32_t byte_count, DwfParsedFont *out_font)
{
    const uint32_t glyph_count = fe_dwf_read_le32(bytes, 0x4cu);
    uint32_t table_limit, table, best_score = 0u;
    uint32_t best_offsets[256], best_sizes[256];
    if (bytes[0x54u] != 5u || glyph_count == 0u || glyph_count > 256u || glyph_count * 2u > byte_count)
        return 0;
    table_limit = byte_count - glyph_count * 2u;
    if (table_limit > 0x1000u)
        table_limit = 0x1000u;
    for (table = 84u; table <= table_limit; ++table) {
        const uint32_t data_start = table + glyph_count * 2u + 2u;
        uint32_t offsets[256], bitmap_sizes[256], records[256], record_count = 0u, i, score = 0u;
        if (data_start > byte_count)
            continue;
        for (i = 0u; i < glyph_count; ++i) {
            const uint32_t value = read_be16(bytes, table + i * 2u);
            const int64_t target = (int64_t)table - 18 + value;
            offsets[i] = UINT_MAX;
            bitmap_sizes[i] = 0u;
            if (value == 0u || target < data_start || target > (int64_t)byte_count - 6)
                continue;
            offsets[i] = (uint32_t)target;
            records[record_count++] = (uint32_t)target;
        }
        qsort(records, record_count, sizeof(records[0]), compare_u32);
        {
            uint32_t unique_count = 0u;
            for (i = 0u; i < record_count; ++i)
                if (unique_count == 0u || records[i] != records[unique_count - 1u])
                    records[unique_count++] = records[i];
            record_count = unique_count;
        }
        for (i = 0u; i < glyph_count; ++i) {
            const uint32_t record = offsets[i];
            uint32_t index, next, width, stride, size;
            if (record == UINT_MAX)
                continue;
            for (index = 0u; index < record_count && records[index] != record; ++index) {
            }
            next = index + 1u == record_count ? byte_count : records[index + 1u];
            width = bytes[record];
            stride = (width + 7u) / 8u;
            if (next <= record + 6u || width == 0u || width > DWF_MAX_DIMENSION)
                continue;
            size = next - record - 6u;
            if (stride == 0u || size < stride || size % stride != 0u || size / stride > DWF_MAX_DIMENSION)
                continue;
            bitmap_sizes[i] = size;
            ++score;
        }
        if (score > best_score) {
            best_score = score;
            memcpy(best_offsets, offsets, glyph_count * sizeof(offsets[0]));
            memcpy(best_sizes, bitmap_sizes, glyph_count * sizeof(bitmap_sizes[0]));
        }
    }
    if (best_score < (glyph_count / 2u > 8u ? glyph_count / 2u : 8u))
        return 0;
    init_font(out_font, bytes, byte_count);
    for (table = 0u; table < glyph_count; ++table) {
        const uint32_t record = best_offsets[table];
        const uint32_t size = best_sizes[table];
        const uint32_t width = record == UINT_MAX ? 0u : bytes[record];
        const uint32_t stride = (width + 7u) / 8u;
        DwfGlyphRecord glyph;
        if (record == UINT_MAX || size == 0u)
            continue;
        memset(&glyph, 0, sizeof(glyph));
        glyph.codepoint = table;
        glyph.bitmap_offset = record + 6u;
        glyph.bitmap_size = size;
        glyph.bit_format = FE_DWF_BITS_ROW_MSB_MIRRORED;
        glyph.width = (int32_t)width;
        glyph.height = (int32_t)(size / stride);
        glyph.bearing_y = bytes[record + 2u];
        glyph.advance = bytes[record + 1u];
        if (!fe_dwf_add_glyph(out_font, &glyph))
            return 0;
        if (glyph.width > out_font->font_width)
            out_font->font_width = glyph.width;
        if (glyph.bearing_y > out_font->ascent)
            out_font->ascent = glyph.bearing_y;
        if (out_font->glyph_count > 1u &&
            glyph.advance != out_font->glyphs[out_font->glyph_count - 2u].advance)
            out_font->fixed_width = 0u;
        if ((int32_t)(size / stride) > out_font->font_height)
            out_font->font_height = (int32_t)(size / stride);
    }
    return out_font->glyph_count != 0u;
}

int fe_dwf_parse_mit_x11(const unsigned char *bytes, uint32_t byte_count, DwfParsedFont *out_font)
{
    if (parse_indexed(bytes, byte_count, out_font))
        return 1;
    return parse_unindexed(bytes, byte_count, out_font);
}
