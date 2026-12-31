#include "fontengine/reader/SfntAvar2.h"

#include <math.h>

static uint32_t avar2_u32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
           ((uint32_t)bytes[2] << 8) | bytes[3];
}

FontEngineStatus fe_sfnt_avar2_apply(const unsigned char *table, uint32_t length,
                                         uint32_t offsets, double *coordinates, uint16_t axis_count)
{
    uint32_t map_offset, store_offset;
    uint16_t axis;
    double mapped[256];
    SfntHvar *store = 0;
    FontEngineStatus status = FONT_ENGINE_OK;
    if (table == 0 || coordinates == 0 || axis_count == 0u || axis_count > 256u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (offsets > length || length - offsets < 8u)
        return FONT_ENGINE_INVALID_FONT;
    map_offset = avar2_u32(table + offsets);
    store_offset = avar2_u32(table + offsets + 4u);
    if ((map_offset != 0u && (map_offset < offsets + 8u || map_offset >= length)) ||
        (store_offset != 0u && (store_offset < offsets + 8u || store_offset >= length)))
        return FONT_ENGINE_INVALID_FONT;
    for (axis = 0u; axis < axis_count; ++axis)
        mapped[axis] = floor(coordinates[axis] * 16384.0 + 0.5) / 16384.0;
    if (store_offset != 0u) {
        status = fe_sfnt_item_variation_store_open(table, length, store_offset, mapped, axis_count, &store);
        if (status != FONT_ENGINE_OK)
            return status;
        for (axis = 0u; axis < axis_count; ++axis) {
            double delta;
            status = fe_sfnt_delta_set_index_map_delta(table, length, map_offset, axis, store, &delta);
            if (status != FONT_ENGINE_OK)
                break;
            coordinates[axis] = mapped[axis] + floor(delta + 0.5) / 16384.0;
            if (coordinates[axis] < -1.0)
                coordinates[axis] = -1.0;
            else if (coordinates[axis] > 1.0)
                coordinates[axis] = 1.0;
        }
        fe_sfnt_hvar_close(store);
    } else {
        for (axis = 0u; axis < axis_count; ++axis)
            coordinates[axis] = mapped[axis];
    }
    return status == FONT_ENGINE_NOT_FOUND ? FONT_ENGINE_INVALID_FONT : status;
}
