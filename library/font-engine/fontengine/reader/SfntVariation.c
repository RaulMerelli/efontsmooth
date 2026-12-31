#include "fontengine/reader/SfntVariation.h"
#include "fontengine/reader/SfntAvar2.h"

#include <float.h>
#include <stdlib.h>
#include <string.h>

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static FontEngineStatus avar_map_axis(const unsigned char *bytes, uint32_t length, uint32_t *offset,
                                         double *coordinate)
{
    uint16_t pair_count;
    uint32_t pair_index;
    int has_negative_endpoint = 0;
    int has_origin = 0;
    int has_positive_endpoint = 0;
    int16_t previous_from = -32768;
    int16_t previous_to = -32768;

    if (*offset > length || length - *offset < 2u)
        return FONT_ENGINE_INVALID_FONT;
    pair_count = read_be16(bytes + *offset);
    *offset += 2u;
    if ((uint32_t)pair_count > (length - *offset) / 4u)
        return FONT_ENGINE_INVALID_FONT;
    for (pair_index = 0u; pair_index < pair_count; ++pair_index) {
        const int16_t from = (int16_t)read_be16(bytes + *offset + pair_index * 4u);
        const int16_t to = (int16_t)read_be16(bytes + *offset + pair_index * 4u + 2u);
        if (from < -16384 || from > 16384 || to < -16384 || to > 16384 ||
            (pair_index != 0u && (from <= previous_from || to < previous_to)))
            return FONT_ENGINE_INVALID_FONT;
        if (from == -16384 && to == -16384)
            has_negative_endpoint = 1;
        if (from == 0 && to == 0)
            has_origin = 1;
        if (from == 16384 && to == 16384)
            has_positive_endpoint = 1;
        previous_from = from;
        previous_to = to;
    }
    if (pair_count >= 3u && has_negative_endpoint && has_origin && has_positive_endpoint) {
        const double input = *coordinate * 16384.0;
        for (pair_index = 1u; pair_index < pair_count; ++pair_index) {
            const int16_t from_start = (int16_t)read_be16(bytes + *offset + (pair_index - 1u) * 4u);
            const int16_t to_start = (int16_t)read_be16(bytes + *offset + (pair_index - 1u) * 4u + 2u);
            const int16_t from_end = (int16_t)read_be16(bytes + *offset + pair_index * 4u);
            const int16_t to_end = (int16_t)read_be16(bytes + *offset + pair_index * 4u + 2u);
            if (input <= (double)from_end) {
                const double fraction =
                    (input - (double)from_start) / ((double)from_end - (double)from_start);
                *coordinate = ((double)to_start + fraction * ((double)to_end - (double)to_start)) / 16384.0;
                break;
            }
        }
    }
    *offset += (uint32_t)pair_count * 4u;
    return FONT_ENGINE_OK;
}

static FontEngineStatus apply_avar(const SfntDirectory *directory, const unsigned char *bytes,
                                      uint16_t axis_count, double *coordinates)
{
    const SfntTable *avar = fe_sfnt_directory_find(directory, 0x61766172u);
    const unsigned char *table;
    uint32_t offset;
    uint16_t axis;
    if (avar == 0)
        return FONT_ENGINE_OK;
    if (avar->length < 8u)
        return FONT_ENGINE_INVALID_FONT;
    table = bytes + avar->offset;
    if (read_be16(table) != 1u && read_be16(table) != 2u)
        return FONT_ENGINE_INVALID_FONT;
    if (read_be16(table + 2u) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (read_be16(table + 4u) != 0u ||
        (read_be16(table + 6u) != axis_count &&
         !(read_be16(table) == 2u && read_be16(table + 6u) == 0u)))
        return FONT_ENGINE_INVALID_FONT;
    offset = 8u;
    for (axis = 0u; axis < read_be16(table + 6u); ++axis) {
        FontEngineStatus status = avar_map_axis(table, avar->length, &offset, &coordinates[axis]);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    if (read_be16(table) == 2u)
        return fe_sfnt_avar2_apply(table, avar->length, offset, coordinates, axis_count);
    if (offset != avar->length)
        return FONT_ENGINE_INVALID_FONT;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_variation_normalize(const SfntDirectory *directory,
                                                 const unsigned char *bytes,
                                                 const FontEngineVariationAxis *axes, uint32_t axis_count,
                                                 double **out_coordinates, uint16_t *out_axis_count)
{
    const SfntTable *fvar;
    uint16_t axes_offset;
    uint16_t font_axis_count;
    uint16_t record_size;
    unsigned char *seen;
    double *normalized;
    uint32_t request_index;
    uint16_t axis_index;
    FontEngineStatus status;

    if (directory == 0 || bytes == 0 || out_coordinates == 0 || out_axis_count == 0 ||
        (axis_count != 0u && axes == 0) || axis_count > 256u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_coordinates = 0;
    *out_axis_count = 0u;
    fvar = fe_sfnt_directory_find(directory, 0x66766172u);
    if (fvar == 0 && axis_count == 0u)
        return FONT_ENGINE_OK;
    if (fvar == 0 || fvar->length < 16u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    axes_offset = read_be16(bytes + fvar->offset + 4u);
    font_axis_count = read_be16(bytes + fvar->offset + 8u);
    record_size = read_be16(bytes + fvar->offset + 10u);
    if (axes_offset < 16u || record_size < 20u || font_axis_count == 0u || font_axis_count > 256u ||
        axes_offset > fvar->length || font_axis_count > (fvar->length - axes_offset) / record_size)
        return FONT_ENGINE_INVALID_FONT;
    normalized = (double *)calloc(font_axis_count, sizeof(*normalized));
    seen = (unsigned char *)calloc(font_axis_count, sizeof(*seen));
    if (normalized == 0 || seen == 0) {
        free(normalized);
        free(seen);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    for (request_index = 0u; request_index < axis_count; ++request_index) {
        int found = 0;
        for (axis_index = 0u; axis_index < font_axis_count; ++axis_index) {
            const unsigned char *record =
                bytes + fvar->offset + axes_offset + (uint32_t)axis_index * record_size;
            const double minimum = (double)(int32_t)read_be32(record + 4u) / 65536.0;
            const double def = (double)(int32_t)read_be32(record + 8u) / 65536.0;
            const double maximum = (double)(int32_t)read_be32(record + 12u) / 65536.0;
            double value;
            if (axes[request_index].tag != read_be32(record))
                continue;
            if (seen[axis_index] || minimum > def || def > maximum ||
                axes[request_index].value != axes[request_index].value ||
                axes[request_index].value > DBL_MAX || axes[request_index].value < -DBL_MAX) {
                free(normalized);
                free(seen);
                return FONT_ENGINE_INVALID_ARGUMENT;
            }
            seen[axis_index] = 1u;
            value = axes[request_index].value;
            if (value < minimum)
                value = minimum;
            else if (value > maximum)
                value = maximum;
            if (value < def)
                normalized[axis_index] = def == minimum ? 0.0 : (value - def) / (def - minimum);
            else if (value > def)
                normalized[axis_index] = maximum == def ? 0.0 : (value - def) / (maximum - def);
            found = 1;
            break;
        }
        if (!found) {
            free(normalized);
            free(seen);
            return FONT_ENGINE_INVALID_ARGUMENT;
        }
    }
    status = apply_avar(directory, bytes, font_axis_count, normalized);
    free(seen);
    if (status != FONT_ENGINE_OK) {
        free(normalized);
        return status;
    }
    *out_coordinates = normalized;
    *out_axis_count = font_axis_count;
    return FONT_ENGINE_OK;
}
