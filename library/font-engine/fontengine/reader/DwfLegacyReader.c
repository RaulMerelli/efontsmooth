#include "fontengine/reader/DwfFontReaderInternal.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define DWF_MAX_DIMENSION 4096u

typedef struct DwfMetric {
    uint32_t codepoint;
    uint32_t bitmap_offset;
    uint32_t bitmap_size;
    int32_t left;
    int32_t right;
    int32_t advance;
    int32_t ascent;
    int32_t descent;
} DwfMetric;

static int compare_u32(const void *left, const void *right)
{
    const uint32_t a = *(const uint32_t *)left;
    const uint32_t b = *(const uint32_t *)right;
    return a < b ? -1 : a > b ? 1 : 0;
}

static void initialize_font(DwfParsedFont *font, uint32_t variant, const unsigned char *bytes,
                            uint32_t byte_count)
{
    const uint32_t name_length = fe_dwf_read_le16(bytes, 6u);
    memset(font, 0, sizeof(*font));
    font->variant = variant;
    font->fixed_width = 1u;
    font->font_height = fe_dwf_read_le16(bytes, 0x14u);
    font->font_width = fe_dwf_read_le16(bytes, 0x16u);
    if (name_length != 0u && name_length <= byte_count - 0x60u) {
        font->name_offset = 0x60u;
        font->name_length = name_length;
    }
}

static int append_metric(DwfParsedFont *font, const DwfMetric *metric, uint32_t bit_format)
{
    DwfGlyphRecord glyph;
    memset(&glyph, 0, sizeof(glyph));
    glyph.codepoint = metric->codepoint;
    glyph.bitmap_offset = metric->bitmap_offset;
    glyph.bitmap_size = metric->bitmap_size;
    glyph.bit_format = bit_format;
    /* A combining glyph may have ink and a zero advance. */
    glyph.width = metric->right - metric->left;
    glyph.height = metric->ascent + metric->descent;
    glyph.bearing_x = metric->left;
    glyph.bearing_y = metric->ascent;
    glyph.advance = metric->advance;
    if (!fe_dwf_add_glyph(font, &glyph))
        return 0;
    if (glyph.width > font->font_width)
        font->font_width = glyph.width;
    if (metric->ascent > font->ascent)
        font->ascent = metric->ascent;
    if (metric->descent > font->descent)
        font->descent = metric->descent;
    if (font->glyph_count > 1u && glyph.advance != font->glyphs[font->glyph_count - 2u].advance)
        font->fixed_width = 0u;
    return 1;
}

