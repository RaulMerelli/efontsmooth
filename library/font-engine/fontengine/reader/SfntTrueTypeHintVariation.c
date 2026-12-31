#include "fontengine/reader/SfntTrueTypeHintVariation.h"

#include <math.h>

FontEngineStatus fe_sfnt_truetype_hint_variation_push(const double *coordinates, uint16_t axis_count,
                                                          int32_t *stack, uint32_t *stack_count,
                                                          uint32_t stack_capacity)
{
    uint16_t axis;
    if (stack == 0 || stack_count == 0 || *stack_count > stack_capacity ||
        (uint32_t)axis_count > stack_capacity - *stack_count)
        return FONT_ENGINE_INVALID_FONT;
    for (axis = 0u; axis < axis_count; ++axis) {
        const double normalized = coordinates != 0 ? coordinates[axis] : 0.0;
        double fixed_value;
        int32_t adjusted, coordinate;
        if (!isfinite(normalized) || normalized < -1.0 || normalized > 1.0)
            return FONT_ENGINE_INVALID_FONT;
        fixed_value = floor(normalized * 65536.0 + 0.5);
        if (fixed_value < -65536.0 || fixed_value > 65536.0)
            return FONT_ENGINE_INVALID_FONT;
        adjusted = (int32_t)fixed_value + 2;
        coordinate = adjusted / 4;
        if (adjusted < 0 && adjusted % 4 != 0)
            --coordinate;
        if (coordinate < -16384 || coordinate > 16384)
            return FONT_ENGINE_INVALID_FONT;
        stack[(*stack_count)++] = coordinate;
    }
    return FONT_ENGINE_OK;
}
