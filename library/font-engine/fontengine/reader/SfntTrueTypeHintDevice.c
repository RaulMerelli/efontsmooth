#include "fontengine/reader/SfntTrueTypeHintDevice.h"

#include <math.h>

FontEngineStatus fe_sfnt_truetype_hint_device_push(unsigned char opcode, double ppem, double point_size,
                                                       int32_t *stack, uint32_t *stack_count,
                                                       uint32_t stack_capacity)
{
    double value;
    if (stack == 0 || stack_count == 0 || *stack_count >= stack_capacity)
        return FONT_ENGINE_INVALID_FONT;
    if (opcode == 0x4bu) {
        value = floor(ppem + 0.5);
        if (!isfinite(value) || value < 0.0 || value > 2147483647.0)
            return FONT_ENGINE_INVALID_FONT;
    } else if (opcode == 0x4cu) {
        if (!(point_size > 0.0))
            return FONT_ENGINE_UNSUPPORTED;
        value = floor(point_size * 64.0 + 0.5);
        if (!isfinite(value) || value > 2147483647.0)
            return FONT_ENGINE_INVALID_FONT;
    } else
        return FONT_ENGINE_UNSUPPORTED;
    stack[(*stack_count)++] = (int32_t)value;
    return FONT_ENGINE_OK;
}
