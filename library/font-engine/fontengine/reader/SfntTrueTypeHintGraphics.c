#include "fontengine/reader/SfntTrueTypeHintGraphics.h"

#include "fontengine/reader/SfntTrueTypeHintRound.h"
#include "fontengine/reader/SfntTrueTypeHintMath.h"

static int hint_graphics_pop(int32_t *stack, uint32_t *stack_count, int32_t *value)
{
    if (stack == 0 || stack_count == 0 || value == 0 || *stack_count == 0)
        return 0;
    *value = stack[--*stack_count];
    return 1;
}

int fe_sfnt_truetype_hint_is_graphics_opcode(unsigned char opcode)
{
    return opcode == 0x18u || opcode == 0x19u || opcode == 0x3du || opcode == 0x7cu ||
           opcode == 0x7du || opcode == 0x7au || opcode == 0x4du || opcode == 0x4eu ||
           opcode == 0x1au || opcode == 0x1du || opcode == 0x1eu || opcode == 0x1fu ||
           opcode == 0x5eu || opcode == 0x5fu || opcode == 0x76u || opcode == 0x77u ||
           opcode == 0x10u || opcode == 0x11u || opcode == 0x12u || opcode == 0x4fu ||
           opcode == 0x7eu;
}

FontEngineStatus fe_sfnt_truetype_hint_graphics_opcode(
    unsigned char opcode, int32_t *stack, uint32_t *stack_count, double ppem, double units_per_em,
    int *round_mode, int *custom_round, double *round_period, double *round_phase,
    double *round_threshold, int32_t *minimum_distance, int32_t *single_width_value,
    int32_t *single_width_cut_in, int32_t *control_value_cut_in, int32_t *delta_base,
    int32_t *delta_shift, int *auto_flip, int32_t *rp0, int32_t *rp1, int32_t *rp2)
{
    int32_t value;
    double grid_period;
    if (stack == 0 || stack_count == 0 || round_mode == 0 || custom_round == 0 ||
        round_period == 0 || round_phase == 0 || round_threshold == 0 || minimum_distance == 0 ||
        single_width_value == 0 || single_width_cut_in == 0 || control_value_cut_in == 0 ||
        delta_base == 0 || delta_shift == 0 || auto_flip == 0 || rp0 == 0 || rp1 == 0 || rp2 == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (opcode >= 0x10u && opcode <= 0x12u) {
        if (!hint_graphics_pop(stack, stack_count, &value) || value < 0)
            return FONT_ENGINE_INVALID_FONT;
        if (opcode == 0x10u)
            *rp0 = value;
        else if (opcode == 0x11u)
            *rp1 = value;
        else
            *rp2 = value;
        return FONT_ENGINE_OK;
    }
    if (opcode == 0x18u)
        *round_mode = 0;
    else if (opcode == 0x19u)
        *round_mode = 1;
    else if (opcode == 0x3du)
        *round_mode = 2;
    else if (opcode == 0x7cu)
        *round_mode = 4;
    else if (opcode == 0x7du)
        *round_mode = 3;
    else if (opcode == 0x7au)
        *round_mode = 5;
    if (opcode == 0x18u || opcode == 0x19u || opcode == 0x3du || opcode == 0x7cu ||
        opcode == 0x7du || opcode == 0x7au) {
        *custom_round = 0;
        return FONT_ENGINE_OK;
    }
    if (opcode == 0x4fu || opcode == 0x7eu) {
        return hint_graphics_pop(stack, stack_count, &value) ? FONT_ENGINE_OK
                                                              : FONT_ENGINE_INVALID_FONT;
    }
    if (opcode == 0x4du || opcode == 0x4eu) {
        *auto_flip = opcode == 0x4du;
        return FONT_ENGINE_OK;
    }
    if (opcode == 0x76u || opcode == 0x77u) {
        if (!hint_graphics_pop(stack, stack_count, &value))
            return FONT_ENGINE_INVALID_FONT;
        grid_period = opcode == 0x77u ? (64.0 / 1.4142135623730951) : 64.0;
        if (!fe_sfnt_truetype_hint_round_parameters(value, grid_period, round_period,
                                                     round_phase, round_threshold))
            return FONT_ENGINE_INVALID_FONT;
        *custom_round = 1;
        *round_mode = 0;
        return FONT_ENGINE_OK;
    }
    if (!hint_graphics_pop(stack, stack_count, &value) || (value < 0 && opcode != 0x1fu))
        return FONT_ENGINE_INVALID_FONT;
    if (opcode == 0x1au)
        *minimum_distance = value;
    else if (opcode == 0x1du)
        *control_value_cut_in = value;
    else if (opcode == 0x1eu)
        *single_width_cut_in = value;
    else if (opcode == 0x5eu) {
        if (value > 255)
            return FONT_ENGINE_INVALID_FONT;
        *delta_base = value;
    } else if (opcode == 0x5fu) {
        if (value > 6)
            return FONT_ENGINE_INVALID_FONT;
        *delta_shift = value;
    } else if (!fe_sfnt_truetype_hint_scale_design_units(value, ppem, units_per_em,
                                                         single_width_value))
        return FONT_ENGINE_INVALID_FONT;
    return FONT_ENGINE_OK;
}
