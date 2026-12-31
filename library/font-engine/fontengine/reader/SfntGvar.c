#include "fontengine/reader/SfntGvarInternal.h"

#include <stdlib.h>
#include <string.h>

static uint16_t read_u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int16_t read_i16(const unsigned char *bytes)
{
    const uint16_t value = read_u16(bytes);
    return value < 0x8000u ? (int16_t)value : (int16_t)((int32_t)value - 0x10000);
}

static uint32_t read_u32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

FontEngineStatus fe_sfnt_gvar_has_data(const SfntDirectory *directory, uint32_t glyph_id,
                                           int *out_has_data)
{
    const SfntTable *table;
    const unsigned char *bytes;
    uint32_t length;
    uint32_t glyph_count;
    uint32_t flags;
    uint32_t data_offset;
    uint32_t offset_bytes;
    uint32_t start;
    uint32_t end;
    if (directory == 0 || out_has_data == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_has_data = 0;
    table = fe_sfnt_directory_find(directory, 0x67766172u);
    if (table == 0)
        return FONT_ENGINE_OK;
    bytes = directory->bytes + table->offset;
    length = table->length;
    if (length < 20u || read_u16(bytes) != 1u || read_u16(bytes + 2u) != 0u)
        return FONT_ENGINE_INVALID_FONT;
    glyph_count = read_u16(bytes + 12u);
    flags = read_u16(bytes + 14u);
    data_offset = read_u32(bytes + 16u);
    if (glyph_count == 0u || glyph_id >= glyph_count || (flags & ~1u) != 0u || data_offset > length)
        return FONT_ENGINE_INVALID_FONT;
    offset_bytes = (glyph_count + 1u) * ((flags & 1u) != 0u ? 4u : 2u);
    if (offset_bytes > length - 20u)
        return FONT_ENGINE_INVALID_FONT;
    if ((flags & 1u) != 0u) {
        start = read_u32(bytes + 20u + glyph_id * 4u);
        end = read_u32(bytes + 20u + (glyph_id + 1u) * 4u);
    } else {
        start = (uint32_t)read_u16(bytes + 20u + glyph_id * 2u) * 2u;
        end = (uint32_t)read_u16(bytes + 20u + (glyph_id + 1u) * 2u) * 2u;
    }
    if (start > end || end > length - data_offset)
        return FONT_ENGINE_INVALID_FONT;
    *out_has_data = start != end;
    return FONT_ENGINE_OK;
}

double fe_gvar_tuple_scalar(const GvarTuple *tuple, uint32_t axis_count, const double *coordinates)
{
    double scalar = 1.0;
    uint32_t axis;
    for (axis = 0u; axis < axis_count; ++axis) {
        const double peak = tuple->peak[axis];
        const double coordinate = coordinates != 0 ? coordinates[axis] : 0.0;
        if (peak == 0.0)
            continue;
        if ((tuple->flags & 0x4000u) != 0u) {
            const double start = tuple->start[axis];
            const double end = tuple->end[axis];
            if (start > peak || peak > end || (start < 0.0 && end > 0.0))
                continue;
            if (coordinate < start || coordinate > end)
                return 0.0;
            if (coordinate == peak)
                continue;
            if (coordinate < peak) {
                if (peak == start)
                    return 0.0;
                scalar *= (coordinate - start) / (peak - start);
            } else {
                if (peak == end)
                    return 0.0;
                scalar *= (end - coordinate) / (end - peak);
            }
        } else {
            /* A non-intermediate tuple ends at its peak, not at the axis limit. */
            if ((peak > 0.0 && (coordinate <= 0.0 || coordinate > peak)) ||
                (peak < 0.0 && (coordinate >= 0.0 || coordinate < peak)))
                return 0.0;
            scalar *= coordinate / peak;
        }
        if (scalar == 0.0)
            return 0.0;
    }
    return scalar;
}

static int tuple_headers(const unsigned char *bytes, uint32_t length, uint32_t count, uint32_t axis_count,
                         const double *shared_tuples, uint32_t shared_count, GvarTuple *tuples,
                         uint32_t *out_data_offset)
{
    uint32_t position = 4u;
    uint32_t tuple;
    const uint32_t header_data_offset = read_u16(bytes + 2u);
    for (tuple = 0u; tuple < count; ++tuple) {
        uint32_t axis;
        uint32_t tuple_index;
        uint32_t coordinate_bytes;
        if (length - position < 4u)
            return 0;
        tuples[tuple].data_size = read_u16(bytes + position);
        tuples[tuple].flags = read_u16(bytes + position + 2u);
        position += 4u;
        tuple_index = tuples[tuple].flags & 0x0fffu;
        if ((tuples[tuple].flags & 0x8000u) != 0u) {
            coordinate_bytes = axis_count * 2u;
            if (coordinate_bytes > length - position)
                return 0;
            tuples[tuple].peak = (double *)malloc(axis_count * sizeof(double));
            if (tuples[tuple].peak == 0)
                return -1;
            for (axis = 0u; axis < axis_count; ++axis)
                tuples[tuple].peak[axis] = (double)read_i16(bytes + position + axis * 2u) / 16384.0;
            position += coordinate_bytes;
        } else {
            if (tuple_index >= shared_count)
                return 0;
            tuples[tuple].peak = (double *)(shared_tuples + tuple_index * axis_count);
        }
        if ((tuples[tuple].flags & 0x4000u) != 0u) {
            coordinate_bytes = axis_count * 4u;
            if (coordinate_bytes > length - position)
                return 0;
            tuples[tuple].start = (double *)malloc(axis_count * 2u * sizeof(double));
            if (tuples[tuple].start == 0)
                return -1;
            tuples[tuple].end = tuples[tuple].start + axis_count;
            for (axis = 0u; axis < axis_count; ++axis) {
                tuples[tuple].start[axis] = (double)read_i16(bytes + position + axis * 2u) / 16384.0;
                tuples[tuple].end[axis] =
                    (double)read_i16(bytes + position + axis_count * 2u + axis * 2u) / 16384.0;
            }
            position += coordinate_bytes;
        }
    }
    if (position > header_data_offset || header_data_offset > length)
        return 0;
    *out_data_offset = header_data_offset;
    return 1;
}

static FontEngineStatus apply_tuple(const unsigned char *data, uint32_t data_length,
                                       const uint32_t *point_numbers, uint32_t point_count, int all_points,
                                       uint32_t total_points, uint32_t outline_points, uint32_t contour_count,
                                       const uint16_t *contour_ends, const double *base_x,
                                       const double *base_y, double scalar, double *out_x, double *out_y)
{
    uint32_t position = 0u;
    uint32_t i;
    unsigned char *touched = 0;
    double *deltas = 0;
    double *packed_deltas = 0;
    touched = (unsigned char *)calloc(outline_points, 1u);
    deltas = (double *)calloc((size_t)total_points * 2u, sizeof(double));
    packed_deltas = (double *)calloc((size_t)point_count * 2u, sizeof(double));
    if ((outline_points != 0u && touched == 0) || deltas == 0 || (point_count != 0u && packed_deltas == 0)) {
        free(touched);
        free(deltas);
        free(packed_deltas);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    if (!fe_gvar_decode_deltas(data, data_length, &position, point_count, packed_deltas) ||
        !fe_gvar_decode_deltas(data, data_length, &position, point_count, packed_deltas + point_count)) {
        free(touched);
        free(deltas);
        free(packed_deltas);
        return FONT_ENGINE_INVALID_FONT;
    }
    if (scalar == 0.0) {
        free(touched);
        free(deltas);
        free(packed_deltas);
        return FONT_ENGINE_OK;
    }
    if (all_points) {
        for (i = 0u; i < outline_points; ++i)
            touched[i] = 1u;
        for (i = 0u; i < total_points; ++i) {
            out_x[i] += packed_deltas[i] * scalar;
            out_y[i] += packed_deltas[total_points + i] * scalar;
        }
    } else {
        for (i = 0u; i < point_count; ++i) {
            const uint32_t point = point_numbers[i];
            if (point < outline_points)
                touched[point] = 1u;
            deltas[point] += packed_deltas[i];
            deltas[total_points + point] += packed_deltas[point_count + i];
            out_x[point] += packed_deltas[i] * scalar;
            out_y[point] += packed_deltas[point_count + i] * scalar;
        }
        fe_gvar_interpolate_contours(contour_ends, contour_count, base_x, touched, deltas);
        fe_gvar_interpolate_contours(contour_ends, contour_count, base_y, touched, deltas + total_points);
        for (i = 0u; i < outline_points; ++i) {
            if (!touched[i]) {
                out_x[i] += deltas[i] * scalar;
                out_y[i] += deltas[total_points + i] * scalar;
            }
        }
    }
    free(touched);
    free(deltas);
    free(packed_deltas);
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gvar_apply_glyph(const SfntDirectory *directory, uint32_t glyph_id,
                                              const double *axis_coordinates, uint32_t axis_count,
                                              const uint16_t *contour_ends, uint32_t contour_count,
                                              SfntOutlinePointList *points)
{
    const SfntTable *gvar = fe_sfnt_directory_find(directory, 0x67766172u);
    const SfntTable *maxp = fe_sfnt_directory_find(directory, 0x6d617870u);
    const unsigned char *bytes;
    const unsigned char *glyph_data;
    uint32_t length;
    uint32_t font_axes;
    uint32_t shared_count;
    uint32_t shared_offset;
    uint32_t glyph_count;
    uint32_t flags;
    uint32_t data_offset;
    uint32_t offset_array_bytes;
    uint32_t start;
    uint32_t end;
    uint32_t glyph_length;
    uint32_t tuple_count;
    uint32_t shared_points_offset;
    uint32_t serialized_offset;
    uint32_t point_total;
    uint32_t i;
    double *shared_tuples = 0;
    double *base_x = 0;
    double *base_y = 0;
    double *out_x = 0;
    double *out_y = 0;
    GvarTuple *tuples = 0;
    uint32_t *shared_points = 0;
    uint32_t shared_point_count = 0u;
    int shared_all_points = 1;
    FontEngineStatus status = FONT_ENGINE_INVALID_FONT;
    if (gvar == 0 || axis_count == 0u)
        return FONT_ENGINE_OK;
    if (points == 0 || (axis_coordinates == 0 && axis_count != 0u) || maxp == 0 || maxp->length < 6u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    bytes = directory->bytes + gvar->offset;
    length = gvar->length;
    if (length < 20u || read_u16(bytes) != 1u || read_u16(bytes + 2u) != 0u)
        return FONT_ENGINE_INVALID_FONT;
    font_axes = read_u16(bytes + 4u);
    shared_count = read_u16(bytes + 6u);
    shared_offset = read_u32(bytes + 8u);
    glyph_count = read_u16(bytes + 12u);
    flags = read_u16(bytes + 14u);
    data_offset = read_u32(bytes + 16u);
    if (font_axes == 0u || font_axes > 256u || font_axes != axis_count ||
        glyph_count != read_u16(directory->bytes + maxp->offset + 4u) || glyph_id >= glyph_count ||
        shared_count > FE_GVAR_TUPLE_LIMIT || (flags & ~1u) != 0u)
        return FONT_ENGINE_INVALID_FONT;
    offset_array_bytes = (glyph_count + 1u) * ((flags & 1u) != 0u ? 4u : 2u);
    if (offset_array_bytes > length - 20u || shared_offset > length ||
        shared_count > (length - shared_offset) / (axis_count * 2u) || data_offset > length)
        return FONT_ENGINE_INVALID_FONT;
    shared_tuples = (double *)malloc((size_t)shared_count * axis_count * sizeof(double));
    if (shared_count != 0u && shared_tuples == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (i = 0u; i < shared_count * axis_count; ++i)
        shared_tuples[i] = (double)read_i16(bytes + shared_offset + i * 2u) / 16384.0;
    if ((flags & 1u) != 0u) {
        start = read_u32(bytes + 20u + glyph_id * 4u);
        end = read_u32(bytes + 20u + (glyph_id + 1u) * 4u);
    } else {
        start = (uint32_t)read_u16(bytes + 20u + glyph_id * 2u) * 2u;
        end = (uint32_t)read_u16(bytes + 20u + (glyph_id + 1u) * 2u) * 2u;
    }
    if (start > end || end > length - data_offset)
        goto cleanup;
    if (start == end) {
        status = FONT_ENGINE_OK;
        goto cleanup;
    }
    glyph_data = bytes + data_offset + start;
    glyph_length = end - start;
    if (glyph_length < 4u)
        goto cleanup;
    tuple_count = read_u16(glyph_data) & 0x0fffu;
    if (tuple_count == 0u || tuple_count > FE_GVAR_TUPLE_LIMIT)
        goto cleanup;
    tuples = (GvarTuple *)calloc(tuple_count, sizeof(*tuples));
    if (tuples == 0) {
        status = FONT_ENGINE_OUT_OF_MEMORY;
        goto cleanup;
    }
    {
        const int header_status = tuple_headers(glyph_data, glyph_length, tuple_count, axis_count,
                                                shared_tuples, shared_count, tuples, &serialized_offset);
        status = header_status == 1
                     ? FONT_ENGINE_OK
                     : (header_status < 0 ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_INVALID_FONT);
    }
    if (status != FONT_ENGINE_OK)
        goto cleanup;
    status = FONT_ENGINE_INVALID_FONT;
    point_total = points->count + 4u;
    if (points->count > FE_GVAR_POINT_LIMIT - 4u || point_total > FE_GVAR_POINT_LIMIT)
        goto cleanup;
    base_x = (double *)malloc((size_t)point_total * sizeof(double));
    base_y = (double *)malloc((size_t)point_total * sizeof(double));
    out_x = (double *)calloc(point_total, sizeof(double));
    out_y = (double *)calloc(point_total, sizeof(double));
    if (base_x == 0 || base_y == 0 || out_x == 0 || out_y == 0) {
        status = FONT_ENGINE_OUT_OF_MEMORY;
        goto cleanup;
    }
    for (i = 0u; i < points->count; ++i) {
        base_x[i] = points->points[i].x;
        base_y[i] = points->points[i].y;
    }
    for (i = 0u; i < 4u; ++i) {
        base_x[points->count + i] = points->phantom_points[i][0];
        base_y[points->count + i] = points->phantom_points[i][1];
    }
    if ((read_u16(glyph_data) & 0x8000u) != 0u) {
        uint32_t position = serialized_offset;
        const int decode_result =
            fe_gvar_decode_points(glyph_data, glyph_length, &position, point_total, &shared_points,
                                   &shared_point_count, &shared_all_points);
        if (decode_result <= 0) {
            status = decode_result < 0 ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_INVALID_FONT;
            goto cleanup;
        }
        shared_points_offset = position;
    } else {
        shared_points_offset = serialized_offset;
        shared_point_count = point_total;
    }
    if (shared_all_points && shared_point_count != point_total)
        goto cleanup;
    serialized_offset = shared_points_offset;
    for (i = 0u; i < tuple_count; ++i) {
        uint32_t tuple_end;
        uint32_t position;
        uint32_t *tuple_points = shared_points;
        uint32_t tuple_point_count = shared_point_count;
        int tuple_all_points = shared_all_points;
        double scalar = fe_gvar_tuple_scalar(&tuples[i], axis_count, axis_coordinates);
        if (tuples[i].data_size > glyph_length - serialized_offset)
            goto cleanup;
        tuple_end = serialized_offset + tuples[i].data_size;
        position = serialized_offset;
        if ((tuples[i].flags & 0x2000u) != 0u) {
            const int decode_result =
                fe_gvar_decode_points(glyph_data, tuple_end, &position, point_total, &tuple_points,
                                       &tuple_point_count, &tuple_all_points);
            if (decode_result <= 0) {
                status = decode_result < 0 ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_INVALID_FONT;
                goto cleanup;
            }
        }
        if (tuple_all_points && tuple_point_count != point_total)
            goto cleanup;
        status = apply_tuple(glyph_data + position, tuple_end - position, tuple_points, tuple_point_count,
                             tuple_all_points, point_total, points->count, contour_count, contour_ends,
                             base_x, base_y, scalar, out_x, out_y);
        if (tuple_points != shared_points)
            free(tuple_points);
        if (status != FONT_ENGINE_OK)
            goto cleanup;
        status = FONT_ENGINE_INVALID_FONT;
        serialized_offset = tuple_end;
    }
    for (i = 0u; i < points->count; ++i) {
        points->points[i].x += out_x[i];
        points->points[i].y += out_y[i];
    }
    for (i = 0u; i < 4u; ++i) {
        points->phantom_points[i][0] += out_x[points->count + i];
        points->phantom_points[i][1] += out_y[points->count + i];
    }
    status = FONT_ENGINE_OK;
cleanup:
    if (tuples != 0) {
        for (i = 0u; i < tuple_count; ++i) {
            if ((tuples[i].flags & 0x8000u) != 0u)
                free(tuples[i].peak);
            if ((tuples[i].flags & 0x4000u) != 0u)
                free(tuples[i].start);
        }
    }
    free(tuples);
    free(shared_points);
    free(shared_tuples);
    free(base_x);
    free(base_y);
    free(out_x);
    free(out_y);
    return status;
}
