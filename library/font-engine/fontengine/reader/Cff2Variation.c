#include "fontengine/reader/CffOutlineInternal.h"

#include <stdlib.h>
#include <string.h>

#define CFF2_VARIATION_REGION_LIMIT 4096u
#define CFF2_VARIATION_AXIS_LIMIT 256u

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static double axis_scalar(double start, double peak, double end, double coordinate)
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

static int parse_region_list(const unsigned char *bytes, uint32_t length, uint32_t offset,
                             uint16_t expected_axes, Cff2VariationStore *store)
{
    uint16_t axis_count;
    uint16_t region_count;
    uint32_t needed;
    uint32_t region;
    if (offset > length || length - offset < 4u)
        return 0;
    axis_count = read_be16(bytes + offset);
    region_count = read_be16(bytes + offset + 2u);
    if (axis_count != expected_axes || axis_count == 0u || axis_count > CFF2_VARIATION_AXIS_LIMIT ||
        region_count > CFF2_VARIATION_REGION_LIMIT ||
        (uint32_t)axis_count * (uint32_t)region_count > (UINT32_MAX - 4u) / 6u)
        return 0;
    needed = 4u + (uint32_t)axis_count * (uint32_t)region_count * 6u;
    if (needed > length - offset)
        return 0;
    if (region_count != 0u) {
        store->region_scalars = (double *)calloc(region_count, sizeof(*store->region_scalars));
        if (store->region_scalars == 0)
            return 0;
    }
    store->region_count = region_count;
    for (region = 0u; region < region_count; ++region) {
        uint32_t axis;
        double scalar = 1.0;
        for (axis = 0u; axis < axis_count; ++axis) {
            const unsigned char *coordinates = bytes + offset + 4u + (region * axis_count + axis) * 6u;
            const double start = (double)(int16_t)read_be16(coordinates) / 16384.0;
            const double peak = (double)(int16_t)read_be16(coordinates + 2u) / 16384.0;
            const double end = (double)(int16_t)read_be16(coordinates + 4u) / 16384.0;
            const double normalized = store->axis_coordinates == 0 ? 0.0 : store->axis_coordinates[axis];
            const double current_axis_scalar = axis_scalar(start, peak, end, normalized);
            if (current_axis_scalar < 0.0)
                return 0;
            scalar *= current_axis_scalar;
            if (scalar == 0.0)
                break;
        }
        store->region_scalars[region] = scalar;
    }
    return 1;
}

static int parse_item_data(const unsigned char *bytes, uint32_t length, uint32_t offset,
                           const Cff2VariationStore *store, Cff2VariationData *out_data)
{
    uint16_t item_count;
    uint16_t word_delta_count;
    uint16_t region_count;
    uint32_t index;
    if (offset > length || length - offset < 6u)
        return 0;
    item_count = read_be16(bytes + offset);
    word_delta_count = read_be16(bytes + offset + 2u);
    region_count = read_be16(bytes + offset + 4u);
    if (item_count != 0u || word_delta_count != 0u || region_count > store->region_count ||
        (uint32_t)region_count > (length - offset - 6u) / 2u)
        return 0;
    if (region_count != 0u) {
        out_data->region_indices =
            (uint16_t *)malloc((size_t)region_count * sizeof(*out_data->region_indices));
        if (out_data->region_indices == 0)
            return 0;
    }
    out_data->region_count = region_count;
    for (index = 0u; index < region_count; ++index) {
        const uint16_t region = read_be16(bytes + offset + 6u + index * 2u);
        if (region >= store->region_count)
            return 0;
        out_data->region_indices[index] = region;
    }
    return 1;
}

int fe_cff2_variation_store_parse(const SfntDirectory *directory, const unsigned char *cff,
                                   uint32_t cff_length, uint32_t offset, const double *axis_coordinates,
                                   uint32_t requested_axis_count, Cff2VariationStore *out_store)
{
    const SfntTable *fvar;
    const unsigned char *store_bytes;
    uint32_t store_length;
    uint32_t region_offset;
    uint16_t data_count;
    uint16_t axis_count;
    uint32_t data_index;
    uint16_t fvar_offset;
    uint16_t fvar_axis_size;
    int result = 0;
    if (directory == 0 || cff == 0 || out_store == 0)
        return 0;
    memset(out_store, 0, sizeof(*out_store));
    if (offset == 0u)
        return 1;
    if (offset > cff_length || cff_length - offset < 2u)
        return 0;
    store_length = read_be16(cff + offset);
    if (store_length < 8u || store_length > cff_length - offset - 2u)
        return 0;
    store_bytes = cff + offset + 2u;
    if (read_be16(store_bytes) != 1u || store_length < 8u)
        return 0;
    region_offset = read_be32(store_bytes + 2u);
    data_count = read_be16(store_bytes + 6u);
    if (data_count > CFF2_VARIATION_DATA_LIMIT || (uint32_t)data_count > (store_length - 8u) / 4u)
        return 0;
    fvar = fe_sfnt_directory_find(directory, 0x66766172u);
    if (fvar == 0 || fvar->length < 16u)
        return 0;
    fvar_offset = read_be16(directory->bytes + fvar->offset + 4u);
    axis_count = read_be16(directory->bytes + fvar->offset + 8u);
    fvar_axis_size = read_be16(directory->bytes + fvar->offset + 10u);
    if (fvar_offset < 16u || fvar_offset > fvar->length || fvar_axis_size < 20u ||
        axis_count > (fvar->length - fvar_offset) / fvar_axis_size)
        return 0;
    if ((axis_coordinates == 0 && requested_axis_count != 0u) ||
        (axis_coordinates != 0 && requested_axis_count != axis_count))
        return 0;
    out_store->axis_coordinates = axis_coordinates;
    out_store->axis_count = axis_count;
    if (!parse_region_list(store_bytes, store_length, region_offset, axis_count, out_store))
        goto cleanup;
    if (data_count != 0u) {
        out_store->data = (Cff2VariationData *)calloc(data_count, sizeof(*out_store->data));
        if (out_store->data == 0)
            goto cleanup;
    }
    out_store->data_count = data_count;
    for (data_index = 0u; data_index < data_count; ++data_index) {
        const uint32_t data_offset = read_be32(store_bytes + 8u + data_index * 4u);
        if (!parse_item_data(store_bytes, store_length, data_offset, out_store, &out_store->data[data_index]))
            goto cleanup;
    }
    result = 1;
cleanup:
    if (!result)
        fe_cff2_variation_store_destroy(out_store);
    return result;
}

void fe_cff2_variation_store_destroy(Cff2VariationStore *store)
{
    uint32_t index;
    if (store == 0)
        return;
    for (index = 0u; index < store->data_count; ++index)
        free(store->data[index].region_indices);
    free(store->data);
    free(store->region_scalars);
    memset(store, 0, sizeof(*store));
}