int fe_dwf_parse_terminal(const unsigned char *bytes, uint32_t byte_count, DwfParsedFont *out_font)
{
    const uint32_t name_length = fe_dwf_read_le16(bytes, 6u);
    const uint32_t name_end = 0x60u + name_length;
    uint32_t terminator;
    uint32_t best_score = 0u;
    DwfParsedFont best_font;
    if (byte_count < 0x60u || fe_dwf_read_le32(bytes, 0x44u) != 0u ||
        fe_dwf_read_le32(bytes, 0x4cu) != 253u || name_length > byte_count - 0x60u || name_end >= byte_count)
        return 0;
    memset(&best_font, 0, sizeof(best_font));
    for (terminator = name_end; terminator <= byte_count - 9u && terminator <= 0x1000u; ++terminator) {
        const uint32_t table_start = fe_dwf_read_le32(bytes, terminator + 1u);
        const uint32_t data_length = fe_dwf_read_le32(bytes, terminator + 5u);
        const uint32_t offset_base = table_start + 2u;
        uint32_t glyph_offsets[253];
        uint32_t record_starts[253];
        DwfMetric parsed[253];
        uint32_t record_count = 0u;
        uint32_t parsed_count = 0u;
        uint32_t i;
        if (bytes[terminator] != 0u || table_start != terminator + 9u ||
            data_length != byte_count - table_start || table_start > byte_count - 2u ||
            !fe_dwf_range_fits(offset_base, 253u * 2u, byte_count))
            continue;
        for (i = 0u; i < 253u; ++i) {
            const uint32_t relative = fe_dwf_read_le16(bytes, offset_base + i * 2u);
            const uint64_t metric_offset = (uint64_t)offset_base + relative;
            glyph_offsets[i] = UINT_MAX;
            if (relative == 0u || relative == 0xffffu ||
                metric_offset < (uint64_t)offset_base + 253u * 2u + 2u || metric_offset > byte_count - 3u)
                continue;
            glyph_offsets[i] = (uint32_t)metric_offset - 2u;
            record_starts[record_count++] = glyph_offsets[i];
        }
        if (record_count < 8u)
            continue;
        qsort(record_starts, record_count, sizeof(record_starts[0]), compare_u32);
        {
            uint32_t unique_count = 0u;
            for (i = 0u; i < record_count; ++i)
                if (unique_count == 0u || record_starts[i] != record_starts[unique_count - 1u])
                    record_starts[unique_count++] = record_starts[i];
            record_count = unique_count;
        }
        for (i = 0u; i < 253u; ++i) {
            const uint32_t record = glyph_offsets[i];
            uint32_t unique_index;
            uint32_t next;
            DwfMetric metric;
            int32_t width, height;
            if (record == UINT_MAX)
                continue;
            for (unique_index = 0u; unique_index < record_count && record_starts[unique_index] != record;
                 ++unique_index) {
            }
            next = unique_index + 1u == record_count ? byte_count : record_starts[unique_index + 1u];
            if (next < record + 5u)
                continue;
            metric.codepoint = i + 1u;
            metric.left = fe_dwf_read_signed8(bytes, record);
            metric.right = fe_dwf_read_signed8(bytes, record + 1u);
            metric.advance = fe_dwf_read_signed8(bytes, record + 2u);
            metric.ascent = fe_dwf_read_signed8(bytes, record + 3u);
            metric.descent = fe_dwf_read_signed8(bytes, record + 4u);
            width = metric.right - metric.left;
            height = metric.ascent + metric.descent;
            metric.bitmap_offset = record + 5u;
            metric.bitmap_size = next - metric.bitmap_offset;
            if (width < 0 || height < 0 || (uint32_t)width > DWF_MAX_DIMENSION ||
                (uint32_t)height > DWF_MAX_DIMENSION || metric.advance < 0 ||
                ((uint64_t)(uint32_t)width * (uint32_t)height + 7u) / 8u != metric.bitmap_size)
                continue;
            parsed[parsed_count++] = metric;
        }
        if (parsed_count < 8u || (uint64_t)parsed_count * 100u < (uint64_t)record_count * 95u ||
            parsed_count <= best_score)
            continue;
        initialize_font(&best_font, FE_DWF_VARIANT_TERMINAL, bytes, byte_count);
        for (i = 0u; i < parsed_count; ++i)
            if (!append_metric(&best_font, &parsed[i], FE_DWF_BITS_STREAM_LSB))
                return 0;
        best_score = parsed_count;
    }
    if (best_score == 0u)
        return 0;
    *out_font = best_font;
    return 1;
}

static int parse_legacy_layout(const unsigned char *bytes, uint32_t byte_count, uint32_t data_end,
                               uint32_t first_code, uint32_t glyph_count, const uint32_t *offsets,
                               const uint32_t *records, uint32_t record_count, uint32_t metric_bytes,
                               int wide, DwfParsedFont *out_font)
{
    DwfMetric parsed[256];
    uint32_t parsed_count = 0u;
    uint32_t i;
    for (i = 0u; i < glyph_count; ++i) {
        const uint32_t record = offsets[i];
        uint32_t index, next;
        DwfMetric metric;
        int32_t width, height;
        uint64_t bitmap_size;
        if (record == UINT_MAX)
            continue;
        for (index = 0u; index < record_count && records[index] != record; ++index) {
        }
        next = index + 1u == record_count ? data_end : records[index + 1u];
        if (next <= record || next - record < metric_bytes)
            continue;
        metric.codepoint = first_code + i;
        metric.bitmap_offset = record + metric_bytes;
        metric.bitmap_size = next - metric.bitmap_offset;
        if (wide) {
            metric.left = fe_dwf_read_signed_le16(bytes, record);
            metric.right = fe_dwf_read_signed_le16(bytes, record + 2u);
            metric.advance = fe_dwf_read_signed_le16(bytes, record + 4u);
            metric.ascent = fe_dwf_read_signed_le16(bytes, record + 6u);
            metric.descent = fe_dwf_read_signed_le16(bytes, record + 8u);
        } else {
            metric.left = fe_dwf_read_signed8(bytes, record);
            metric.right = fe_dwf_read_signed8(bytes, record + 1u);
            metric.advance = fe_dwf_read_signed8(bytes, record + 2u);
            metric.ascent = fe_dwf_read_signed8(bytes, record + 3u);
            metric.descent = fe_dwf_read_signed8(bytes, record + 4u);
        }
        width = metric.right - metric.left;
        height = metric.ascent + metric.descent;
        bitmap_size =
            ((uint64_t)(uint32_t)(width < 0 ? 0 : width) * (uint32_t)(height < 0 ? 0 : height) + 7u) / 8u;
        if (width < 0 || height < 0 || (uint32_t)width > DWF_MAX_DIMENSION ||
            (uint32_t)height > DWF_MAX_DIMENSION || metric.advance < 0)
            continue;
        if (bitmap_size != metric.bitmap_size) {
            if (bitmap_size + 1u != metric.bitmap_size)
                continue;
            ++metric.bitmap_offset;
            --metric.bitmap_size;
        }
        parsed[parsed_count++] = metric;
    }
    if (parsed_count == 0u || (uint64_t)parsed_count * 100u < (uint64_t)record_count * 95u)
        return 0;
    initialize_font(out_font, FE_DWF_VARIANT_LEGACY, bytes, byte_count);
    for (i = 0u; i < parsed_count; ++i)
        if (!append_metric(out_font, &parsed[i], FE_DWF_BITS_STREAM_LSB))
            return 0;
    return 1;
}

