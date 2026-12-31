#include "fontengine/reader/SfntVariation.h"

#include <stdlib.h>
#include <string.h>

#define FE_SFNT_HVAR_DATA_LIMIT 4096u
#define FE_SFNT_HVAR_DELTA_LIMIT 16777216u

typedef struct SfntHvarData {
    uint16_t item_count;
    uint16_t region_count;
    int absent;
    uint16_t *region_indices;
    int32_t *deltas;
} SfntHvarData;

typedef struct SfntHvarMap {
    uint32_t count;
    uint32_t *outer;
    uint32_t *inner;
} SfntHvarMap;

struct SfntHvar {
    uint32_t glyph_count;
    uint32_t data_count;
    uint16_t region_count;
    double *region_scalars;
    SfntHvarData *data;
    SfntHvarMap advance_map;
    SfntHvarMap lsb_map;
    SfntHvarMap end_bearing_map;
    SfntHvarMap origin_map;
};

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int32_t read_signed_be32(const unsigned char *bytes)
{
    return (int32_t)read_be32(bytes);
}

static int32_t read_signed_be16(const unsigned char *bytes)
{
    return (int16_t)read_be16(bytes);
}

static double hvar_axis_scalar(double start, double peak, double end, double coordinate)
{
    if (start < -1.0 || start > 1.0 || peak < -1.0 || peak > 1.0 || end < -1.0 || end > 1.0)
        return -1.0;
    /* OpenType ignores an axis with an invalid region, including one crossing zero. */
    if (peak == 0.0 || start > peak || peak > end || (start < 0.0 && end > 0.0))
        return 1.0;
    if (coordinate < start || coordinate > end)
        return 0.0;
    if (coordinate == peak)
        return 1.0;
    if (coordinate < peak)
        return peak == start ? 1.0 : (coordinate - start) / (peak - start);
    return end == peak ? 1.0 : (end - coordinate) / (end - peak);
}

static int hvar_parse_regions(const unsigned char *store_bytes, uint32_t store_length, uint32_t region_offset,
                              uint16_t expected_axes, const double *coordinates, SfntHvar *hvar)
{
    const unsigned char *regions;
    uint16_t axis_count;
    uint16_t region_count;
    uint32_t region;
    if (region_offset > store_length || store_length - region_offset < 4u)
        return 0;
    regions = store_bytes + region_offset;
    axis_count = read_be16(regions);
    region_count = read_be16(regions + 2u);
    if (axis_count != expected_axes || axis_count == 0u || axis_count > 256u ||
        (uint32_t)axis_count * region_count > (store_length - region_offset - 4u) / 6u)
        return 0;
    hvar->region_scalars = (double *)calloc(region_count, sizeof(*hvar->region_scalars));
    if (region_count != 0u && hvar->region_scalars == 0)
        return 0;
    hvar->region_count = region_count;
    for (region = 0u; region < region_count; ++region) {
        uint32_t axis;
        double scalar = 1.0;
        for (axis = 0u; axis < axis_count; ++axis) {
            const unsigned char *tuple = regions + 4u + (region * axis_count + axis) * 6u;
            const double start = (double)read_signed_be16(tuple) / 16384.0;
            const double peak = (double)read_signed_be16(tuple + 2u) / 16384.0;
            const double end = (double)read_signed_be16(tuple + 4u) / 16384.0;
            const double axis_scalar = hvar_axis_scalar(start, peak, end, coordinates[axis]);
            if (axis_scalar < 0.0)
                return 0;
            scalar *= axis_scalar;
            if (scalar == 0.0)
                break;
        }
        hvar->region_scalars[region] = scalar;
    }
    return 1;
}

