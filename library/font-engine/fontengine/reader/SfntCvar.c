#include "fontengine/reader/SfntCvar.h"
#include "fontengine/reader/SfntGvarInternal.h"

#include <stdlib.h>

static uint16_t cvar_u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static double cvar_coord(const unsigned char *bytes)
{
    uint16_t raw = cvar_u16(bytes);
    int32_t value = raw < 0x8000u ? (int32_t)raw : (int32_t)raw - 0x10000;
    return (double)value / 16384.0;
}

FontEngineStatus fe_sfnt_cvar_deltas(const unsigned char *bytes, uint32_t length,
                                         const double *coordinates, uint16_t axis_count,
                                         uint32_t cvt_count, double *deltas)
{
    uint32_t header = 8u, data, count, i;
    uint32_t *shared = 0, shared_count = cvt_count;
    int shared_all = 1;
    FontEngineStatus status = FONT_ENGINE_INVALID_FONT;
    double peak[256], start[256], end[256];
    if (bytes == 0 || deltas == 0 || axis_count == 0u || axis_count > 256u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (length < 8u || cvar_u16(bytes) != 1u || cvar_u16(bytes + 2u) != 0u)
        return status;
    count = cvar_u16(bytes + 4u) & 0x0fffu;
    data = cvar_u16(bytes + 6u);
    if (count == 0u || data < header || data > length)
        return status;
    if ((cvar_u16(bytes + 4u) & 0x8000u) != 0u) {
        int decoded = fe_gvar_decode_points(bytes, length, &data, cvt_count, &shared, &shared_count,
                                             &shared_all);
        if (decoded <= 0) {
            free(shared);
            return decoded < 0 ? FONT_ENGINE_OUT_OF_MEMORY : status;
        }
    }
    for (i = 0u; i < count; ++i) {
        GvarTuple tuple;
        uint32_t axis, pos, limit, n = shared_count, *indices = shared;
        int all = shared_all, decoded;
        double scalar, *values;
        if (header > cvar_u16(bytes + 6u) || cvar_u16(bytes + 6u) - header < 4u)
            goto cleanup;
        tuple.data_size = cvar_u16(bytes + header);
        tuple.flags = cvar_u16(bytes + header + 2u);
        header += 4u;
        if ((tuple.flags & 0x8000u) == 0u ||
            (uint32_t)cvar_u16(bytes + 6u) - header < (uint32_t)axis_count *
                ((tuple.flags & 0x4000u) != 0u ? 6u : 2u))
            goto cleanup;
        tuple.peak = peak;
        tuple.start = start;
        tuple.end = end;
        for (axis = 0u; axis < axis_count; ++axis)
            peak[axis] = cvar_coord(bytes + header + axis * 2u);
        header += (uint32_t)axis_count * 2u;
        if ((tuple.flags & 0x4000u) != 0u) {
            for (axis = 0u; axis < axis_count; ++axis) {
                start[axis] = cvar_coord(bytes + header + axis * 2u);
                end[axis] = cvar_coord(bytes + header + ((uint32_t)axis_count + axis) * 2u);
            }
            header += (uint32_t)axis_count * 4u;
        }
        if (data > length || tuple.data_size > length - data)
            goto cleanup;
        limit = data + tuple.data_size;
        pos = data;
        if ((tuple.flags & 0x2000u) != 0u) {
            decoded = fe_gvar_decode_points(bytes, limit, &pos, cvt_count, &indices, &n, &all);
            if (decoded <= 0) {
                if (decoded < 0)
                    status = FONT_ENGINE_OUT_OF_MEMORY;
                goto cleanup;
            }
        }
        values = n != 0u ? (double *)malloc((size_t)n * sizeof(double)) : 0;
        if (n != 0u && values == 0) {
            if (indices != shared)
                free(indices);
            status = FONT_ENGINE_OUT_OF_MEMORY;
            goto cleanup;
        }
        decoded = fe_gvar_decode_deltas(bytes, limit, &pos, n, values);
        scalar = fe_gvar_tuple_scalar(&tuple, axis_count, coordinates);
        if (decoded) {
            for (axis = 0u; axis < n; ++axis)
                deltas[all ? axis : indices[axis]] += values[axis] * scalar;
        }
        free(values);
        if (indices != shared)
            free(indices);
        if (!decoded)
            goto cleanup;
        data = limit;
    }
    status = FONT_ENGINE_OK;
cleanup:
    free(shared);
    return status;
}
