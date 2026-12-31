#include "fontengine/reader/SfntTrueTypeHintMath.h"
#include "fontengine/reader/SfntTrueTypeHintInfo.h"

#include <math.h>

int16_t fe_sfnt_truetype_hint_read_i16(const unsigned char *bytes)
{
    uint16_t value = (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
    return value < 0x8000u ? (int16_t)value : (int16_t)((int32_t)value - 0x10000);
}

int fe_sfnt_truetype_hint_scale_design_units(double value, double ppem, double units_per_em, int32_t *out)
{
    double scaled;
    double rounded;
    if (out == 0 || !(units_per_em > 0.0) || !(ppem > 0.0))
        return 0;
    scaled = (double)value * ppem * 64.0 / units_per_em;
    if (!isfinite(scaled) || scaled < -2147483648.0 || scaled > 2147483647.0)
        return 0;
    rounded = scaled < 0.0 ? ceil(scaled - 0.5) : floor(scaled + 0.5);
    if (rounded < -2147483648.0 || rounded > 2147483647.0)
        return 0;
    *out = (int32_t)rounded;
    return 1;
}

static int hint_math_store(int64_t value, int32_t *out)
{
    if (value < (-2147483647L - 1L) || value > 2147483647L)
        return 0;
    *out = (int32_t)value;
    return 1;
}

static int hint_math_binary_opcode(unsigned char opcode)
{
    return (opcode >= 0x50u && opcode <= 0x55u) || opcode == 0x5au || opcode == 0x5bu ||
           (opcode >= 0x60u && opcode <= 0x63u) || opcode == 0x8bu || opcode == 0x8cu;
}

FontEngineStatus fe_sfnt_truetype_hint_math(int32_t *stack, uint32_t *stack_count, unsigned char opcode,
                                                uint32_t render_flags)
{
    int32_t top, below, result;
    int64_t wide;
    if (stack == 0 || stack_count == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (opcode == 0x88u) {
        if (*stack_count == 0u)
            return FONT_ENGINE_INVALID_FONT;
        stack[*stack_count - 1u] = fe_sfnt_truetype_hint_get_info(stack[*stack_count - 1u], render_flags);
        return FONT_ENGINE_OK;
    }
    if (hint_math_binary_opcode(opcode)) {
        if (*stack_count < 2u)
            return FONT_ENGINE_INVALID_FONT;
        top = stack[--*stack_count];
        below = stack[--*stack_count];
        if (opcode == 0x60u)
            wide = (int64_t)below + top;
        else if (opcode == 0x61u)
            wide = (int64_t)below - top;
        else if (opcode == 0x62u) {
            if (top == 0)
                return FONT_ENGINE_INVALID_FONT;
            wide = ((int64_t)below * 64L) / top;
        } else if (opcode == 0x63u) {
            int64_t product = (int64_t)below * top;
            /* TrueType MUL rounds its F26Dot6 result to the nearest unit. */
            wide = product < 0 ? -((-product + 32L) / 64L) : (product + 32L) / 64L;
        } else if (opcode == 0x50u)
            wide = below < top;
        else if (opcode == 0x51u)
            wide = below <= top;
        else if (opcode == 0x52u)
            wide = below > top;
        else if (opcode == 0x53u)
            wide = below >= top;
        else if (opcode == 0x54u)
            wide = below == top;
        else if (opcode == 0x55u)
            wide = below != top;
        else if (opcode == 0x5au)
            wide = below != 0 && top != 0;
        else if (opcode == 0x5bu)
            wide = below != 0 || top != 0;
        else if (opcode == 0x8bu)
            wide = below > top ? below : top;
        else
            wide = below < top ? below : top;
        if (!hint_math_store(wide, &result))
            return FONT_ENGINE_INVALID_FONT;
        stack[(*stack_count)++] = result;
        return FONT_ENGINE_OK;
    }
    if (opcode == 0x5cu || (opcode >= 0x64u && opcode <= 0x67u)) {
        int64_t value;
        if (*stack_count == 0u)
            return FONT_ENGINE_INVALID_FONT;
        value = stack[--*stack_count];
        if (opcode == 0x5cu)
            wide = value == 0;
        else if (opcode == 0x64u)
            wide = value < 0 ? -value : value;
        else if (opcode == 0x65u)
            wide = -value;
        else if (opcode == 0x66u) {
            wide = (value / 64) * 64;
            if (value < 0 && value % 64 != 0)
                wide -= 64;
        } else {
            wide = (value / 64) * 64;
            if (value > 0 && value % 64 != 0)
                wide += 64;
        }
        if (!hint_math_store(wide, &result))
            return FONT_ENGINE_INVALID_FONT;
        stack[(*stack_count)++] = result;
        return FONT_ENGINE_OK;
    }
    return FONT_ENGINE_UNSUPPORTED;
}