static FontEngineStatus hvar_parse_data(const unsigned char *store_bytes, uint32_t store_length,
                                           uint32_t offset, const SfntHvar *hvar, SfntHvarData *data)
{
    uint16_t word_field;
    uint16_t word_count;
    uint32_t row_bytes;
    uint32_t value_count;
    uint32_t cursor;
    uint32_t item;
    uint16_t region;
    int long_words;
    if (offset > store_length || store_length - offset < 6u)
        return FONT_ENGINE_INVALID_FONT;
    data->item_count = read_be16(store_bytes + offset);
    word_field = read_be16(store_bytes + offset + 2u);
    long_words = (word_field & 0x8000u) != 0u;
    word_count = (uint16_t)(word_field & 0x7fffu);
    data->region_count = read_be16(store_bytes + offset + 4u);
    if (word_count > data->region_count || data->region_count > hvar->region_count ||
        (uint32_t)data->region_count > (store_length - offset - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    data->region_indices = (uint16_t *)malloc((size_t)data->region_count * sizeof(*data->region_indices));
    if (data->region_count != 0u && data->region_indices == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    cursor = offset + 6u;
    for (region = 0u; region < data->region_count; ++region) {
        data->region_indices[region] = read_be16(store_bytes + cursor);
        if (data->region_indices[region] >= hvar->region_count)
            return FONT_ENGINE_INVALID_FONT;
        cursor += 2u;
    }
    row_bytes = (uint32_t)word_count * (long_words ? 4u : 2u) +
                (uint32_t)(data->region_count - word_count) * (long_words ? 2u : 1u);
    if (row_bytes != 0u && data->item_count > FE_SFNT_HVAR_DELTA_LIMIT / data->region_count)
        return FONT_ENGINE_INVALID_FONT;
    value_count = (uint32_t)data->item_count * data->region_count;
    if (value_count > FE_SFNT_HVAR_DELTA_LIMIT ||
        (row_bytes != 0u && data->item_count > (store_length - cursor) / row_bytes))
        return FONT_ENGINE_INVALID_FONT;
    data->deltas = (int32_t *)malloc((size_t)value_count * sizeof(*data->deltas));
    if (value_count != 0u && data->deltas == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (item = 0u; item < data->item_count; ++item) {
        for (region = 0u; region < data->region_count; ++region) {
            int32_t delta;
            if (region < word_count) {
                delta = long_words ? read_signed_be32(store_bytes + cursor)
                                   : read_signed_be16(store_bytes + cursor);
                cursor += long_words ? 4u : 2u;
            } else if (long_words) {
                delta = read_signed_be16(store_bytes + cursor);
                cursor += 2u;
            } else {
                delta = (int8_t)store_bytes[cursor++];
            }
            data->deltas[item * data->region_count + region] = delta;
        }
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus hvar_parse_store(const unsigned char *store_bytes, uint32_t store_length,
                                            uint32_t store_offset, const double *coordinates,
                                            uint16_t axis_count, SfntHvar *hvar)
{
    uint32_t region_offset;
    uint16_t data_count;
    uint32_t index;
    FontEngineStatus status;

    if (store_offset > store_length || store_length - store_offset < 8u ||
        read_be16(store_bytes + store_offset) != 1u)
        return FONT_ENGINE_INVALID_FONT;
    region_offset = read_be32(store_bytes + store_offset + 2u);
    data_count = read_be16(store_bytes + store_offset + 6u);
    if (data_count > FE_SFNT_HVAR_DATA_LIMIT ||
        (uint32_t)data_count > (store_length - store_offset - 8u) / 4u)
        return FONT_ENGINE_INVALID_FONT;
    if (!hvar_parse_regions(store_bytes + store_offset, store_length - store_offset, region_offset,
                            axis_count, coordinates, hvar))
        return FONT_ENGINE_INVALID_FONT;
    hvar->data_count = data_count;
    if (data_count == 0u)
        return FONT_ENGINE_OK;
    hvar->data = (SfntHvarData *)calloc(data_count, sizeof(*hvar->data));
    if (hvar->data == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (index = 0u; index < data_count; ++index) {
        uint32_t data_offset = read_be32(store_bytes + store_offset + 8u + index * 4u);
        /* A null offset denotes a subtable with no variation data. */
        if (data_offset == 0u) {
            hvar->data[index].absent = 1;
            continue;
        }
        status = hvar_parse_data(store_bytes + store_offset, store_length - store_offset, data_offset, hvar,
                                 &hvar->data[index]);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus hvar_parse_map(const unsigned char *table, uint32_t length, uint32_t offset,
                                          SfntHvarMap *map)
{
    uint8_t entry_format;
    uint32_t entry_size;
    uint32_t header_size;
    uint32_t inner_bits;
    uint32_t index;
    const unsigned char *entries;
    if (offset == 0u)
        return FONT_ENGINE_OK;
    if (offset > length || length - offset < 4u || table[offset] > 1u)
        return FONT_ENGINE_INVALID_FONT;
    entry_format = table[offset + 1u];
    header_size = table[offset] == 0u ? 4u : 6u;
    if (length - offset < header_size)
        return FONT_ENGINE_INVALID_FONT;
    map->count = header_size == 4u ? read_be16(table + offset + 2u) : read_be32(table + offset + 2u);
    entry_size = ((uint32_t)(entry_format & 0x30u) >> 4) + 1u;
    inner_bits = (uint32_t)(entry_format & 0x0fu) + 1u;
    if ((entry_format & 0xc0u) != 0u || map->count == 0u || inner_bits > entry_size * 8u ||
        map->count > (length - offset - header_size) / entry_size)
        return FONT_ENGINE_INVALID_FONT;
    map->outer = (uint32_t *)calloc(map->count, sizeof(*map->outer));
    map->inner = (uint32_t *)calloc(map->count, sizeof(*map->inner));
    if (map->outer == 0 || map->inner == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    entries = table + offset + header_size;
    for (index = 0u; index < map->count; ++index) {
        uint32_t packed = 0u;
        uint32_t byte;
        for (byte = 0u; byte < entry_size; ++byte)
            packed = (packed << 8) | entries[index * entry_size + byte];
        map->outer[index] = packed >> inner_bits;
        map->inner[index] = packed & ((1u << inner_bits) - 1u);
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus variation_metrics_open(const SfntDirectory *directory,
                                                  const unsigned char *bytes, const double *coordinates,
                                                  uint16_t axis_count, uint32_t glyph_count,
                                                  uint32_t table_tag, uint32_t minimum_length,
                                                  SfntHvar **out_hvar)
{
    const SfntTable *table;
    const unsigned char *table_bytes;
    SfntHvar *hvar;
    uint32_t store_offset;
    uint32_t advance_map_offset;
    uint32_t secondary_map_offset;
    uint32_t tertiary_map_offset;
    uint32_t quaternary_map_offset;
    FontEngineStatus status;

    if (directory == 0 || bytes == 0 || out_hvar == 0 || (axis_count != 0u && coordinates == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_hvar = 0;
    if (axis_count == 0u)
        return FONT_ENGINE_OK;
    table = fe_sfnt_directory_find(directory, table_tag);
    if (table == 0)
        return FONT_ENGINE_OK;
    if (table->length < minimum_length || axis_count == 0u)
        return FONT_ENGINE_INVALID_FONT;
    table_bytes = bytes + table->offset;
    if (read_be16(table_bytes) != 1u || read_be16(table_bytes + 2u) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    store_offset = read_be32(table_bytes + 4u);
    advance_map_offset = read_be32(table_bytes + 8u);
    secondary_map_offset = read_be32(table_bytes + 12u);
    tertiary_map_offset = read_be32(table_bytes + 16u);
    quaternary_map_offset = minimum_length >= 24u ? read_be32(table_bytes + 20u) : 0u;
    hvar = (SfntHvar *)calloc(1u, sizeof(*hvar));
    if (hvar == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    hvar->glyph_count = glyph_count;
    status = hvar_parse_store(table_bytes, table->length, store_offset, coordinates, axis_count, hvar);
    if (status != FONT_ENGINE_OK) {
        fe_sfnt_hvar_close(hvar);
        return status;
    }
    status = hvar_parse_map(table_bytes, table->length, advance_map_offset, &hvar->advance_map);
    if (status == FONT_ENGINE_OK)
        status = hvar_parse_map(table_bytes, table->length, secondary_map_offset, &hvar->lsb_map);
    if (status == FONT_ENGINE_OK && tertiary_map_offset != 0u) {
        status = hvar_parse_map(table_bytes, table->length, tertiary_map_offset, &hvar->end_bearing_map);
    }
    if (status == FONT_ENGINE_OK && quaternary_map_offset != 0u) {
        if (table_tag == 0x56564152u)
            status = hvar_parse_map(table_bytes, table->length, quaternary_map_offset, &hvar->origin_map);
        else {
            SfntHvarMap optional_map;
            memset(&optional_map, 0, sizeof(optional_map));
            status = hvar_parse_map(table_bytes, table->length, quaternary_map_offset, &optional_map);
            free(optional_map.outer);
            free(optional_map.inner);
        }
    }
    if (status != FONT_ENGINE_OK) {
        fe_sfnt_hvar_close(hvar);
        return status;
    }
    *out_hvar = hvar;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_hvar_open(const SfntDirectory *directory, const unsigned char *bytes,
                                       const double *coordinates, uint16_t axis_count, uint32_t glyph_count,
                                       SfntHvar **out_hvar)
{
    return variation_metrics_open(directory, bytes, coordinates, axis_count, glyph_count, 0x48564152u, 20u,
                                  out_hvar);
}

FontEngineStatus fe_sfnt_vvar_open(const SfntDirectory *directory, const unsigned char *bytes,
                                       const double *coordinates, uint16_t axis_count, uint32_t glyph_count,
                                       SfntHvar **out_vvar)
{
    return variation_metrics_open(directory, bytes, coordinates, axis_count, glyph_count, 0x56564152u, 24u,
                                  out_vvar);
}

static void hvar_release(SfntHvar *hvar)
{
    uint32_t data_index;
    if (hvar == 0)
        return;
    if (hvar->data != 0) {
        for (data_index = 0u; data_index < hvar->data_count; ++data_index) {
            free(hvar->data[data_index].region_indices);
            free(hvar->data[data_index].deltas);
        }
    }
    free(hvar->data);
    free(hvar->region_scalars);
    free(hvar->advance_map.outer);
    free(hvar->advance_map.inner);
    free(hvar->lsb_map.outer);
    free(hvar->lsb_map.inner);
    free(hvar->end_bearing_map.outer);
    free(hvar->end_bearing_map.inner);
    free(hvar->origin_map.outer);
    free(hvar->origin_map.inner);
    memset(hvar, 0, sizeof(*hvar));
}

void fe_sfnt_hvar_close(SfntHvar *hvar)
{
    if (hvar == 0)
        return;
    hvar_release(hvar);
    free(hvar);
}

FontEngineStatus fe_sfnt_item_variation_store_open(const unsigned char *table, uint32_t length,
                                                       uint32_t offset, const double *coordinates,
                                                       uint16_t axis_count, SfntHvar **out_store)
{
    SfntHvar *store;
    FontEngineStatus status;
    if (table == 0 || out_store == 0 || coordinates == 0 || axis_count == 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_store = 0;
    store = (SfntHvar *)calloc(1u, sizeof(*store));
    if (store == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    status = hvar_parse_store(table, length, offset, coordinates, axis_count, store);
    if (status != FONT_ENGINE_OK) {
        fe_sfnt_hvar_close(store);
        return status;
    }
    *out_store = store;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_item_variation_store_delta(const SfntHvar *store, uint32_t outer_index,
                                                        uint32_t inner_index, double *out_delta)
{
    const SfntHvarData *data;
    uint32_t index;
    double delta = 0.0;
    if (out_delta == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_delta = 0.0;
    if (outer_index == 0xffffu && inner_index == 0xffffu)
        return FONT_ENGINE_OK;
    if (store == 0 || outer_index >= store->data_count)
        return FONT_ENGINE_NOT_FOUND;
    data = &store->data[outer_index];
    if (data->absent)
        return FONT_ENGINE_OK;
    if (inner_index >= data->item_count)
        return FONT_ENGINE_NOT_FOUND;
    for (index = 0u; index < data->region_count; ++index) {
        const uint16_t region = data->region_indices[index];
        delta +=
            (double)data->deltas[inner_index * data->region_count + index] * store->region_scalars[region];
    }
    *out_delta = delta;
    return FONT_ENGINE_OK;
}

static FontEngineStatus hvar_mapped_delta(const SfntHvar *hvar, const SfntHvarMap *map,
                                             uint32_t glyph, int implicit_mapping, double *out_delta)
{
    uint32_t outer = 0u;
    uint32_t inner = glyph;
    uint32_t index;
    if (out_delta == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_delta = 0.0;
    if (hvar == 0 || (map->count == 0u && !implicit_mapping))
        return FONT_ENGINE_OK;
    if (glyph >= hvar->glyph_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (map->count != 0u) {
        index = glyph < map->count ? glyph : map->count - 1u;
        outer = map->outer[index];
        inner = map->inner[index];
    }
    return fe_sfnt_item_variation_store_delta(hvar, outer, inner, out_delta) == FONT_ENGINE_OK
               ? FONT_ENGINE_OK : FONT_ENGINE_INVALID_FONT;
}

FontEngineStatus fe_sfnt_hvar_advance_delta(const SfntHvar *hvar, uint32_t glyph, double *out_delta)
{
    return hvar_mapped_delta(hvar, hvar == 0 ? 0 : &hvar->advance_map, glyph, 1, out_delta);
}

FontEngineStatus fe_sfnt_hvar_lsb_delta(const SfntHvar *hvar, uint32_t glyph, double *out_delta)
{
    return hvar_mapped_delta(hvar, hvar == 0 ? 0 : &hvar->lsb_map, glyph, 0, out_delta);
}

FontEngineStatus fe_sfnt_hvar_rsb_delta(const SfntHvar *hvar, uint32_t glyph, double *out_delta)
{
    return hvar_mapped_delta(hvar, hvar == 0 ? 0 : &hvar->end_bearing_map, glyph, 0, out_delta);
}

FontEngineStatus fe_sfnt_vvar_origin_delta(const SfntHvar *vvar, uint32_t glyph, double *out_delta)
{
    return hvar_mapped_delta(vvar, vvar == 0 ? 0 : &vvar->origin_map, glyph, 0, out_delta);
}

FontEngineStatus fe_sfnt_vvar_tsb_delta(const SfntHvar *vvar, uint32_t glyph, double *out_delta)
{
    if (out_delta == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_delta = 0.0;
    if (vvar == 0 || vvar->lsb_map.count == 0u)
        return FONT_ENGINE_NOT_FOUND;
    return hvar_mapped_delta(vvar, &vvar->lsb_map, glyph, 0, out_delta);
}

FontEngineStatus fe_sfnt_vvar_bsb_delta(const SfntHvar *vvar, uint32_t glyph, double *out_delta)
{
    return hvar_mapped_delta(vvar, vvar == 0 ? 0 : &vvar->end_bearing_map, glyph, 0, out_delta);
}
