#include "fontengine/reader/PcfFontReader.h"
#include "fontengine/reader/PcfFontName.h"
#include "fontengine/reader/PcfFontReaderInternal.h"
#include "fontengine/reader/BdfCjk.h"
#include "fontengine/reader/BdfFontReaderInternal.h"

#include <stdlib.h>
#include <string.h>

#define PCF_MAX_BYTES (64u * 1024u * 1024u)
#define PCF_MAX_TABLES 64u
#define PCF_MAX_GLYPHS 65536u
#define PCF_PROPERTIES (1u << 0)
#define PCF_ACCELERATORS (1u << 1)
#define PCF_METRICS (1u << 2)
#define PCF_BITMAPS (1u << 3)
#define PCF_ENCODINGS (1u << 5)
#define PCF_BDF_ACCELERATORS (1u << 8)

typedef struct PcfTable {
    uint32_t type, format, size, offset;
} PcfTable;

static int range_fits(uint32_t offset, uint32_t length, uint32_t total)
{
    return offset <= total && length <= total - offset;
}

static uint16_t read16(const unsigned char *bytes, int big_endian)
{
    return big_endian ? (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1])
                      : (uint16_t)(bytes[0] | ((uint16_t)bytes[1] << 8));
}

static uint32_t read32(const unsigned char *bytes, int big_endian)
{
    if (big_endian)
        return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

static void release_view(FontEnginePcfView *view)
{
    if (view != 0) {
        free(view->metrics);
        free(view->mappings);
        free(view->bitmap_offsets);
        free(view->details);
        free(view);
    }
}

static const PcfTable *find_table(const PcfTable *tables, uint32_t count, uint32_t type)
{
    uint32_t index;
    for (index = 0u; index < count; ++index)
        if (tables[index].type == type)
            return &tables[index];
    return 0;
}

static int compare_mappings(const void *left, const void *right)
{
    const PcfMapping *a = (const PcfMapping *)left;
    const PcfMapping *b = (const PcfMapping *)right;
    if (a->codepoint < b->codepoint)
        return -1;
    if (a->codepoint > b->codepoint)
        return 1;
    return a->glyph_index < b->glyph_index ? -1 : a->glyph_index > b->glyph_index;
}

static int table_data(const FontEnginePcfView *view, const PcfTable *table, const unsigned char **data,
                      uint32_t *format)
{
    if (table == 0 || table->size < 4u)
        return 0;
    *data = view->bytes + table->offset;
    *format = read32(*data, 0);
    return table->format == *format;
}

static FontEngineStatus open_pcf(const unsigned char *bytes, uint32_t byte_count,
                                    FontEnginePcfView **out_view)
{
    FontEnginePcfView *view;
    PcfTable tables[PCF_MAX_TABLES];
    uint32_t table_count, index, table_floor;
    const PcfTable *metrics_table, *bitmaps_table, *encoding_table, *properties_table;
    const PcfTable *accelerator_table;
    const unsigned char *metrics_data, *bitmap_data, *encoding_data, *properties_data;
    uint32_t metrics_format, bitmap_format, encoding_format, properties_format;
    uint32_t metric_count, metrics_start, metric_size, bitmap_count, bitmap_cursor;
    uint32_t bitmap_sizes[4], bitmap_length, encoding_count, min_char, max_char, min_byte, max_byte;
    uint64_t encoding_count64, decoded_bytes = 0u;
    uint32_t code_page = 0u;
    int metrics_big, bitmap_big, encoding_big, compressed;

    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count < 8u || byte_count > PCF_MAX_BYTES || bytes[0] != 0x01u || bytes[1] != 0x66u)
        return FONT_ENGINE_INVALID_FONT;
    table_count = read32(bytes + 4u, 0);
    table_floor = 8u + table_count * 16u;
    if (table_count == 0u || table_count > PCF_MAX_TABLES || table_floor > byte_count)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < table_count; ++index) {
        const unsigned char *record = bytes + 8u + index * 16u;
        uint32_t prior;
        tables[index].type = read32(record, 0);
        tables[index].format = read32(record + 4u, 0);
        tables[index].size = read32(record + 8u, 0);
        tables[index].offset = read32(record + 12u, 0);
        if (tables[index].offset < table_floor || (tables[index].offset & 3u) != 0u ||
            tables[index].offset > byte_count)
            return FONT_ENGINE_INVALID_FONT;
        if (tables[index].size > byte_count - tables[index].offset) {
            if (tables[index].type != PCF_BDF_ACCELERATORS)
                return FONT_ENGINE_INVALID_FONT;
            tables[index].size = byte_count - tables[index].offset;
        }
        for (prior = 0u; prior < index; ++prior) {
            uint32_t end_a = tables[prior].offset + tables[prior].size;
            uint32_t end_b = tables[index].offset + tables[index].size;
            if (tables[prior].type == tables[index].type ||
                (tables[prior].size != 0u && tables[index].size != 0u && tables[prior].offset < end_b &&
                 tables[index].offset < end_a))
                return FONT_ENGINE_INVALID_FONT;
        }
    }
    metrics_table = find_table(tables, table_count, PCF_METRICS);
    bitmaps_table = find_table(tables, table_count, PCF_BITMAPS);
    encoding_table = find_table(tables, table_count, PCF_ENCODINGS);
    properties_table = find_table(tables, table_count, PCF_PROPERTIES);
    if (!metrics_table || !bitmaps_table || !encoding_table)
        return FONT_ENGINE_INVALID_FONT;
    view = (FontEnginePcfView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->bytes = bytes;
    view->byte_count = byte_count;
    if (!table_data(view, metrics_table, &metrics_data, &metrics_format) ||
        (metrics_format & 0xfffffec0u) != 0u) {
        release_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    metrics_big = (metrics_format & 4u) != 0u;
    compressed = (metrics_format & 0x100u) != 0u;
    if (metrics_table->size < (compressed ? 6u : 8u)) {
        release_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    metric_count =
        compressed ? read16(metrics_data + 4u, metrics_big) : read32(metrics_data + 4u, metrics_big);
    metric_size = compressed ? 5u : 12u;
    metrics_start = compressed ? 6u : 8u;
    if (metric_count == 0u || metric_count > PCF_MAX_GLYPHS ||
        metric_count > (metrics_table->size - metrics_start) / metric_size) {
        release_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    view->metrics = (PcfMetric *)calloc(metric_count, sizeof(*view->metrics));
    if (view->metrics == 0) {
        release_view(view);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    view->glyph_count = metric_count;
    for (index = 0u; index < metric_count; ++index) {
        const unsigned char *record = metrics_data + metrics_start + index * metric_size;
        PcfMetric *metric = &view->metrics[index];
        if (compressed) {
            metric->left = (int32_t)record[0] - 0x80;
            metric->right = (int32_t)record[1] - 0x80;
            metric->advance = (int32_t)record[2] - 0x80;
            metric->ascent = (int32_t)record[3] - 0x80;
            metric->descent = (int32_t)record[4] - 0x80;
            metric->attributes = 0u;
        } else {
            metric->left = (int16_t)read16(record, metrics_big);
            metric->right = (int16_t)read16(record + 2u, metrics_big);
            metric->advance = (int16_t)read16(record + 4u, metrics_big);
            metric->ascent = (int16_t)read16(record + 6u, metrics_big);
            metric->descent = (int16_t)read16(record + 8u, metrics_big);
            metric->attributes = read16(record + 10u, metrics_big);
        }
        if (metric->right < metric->left || metric->ascent + metric->descent < 0 ||
            metric->right - metric->left > 4096 || metric->ascent + metric->descent > 4096) {
            release_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        if (metric->ascent > view->maximum_ascent)
            view->maximum_ascent = metric->ascent;
        if (metric->descent > view->maximum_descent)
            view->maximum_descent = metric->descent;
    }
    view->font_ascent = view->maximum_ascent;
    view->font_descent = view->maximum_descent;
    accelerator_table = find_table(tables, table_count, PCF_BDF_ACCELERATORS);
    if (accelerator_table == 0)
        accelerator_table = find_table(tables, table_count, PCF_ACCELERATORS);
    if (accelerator_table != 0) {
        const unsigned char *accelerator_data;
        uint32_t accelerator_format;
        if (!table_data(view, accelerator_table, &accelerator_data, &accelerator_format) ||
            !fe_pcf_read_accelerator(accelerator_data, accelerator_table->size, accelerator_table->type,
                                      accelerator_format, &view->accelerator)) {
            release_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        view->font_ascent = view->accelerator.ascent;
        view->font_descent = view->accelerator.descent;
    }
    if (!table_data(view, bitmaps_table, &bitmap_data, &bitmap_format) || bitmaps_table->size < 8u ||
        (bitmap_format & ~0x3fu) != 0u) {
        release_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    bitmap_big = (bitmap_format & 4u) != 0u;
    bitmap_count = read32(bitmap_data + 4u, bitmap_big);
    if (bitmaps_table->size < 24u || bitmap_count != metric_count ||
        bitmap_count > (bitmaps_table->size - 24u) / 4u) {
        release_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    bitmap_cursor = 8u + bitmap_count * 4u;
    view->bitmap_offsets = (uint32_t *)calloc(bitmap_count, sizeof(*view->bitmap_offsets));
    if (view->bitmap_offsets == 0) {
        release_view(view);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    for (index = 0u; index < bitmap_count; ++index)
        view->bitmap_offsets[index] = read32(bitmap_data + 8u + index * 4u, bitmap_big);
    for (index = 0u; index < 4u; ++index, bitmap_cursor += 4u) {
        bitmap_sizes[index] = read32(bitmap_data + bitmap_cursor, bitmap_big);
        if (bitmap_sizes[index] > 0x7fffffffu) {
            release_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    view->glyph_pad = 1u << (bitmap_format & 3u);
    view->scan_bytes = 1u << ((bitmap_format >> 4) & 3u);
    if (view->scan_bytes > 4u) {
        release_view(view);
        return FONT_ENGINE_UNSUPPORTED;
    }
    bitmap_length = bitmap_sizes[bitmap_format & 3u];
    if (bitmap_length > bitmaps_table->size - bitmap_cursor) {
        release_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    view->bitmap_data_offset = bitmaps_table->offset + bitmap_cursor;
    view->bitmap_length = bitmap_length;
    view->bitmap_format = bitmap_format;
    for (index = 0u; index < metric_count; ++index) {
        const PcfMetric *metric = &view->metrics[index];
        uint32_t width = (uint32_t)(metric->right - metric->left);
        uint32_t height = (uint32_t)(metric->ascent + metric->descent);
        uint32_t row_bytes = (width + 7u) / 8u;
        uint32_t row_stride = (row_bytes + view->glyph_pad - 1u) & ~(view->glyph_pad - 1u);
        uint32_t start = view->bitmap_offsets[index];
        uint64_t required = (uint64_t)row_stride * height;
        /* Offsets may be shared or unordered. Scan units cover the bitmap table. */
        if (start > bitmap_length || required > bitmap_length - start || required > PCF_MAX_BYTES) {
            release_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        decoded_bytes += (uint64_t)row_bytes * height;
        if (decoded_bytes > PCF_MAX_BYTES) {
            release_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
    }

    if (!table_data(view, encoding_table, &encoding_data, &encoding_format) || encoding_table->size < 14u ||
        (encoding_format & ~0x3fu) != 0u) {
        release_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    encoding_big = (encoding_format & 4u) != 0u;
    min_char = read16(encoding_data + 4u, encoding_big);
    max_char = read16(encoding_data + 6u, encoding_big);
    min_byte = read16(encoding_data + 8u, encoding_big);
    max_byte = read16(encoding_data + 10u, encoding_big);
    view->default_character = read16(encoding_data + 12u, encoding_big);
    view->default_glyph_index = 0xffffffffu;
    if (min_char > max_char || min_byte > max_byte || max_char > 255u || max_byte > 255u) {
        release_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    encoding_count64 = (uint64_t)(max_char - min_char + 1u) * (max_byte - min_byte + 1u);
    if (encoding_count64 > 65536u || encoding_count64 > (encoding_table->size - 14u) / 2u) {
        release_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    encoding_count = (uint32_t)encoding_count64;
    if (properties_table) {
        int result =
            table_data(view, properties_table, &properties_data, &properties_format)
                ? fe_pcf_parse_name(properties_data, properties_table->size, properties_format, view->name,
                                     (uint32_t)sizeof(view->name), &view->name_length, &code_page)
                : 0;
        if (result <= 0) {
            release_view(view);
            return result < 0 ? FONT_ENGINE_UNSUPPORTED : FONT_ENGINE_INVALID_FONT;
        }
    }
    {
        const uint32_t kinds[3] = {16u, 64u, 128u};
        const unsigned char *data[3] = {0, 0, 0};
        uint32_t sizes[3] = {0u, 0u, 0u}, k, format;
        for (k = 0u; k < 3u; ++k) {
            const PcfTable *table = find_table(tables, table_count, kinds[k]);
            if (table != 0) {
                if (!table_data(view, table, &data[k], &format)) {
                    release_view(view);
                    return FONT_ENGINE_INVALID_FONT;
                }
                sizes[k] = table->size;
            }
        }
        if (!fe_pcf_read_details(view, data, sizes)) {
            release_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    view->mappings = (PcfMapping *)calloc(encoding_count, sizeof(*view->mappings));
    if (view->mappings == 0) {
        release_view(view);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    for (index = 0u; index < encoding_count; ++index) {
        uint32_t byte1 = min_byte + index / (max_char - min_char + 1u);
        uint32_t byte2 = min_char + index % (max_char - min_char + 1u);
        uint32_t glyph_index = read16(encoding_data + 14u + index * 2u, encoding_big);
        if (glyph_index == 0xffffu)
            continue;
        if (glyph_index >= metric_count) {
            release_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        if (view->default_character != 0xffffu && ((byte1 << 8) | byte2) == view->default_character)
            view->default_glyph_index = glyph_index;
        {
            uint32_t code = min_byte == 0u && max_byte == 0u ? byte2 : (byte1 << 8) | byte2;
            if (code_page == BDF_FONT_SPECIFIC) {
                const FontEnginePcfGlyphDetails *detail = &view->details[glyph_index];
                code = (detail->flags & FONT_ENGINE_PCF_GLYPH_HAS_NAME) != 0u
                           ? fe_bdf_named_codepoint(detail->name, detail->name_length)
                           : BDF_UNMAPPED;
            } else if (code_page) {
                code = fe_bdf_codepage_unicode(code_page, (int32_t)code);
            }
            if (code > 0x10ffffu || (code >= 0xd800u && code <= 0xdfffu))
                continue;
            view->mappings[view->mapping_count].codepoint = code;
        }
        view->mappings[view->mapping_count].glyph_index = glyph_index;
        ++view->mapping_count;
    }
    qsort(view->mappings, view->mapping_count, sizeof(*view->mappings), compare_mappings);
    {
        uint32_t unique = 0u;
        for (index = 0u; index < view->mapping_count; ++index) {
            if (unique == 0u || view->mappings[unique - 1u].codepoint != view->mappings[index].codepoint)
                view->mappings[unique++] = view->mappings[index];
        }
        view->mapping_count = unique;
    }
    if (view->name_length == 0u) {
        static const unsigned char default_name[] = "PCF bitmap font";
        view->name_length = (uint32_t)(sizeof(default_name) - 1u);
        memcpy(view->name, default_name, view->name_length);
    }
    *out_view = view;
    return FONT_ENGINE_OK;
}

static void close_pcf(FontEnginePcfView *view)
{
    release_view(view);
}

static FontEngineStatus pcf_info(const FontEnginePcfView *view, FontEnginePcfInfo *out_info)
{
    uint32_t caller_size;
    uint32_t clear_size;
    if (view == 0 || out_info == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    caller_size = out_info->struct_size;
    if (caller_size < FONT_ENGINE_PCF_INFO_V1_SIZE)
        return FONT_ENGINE_INVALID_ARGUMENT;
    clear_size = caller_size < sizeof(*out_info) ? caller_size : (uint32_t)sizeof(*out_info);
    memset(out_info, 0, clear_size);
    out_info->struct_size = caller_size >= sizeof(*out_info) ? (uint32_t)sizeof(*out_info)
                            : caller_size >= FONT_ENGINE_PCF_INFO_V2_SIZE
                                ? FONT_ENGINE_PCF_INFO_V2_SIZE
                                : FONT_ENGINE_PCF_INFO_V1_SIZE;
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->glyph_count = view->glyph_count;
    out_info->mapping_count = view->mapping_count;
    out_info->name_length = view->name_length;
    memcpy(out_info->name, view->name, view->name_length);
    out_info->ascent = view->font_ascent;
    out_info->descent = view->font_descent;
    if (caller_size >= FONT_ENGINE_PCF_INFO_V2_SIZE) {
        out_info->accelerator_table_type = view->accelerator.table_type;
        out_info->accelerator_format = view->accelerator.format;
        out_info->accelerator_flags = view->accelerator.flags;
        out_info->accelerator_has_ink_bounds = view->accelerator.has_ink_bounds;
        out_info->accelerator_max_overlap = view->accelerator.max_overlap;
        out_info->min_bounds = view->accelerator.min_bounds;
        out_info->max_bounds = view->accelerator.max_bounds;
        out_info->ink_min_bounds = view->accelerator.ink_min_bounds;
        out_info->ink_max_bounds = view->accelerator.ink_max_bounds;
    }
    if (caller_size >= sizeof(*out_info)) {
        out_info->default_character = view->default_character;
        out_info->default_glyph_index = view->default_glyph_index;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_open_pcf(const unsigned char *bytes, uint32_t byte_count,
                                             FontEnginePcfView **out_view)
{
    return open_pcf(bytes, byte_count, out_view);
}

void font_engine_close_pcf(FontEnginePcfView *view)
{
    close_pcf(view);
}

FontEngineStatus font_engine_pcf_info(const FontEnginePcfView *view, FontEnginePcfInfo *out_info)
{
    return pcf_info(view, out_info);
}
