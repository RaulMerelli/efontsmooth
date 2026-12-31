#include "fontengine/core/FontEngineSfntColorVariation.h"

/* COLR coordinates can extend beyond the encoded integer range after variation.
 * Preserve fractional deltas until the coordinate is used for painting. */
FontEngineStatus font_engine_colr_var_coordinate(const unsigned char *colr, uint32_t colr_length,
                                                        const SfntHvar *variation_store,
                                                        uint32_t var_index_base, uint32_t sequence_index,
                                                        int32_t base_value, double *out_value)
{
    uint32_t map_offset;
    double delta;
    FontEngineStatus status;
    if (colr == 0 || out_value == 0 || colr_length < 34u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_value = (double)base_value;
    if (var_index_base == 0xffffffffu)
        return FONT_ENGINE_OK;
    if (var_index_base > 0xffffffffu - sequence_index)
        return FONT_ENGINE_INVALID_FONT;
    map_offset =
        ((uint32_t)colr[26] << 24) | ((uint32_t)colr[27] << 16) | ((uint32_t)colr[28] << 8) | colr[29];
    status = fe_sfnt_delta_set_index_map_delta(colr, colr_length, map_offset,
                                                var_index_base + sequence_index, variation_store, &delta);
    if (status != FONT_ENGINE_OK)
        return status == FONT_ENGINE_NOT_FOUND ? FONT_ENGINE_INVALID_FONT : status;
    *out_value += delta;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_colr_var_value(const unsigned char *colr, uint32_t colr_length,
                                                   const SfntHvar *variation_store,
                                                   uint32_t var_index_base, uint32_t sequence_index,
                                                   int32_t base_value, int32_t minimum, int32_t maximum,
                                                   int32_t *out_value)
{
    double value;
    FontEngineStatus status;
    if (out_value == 0 || minimum > maximum)
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = font_engine_colr_var_coordinate(colr, colr_length, variation_store, var_index_base,
                                                 sequence_index, base_value, &value);
    if (status != FONT_ENGINE_OK)
        return status;
    if (value <= minimum)
        *out_value = minimum;
    else if (value >= maximum)
        *out_value = maximum;
    else
        *out_value = (int32_t)(value >= 0.0 ? value + 0.5 : value - 0.5);
    return FONT_ENGINE_OK;
}