int fe_dwf_parse_legacy(const unsigned char *bytes, uint32_t byte_count, DwfParsedFont *out_font)
{
    const uint32_t first_code = fe_dwf_read_le32(bytes, 0x44u);
    const uint32_t last_code = fe_dwf_read_le32(bytes, 0x4cu);
    const uint32_t name_length = fe_dwf_read_le16(bytes, 6u);
    const uint32_t name_end = 0x60u + name_length;
    const uint32_t glyph_count = last_code - first_code + 1u;
    uint32_t terminator;
    uint32_t best_score = 0u;
    DwfParsedFont best_font;
    if (byte_count < 0x60u || first_code > last_code || last_code > 255u ||
        name_length > byte_count - 0x60u || name_end >= byte_count)
        return 0;
    memset(&best_font, 0, sizeof(best_font));
    for (terminator = name_end; terminator <= byte_count - 9u; ++terminator) {
        const uint32_t table_start = fe_dwf_read_le32(bytes, terminator + 1u);
        const uint32_t data_length = fe_dwf_read_le32(bytes, terminator + 5u);
        const uint32_t data_end = table_start + data_length;
        uint32_t offsets[256];
        uint32_t records[256];
        uint32_t record_count = 0u;
        uint32_t index_bytes = 2u;
        uint32_t i;
        if (bytes[terminator] != 0u || table_start != terminator + 9u ||
            data_length != byte_count - table_start ||
            !fe_dwf_range_fits(table_start, glyph_count * 2u, data_end))
            continue;
        /* Large compiled fonts use 32-bit offsets rather than wrapping 16-bit offsets. */
        if (data_length > 0xffffu && fe_dwf_range_fits(table_start, glyph_count * 4u, data_end) &&
            fe_dwf_read_le32(bytes, table_start) == glyph_count * 4u)
            index_bytes = 4u;
        for (i = 0u; i < glyph_count; ++i) {
            const uint32_t relative = index_bytes == 4u ? fe_dwf_read_le32(bytes, table_start + i * 4u)
                                                       : fe_dwf_read_le16(bytes, table_start + i * 2u);
            uint64_t target;
            offsets[i] = UINT_MAX;
            if (relative == 0u || relative == (index_bytes == 4u ? UINT_MAX : 0xffffu))
                continue;
            target = (uint64_t)table_start + relative;
            if (target < table_start + glyph_count * index_bytes ||
                target >= data_end)
                continue;
            offsets[i] = (uint32_t)target;
            records[record_count++] = (uint32_t)target;
        }
        if (record_count == 0u)
            continue;
        qsort(records, record_count, sizeof(records[0]), compare_u32);
        {
            uint32_t unique_count = 0u;
            for (i = 0u; i < record_count; ++i)
                if (unique_count == 0u || records[i] != records[unique_count - 1u])
                    records[unique_count++] = records[i];
            record_count = unique_count;
        }
        {
            static const uint32_t metric_sizes[3] = {5u, 6u, 10u};
            uint32_t layout;
            for (layout = 0u; layout < 3u; ++layout) {
                DwfParsedFont candidate;
                if (parse_legacy_layout(bytes, byte_count, data_end, first_code, glyph_count, offsets,
                                        records, record_count, metric_sizes[layout], layout == 2u,
                                        &candidate) &&
                    candidate.glyph_count > best_score) {
                    best_score = candidate.glyph_count;
                    best_font = candidate;
                }
            }
        }
    }
    if (best_score == 0u)
        return 0;
    *out_font = best_font;
    return 1;
}
