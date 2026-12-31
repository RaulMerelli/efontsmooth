#include "fontengine/reader/SfntTrueTypeHint.h"
#include "fontengine/reader/SfntTrueTypeHintState.h"
#include "fontengine/reader/SfntTrueTypeHintDevice.h"
#include "fontengine/reader/SfntTrueTypeHintDelta.h"
#include "fontengine/reader/SfntTrueTypeHintGraphics.h"
#include "fontengine/reader/SfntTrueTypeHintMath.h"
#include "fontengine/reader/SfntTrueTypeHintPoint.h"
#include "fontengine/reader/SfntTrueTypeHintPointOps.h"
#include "fontengine/reader/SfntTrueTypeHintProgram.h"
#include "fontengine/reader/SfntTrueTypeHintRound.h"
#include "fontengine/reader/SfntTrueTypeHintStack.h"
#include "fontengine/reader/SfntTrueTypeHintVariation.h"
#include "fontengine/reader/SfntTrueTypeHintVectors.h"
#include "fontengine/reader/SfntTrueTypeHintZone.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static int hint_pop(TrueTypeHintState *state, int32_t *value)
{
    if (state->stack_count == 0)
        return 0;
    *value = state->stack[--state->stack_count];
    return 1;
}
static int hint_push(TrueTypeHintState *state, int32_t value)
{
    if (state->stack_count >= state->stack_capacity)
        return 0;
    state->stack[state->stack_count++] = value;
    return 1;
}
static const TrueTypeHintFunction *hint_find_function(TrueTypeHintState *state, int32_t id)
{
    uint32_t index;
    const TrueTypeHintFunction *functions =
        state->shared_functions != 0 ? state->shared_functions : state->functions;
    for (index = 0u; index < state->function_count; ++index)
        if (functions[index].id == id)
            return &functions[index];
    return 0;
}
typedef struct HintExecuteFunctionMemo {
    int32_t id;
    uint32_t index;
    unsigned char valid;
} HintExecuteFunctionMemo;
static const TrueTypeHintFunction *hint_find_execute_function(TrueTypeHintState *state, int32_t id,
                                                                 HintExecuteFunctionMemo *memo)
{
    const TrueTypeHintFunction *functions =
        state->shared_functions != 0 ? state->shared_functions : state->functions;
    if (memo->valid && memo->id == id && memo->index < state->function_count &&
        functions[memo->index].id == id)
        return &functions[memo->index];
    {
        uint32_t index;
        for (index = 0u; index < state->function_count; ++index) {
            if (functions[index].id == id) {
                memo->id = id;
                memo->index = index;
                memo->valid = 1u;
                return &functions[index];
            }
        }
    }
    return 0;
}
static int hint_has_vacuform_round_signature(TrueTypeHintState *state)
{
    static const unsigned char signature[] = {0x45u, 0x23u, 0x46u, 0x60u, 0x20u, 0xb0u, 0x26u};
    const TrueTypeHintFunction *function = hint_find_function(state, 0);
    return function != 0 && function->length >= sizeof(signature) &&
           memcmp(function->program, signature, sizeof(signature)) == 0;
}

static FontEngineStatus hint_define_function(TrueTypeHintState *state, int32_t id,
                                                const unsigned char *program, uint32_t program_length,
                                                uint32_t *cursor)
{
    uint32_t end;
    TrueTypeHintFunction *function;
    const TrueTypeHintFunction *existing;
    if (state->shared_functions != 0)
        return FONT_ENGINE_INVALID_FONT;
    if (!fe_sfnt_truetype_hint_find_function_end(program, program_length, *cursor, &end))
        return FONT_ENGINE_INVALID_FONT;
    existing = hint_find_function(state, id);
    if (existing == 0) {
        if (state->function_count >= FE_TT_HINT_FUNCTION_LIMIT)
            return FONT_ENGINE_UNSUPPORTED;
        function = &state->functions[state->function_count++];
    } else
        function = &state->functions[existing - state->functions];
    function->id = id;
    function->program = program + *cursor;
    function->length = end - *cursor;
    *cursor = end + 1u;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_truetype_hint_execute(TrueTypeHintState *state,
                                                   SfntOutlinePointList *points,
                                                   const unsigned char *program, uint32_t program_length,
                                                   uint32_t call_depth, int is_function,
                                                   int allow_definitions)
{
    uint32_t cursor = 0u;
    FontEngineStatus status;
    HintExecuteFunctionMemo function_memo;
    function_memo.id = 0;
    function_memo.index = 0u;
    function_memo.valid = 0u;
    while (cursor < program_length) {
        unsigned char opcode = program[cursor++];
        if (state->instruction_budget == 0)
            return FONT_ENGINE_INVALID_FONT;
        --state->instruction_budget;
        if (((opcode == 0x36u || opcode == 0x37u) && state->stack_count != 0u &&
             state->stack[state->stack_count - 1u] == 0) ||
            (((opcode >= 0x06u && opcode <= 0x09u) || opcode == 0x86u || opcode == 0x87u) &&
             (state->zp1 == 0 || state->zp2 == 0) && state->stack_count >= 2u)) {
            status = fe_sfnt_truetype_hint_zone_prepare_for_instruction(
                opcode, state->stack, state->stack_count, state->zp1, state->zp2, &state->twilight,
                state->twilight_point_count, state->ppem, state->point_size, state->units_per_em,
                &state->original_twilight, &state->twilight_touched);
            if (status != FONT_ENGINE_OK)
                return status;
        }
        if (opcode >= 0xb0u && opcode <= 0xb7u) {
            uint32_t count = (uint32_t)(opcode - 0xb0u) + 1u;
            uint32_t index;
            if (count > program_length - cursor)
                return FONT_ENGINE_INVALID_FONT;
            for (index = 0u; index < count; ++index)
                if (!hint_push(state, program[cursor++]))
                    return FONT_ENGINE_INVALID_FONT;
        } else if (opcode >= 0xb8u && opcode <= 0xbfu) {
            uint32_t count = (uint32_t)(opcode - 0xb8u) + 1u;
            uint32_t index;
            if (count > (program_length - cursor) / 2u)
                return FONT_ENGINE_INVALID_FONT;
            for (index = 0u; index < count; ++index) {
                int16_t value = (int16_t)(((uint16_t)program[cursor] << 8) | program[cursor + 1u]);
                cursor += 2u;
                if (!hint_push(state, value))
                    return FONT_ENGINE_INVALID_FONT;
            }
        } else if (opcode == 0x40u || opcode == 0x41u) {
            uint32_t count;
            uint32_t index;
            if (cursor >= program_length)
                return FONT_ENGINE_INVALID_FONT;
            count = program[cursor++];
            if (count > (program_length - cursor) / (opcode == 0x41u ? 2u : 1u))
                return FONT_ENGINE_INVALID_FONT;
            for (index = 0u; index < count; ++index) {
                int32_t value;
                if (opcode == 0x41u) {
                    value = (int16_t)(((uint16_t)program[cursor] << 8) | program[cursor + 1u]);
                    cursor += 2u;
                } else
                    value = program[cursor++];
                if (!hint_push(state, value))
                    return FONT_ENGINE_INVALID_FONT;
            }
        } else if (opcode == 0x42u || opcode == 0x43u) {
            int32_t location, value;
            if (opcode == 0x42u) {
                if (!hint_pop(state, &value) || !hint_pop(state, &location) || location < 0 ||
                    (uint32_t)location >= state->storage_count)
                    return FONT_ENGINE_INVALID_FONT;
                state->storage[location] = value;
            } else {
                if (!hint_pop(state, &location) || location < 0 || (uint32_t)location >= state->storage_count)
                    return FONT_ENGINE_INVALID_FONT;
                if (location == 8 && points != 0 && points->hint_compatibility &&
                    points->hint_iup_mask == 3u && hint_has_vacuform_round_signature(state)) {
                    if (!hint_push(state, 0))
                        return FONT_ENGINE_INVALID_FONT;
                } else if (!hint_push(state, state->storage[location]))
                    return FONT_ENGINE_INVALID_FONT;
            }
        } else if (opcode == 0x44u || opcode == 0x45u || opcode == 0x70u) {
            int32_t location, value;
            if (opcode == 0x45u) {
                if (!hint_pop(state, &location) || location < 0 || (uint32_t)location >= state->cvt_count ||
                    !hint_push(state, state->cvt[location]))
                    return FONT_ENGINE_INVALID_FONT;
            } else {
                if (!hint_pop(state, &value) || !hint_pop(state, &location) || location < 0 ||
                    (uint32_t)location >= state->cvt_count)
                    return FONT_ENGINE_INVALID_FONT;
                if (opcode == 0x70u && !fe_sfnt_truetype_hint_scale_design_units(
                                           value, state->ppem, state->units_per_em, &value))
                    return FONT_ENGINE_INVALID_FONT;
                state->cvt[location] = value;
            }
        } else if (opcode == 0x13u || opcode == 0x14u || opcode == 0x15u || opcode == 0x16u) {
            status = fe_sfnt_truetype_hint_zone_set_pointer(
                opcode, state->stack, &state->stack_count, &state->twilight, state->twilight_point_count,
                state->ppem, state->point_size, state->units_per_em, &state->original_twilight,
                &state->twilight_touched, &state->zp0, &state->zp1, &state->zp2);
            if (status != FONT_ENGINE_OK)
                return status;
        } else if (opcode <= 0x0eu || opcode == 0x86u || opcode == 0x87u) {
            status = fe_sfnt_truetype_hint_vectors_opcode(
                &state->vectors, points, &state->twilight, state->original_points, state->original_twilight,
                state->zp1, state->zp2, opcode, state->stack, &state->stack_count, state->stack_capacity,
                &state->axis);
            if (status != FONT_ENGINE_OK)
                return status;
        } else if (opcode == 0x5du || opcode == 0x71u || opcode == 0x72u ||
                   (opcode >= 0x73u && opcode <= 0x75u)) {
            status = fe_sfnt_truetype_hint_delta_opcode(
                points, &state->twilight, state->zp0, opcode, &state->vectors, state->ppem,
                state->units_per_em, state->delta_base, state->delta_shift, state->stack, &state->stack_count,
                state->cvt, state->cvt_count, state->touched, state->twilight_touched);
            if (status != FONT_ENGINE_OK)
                return status;
        } else if (fe_sfnt_truetype_hint_is_point_opcode(opcode)) {
            FontEngineStatus point_status;
            if (!fe_sfnt_truetype_hint_zone_opcode_supported(opcode, state->zp0, state->zp1, state->zp2))
                return FONT_ENGINE_UNSUPPORTED;
            point_status = fe_sfnt_truetype_hint_point_opcode(
                points, &state->twilight, &state->vectors, state->zp0, state->zp1, state->zp2, opcode,
                state->program_stage, state->axis, state->ppem, state->units_per_em, state->round_mode,
                state->custom_round, state->round_period, state->round_phase, state->round_threshold,
                state->stack, &state->stack_count, state->stack_capacity, state->cvt, state->cvt_count,
                &state->rp0, &state->rp1, &state->rp2, &state->loop, state->original_points,
                state->minimum_distance, state->single_width_value, state->single_width_cut_in,
                state->control_value_cut_in, state->auto_flip, state->touched, state->original_twilight,
                state->twilight_touched, state->contour_ends, state->contour_count);
            if (point_status != FONT_ENGINE_OK) {
                return point_status;
            }
        } else if (fe_sfnt_truetype_hint_is_graphics_opcode(opcode)) {
            status = fe_sfnt_truetype_hint_graphics_opcode(
                opcode, state->stack, &state->stack_count, state->ppem, state->units_per_em,
                &state->round_mode, &state->custom_round, &state->round_period, &state->round_phase,
                &state->round_threshold, &state->minimum_distance, &state->single_width_value,
                &state->single_width_cut_in, &state->control_value_cut_in, &state->delta_base,
                &state->delta_shift, &state->auto_flip, &state->rp0, &state->rp1, &state->rp2);
            if (status != FONT_ENGINE_OK)
                return status;
        } else if (opcode == 0x4bu || opcode == 0x4cu) {
            FontEngineStatus device_status =
                fe_sfnt_truetype_hint_device_push(opcode, state->ppem, state->point_size, state->stack,
                                                   &state->stack_count, state->stack_capacity);
            if (device_status != FONT_ENGINE_OK)
                return device_status;
        } else if (opcode == 0x2cu) {
            int32_t id;
            if ((allow_definitions & 1) == 0 || is_function || !hint_pop(state, &id) || id < 0)
                return FONT_ENGINE_INVALID_FONT;
            status = hint_define_function(state, id, program, program_length, &cursor);
            if (status != FONT_ENGINE_OK)
                return status;
        } else if (opcode == 0x89u) {
            int32_t custom_opcode;
            if ((allow_definitions & 2) == 0 || is_function || !hint_pop(state, &custom_opcode) ||
                custom_opcode < 0 || custom_opcode > 255)
                return FONT_ENGINE_INVALID_FONT;
            status = hint_define_function(state, -1 - custom_opcode, program, program_length, &cursor);
            if (status != FONT_ENGINE_OK)
                return status;
        } else if (opcode == 0x2au) {
            int32_t id;
            int32_t count;
            int32_t call_index;
            const TrueTypeHintFunction *function;
            if (!hint_pop(state, &id) || !hint_pop(state, &count) || id < 0 || count < 0 || count > 32767 ||
                call_depth >= FE_TT_HINT_CALL_DEPTH_LIMIT)
                return FONT_ENGINE_INVALID_FONT;
            function = hint_find_execute_function(state, id, &function_memo);
            if (function == 0)
                return FONT_ENGINE_INVALID_FONT;
            for (call_index = 0; call_index < count; ++call_index) {
                FontEngineStatus status = fe_sfnt_truetype_hint_execute(
                    state, points, function->program, function->length, call_depth + 1u, 1, 0);
                if (status != FONT_ENGINE_OK)
                    return status;
            }
        } else if (opcode == 0x2bu) {
            int32_t id;
            const TrueTypeHintFunction *function;
            FontEngineStatus status;
            if (!hint_pop(state, &id) || id < 0 || call_depth >= FE_TT_HINT_CALL_DEPTH_LIMIT)
                return FONT_ENGINE_INVALID_FONT;
            function = hint_find_execute_function(state, id, &function_memo);
            if (function == 0)
                return FONT_ENGINE_INVALID_FONT;
            status = fe_sfnt_truetype_hint_execute(state, points, function->program, function->length,
                                                    call_depth + 1u, 1, 0);
            if (status != FONT_ENGINE_OK)
                return status;
        } else if (opcode == 0x2du) {
            return is_function ? FONT_ENGINE_OK : FONT_ENGINE_INVALID_FONT;
        } else if (opcode == 0x8eu) {
            int32_t selector, value;
            uint16_t mask;
            if (!hint_pop(state, &selector) || !hint_pop(state, &value) || selector < 1 || selector > 3)
                return FONT_ENGINE_INVALID_FONT;
            mask = (uint16_t)(1u << ((uint32_t)selector - 1u));
            if ((selector == 1 && value != 0 && value != 1) || (selector == 2 && value != 0 && value != 2) ||
                (selector == 3 && value != 0 && value != 4))
                return FONT_ENGINE_INVALID_FONT;
            if ((selector == 3 && (state->program_stage == 2u || state->program_stage == 3u)) ||
                (selector != 3 && state->program_stage == 2u)) {
                if (value != 0)
                    state->instruction_control |= mask;
                else
                    state->instruction_control &= (uint16_t)~mask;
                if (selector == 3 && state->program_stage == 3u) {
                    points->hint_native_cleartype = (unsigned char)(value != 0);
                    points->hint_compatibility =
                        (unsigned char)((points->hint_render_flags &
                                         (FONT_ENGINE_RENDER_CLEARTYPE |
                                          FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING)) != 0u &&
                                        value == 0);
                    state->twilight.hint_native_cleartype = points->hint_native_cleartype;
                    state->twilight.hint_compatibility = points->hint_compatibility;
                }
            }
        } else if (opcode == 0x85u || opcode == 0x8du) {
            int32_t value;
            if (!hint_pop(state, &value))
                return FONT_ENGINE_INVALID_FONT;
            if (opcode == 0x85u) {
                unsigned int threshold = (unsigned int)value & 0xffu;
                double ppem = floor(state->ppem + 0.5);
                int enabled = state->scan_control != 0u;
                if (threshold == 0xffu)
                    enabled = 1;
                else if (threshold == 0)
                    enabled = 0;
                else {
                    if ((value & 0x0100) != 0 && ppem <= (double)threshold)
                        enabled = 1;
                    if ((value & 0x0800) != 0 && ppem > (double)threshold)
                        enabled = 0;
                    /* Glyph rasterization currently uses unrotated, unstretched ppem. */
                }
                state->scan_control = enabled ? 0x01ffu : 0u;
            } else if (value >= 0)
                state->scan_type = (uint16_t)value;
        } else if (opcode == 0x91u && state->variation_axis_count != 0u) {
            FontEngineStatus variation_status = fe_sfnt_truetype_hint_variation_push(
                state->variation_coordinates, state->variation_axis_count, state->stack, &state->stack_count,
                state->stack_capacity);
            if (variation_status != FONT_ENGINE_OK)
                return variation_status;
        } else if ((opcode >= 0x20u && opcode <= 0x26u) || opcode == 0x8au) {
            FontEngineStatus stack_status = fe_sfnt_truetype_hint_stack(state->stack, &state->stack_count,
                                                                            state->stack_capacity, opcode);
            if (stack_status != FONT_ENGINE_OK)
                return stack_status;
        } else if (opcode >= 0x68u && opcode <= 0x6bu) {
            double rounded;
            if (state->stack_count == 0)
                return FONT_ENGINE_INVALID_FONT;
            rounded = (state->program_stage == 3u && fe_sfnt_truetype_hint_native_x(points, &state->vectors))
                          ? (double)state->stack[state->stack_count - 1u]
                          : fe_sfnt_truetype_hint_round((double)state->stack[state->stack_count - 1u],
                                                         state->round_mode, state->custom_round,
                                                         state->round_period, state->round_phase,
                                                         state->round_threshold);
            if (!isfinite(rounded) || rounded < -2147483648.0 || rounded > 2147483647.0)
                return FONT_ENGINE_INVALID_FONT;
            state->stack[state->stack_count - 1u] = (int32_t)rounded;
        } else if (opcode == 0x56u || opcode == 0x57u) {
            int32_t value, rounded;
            double fixed;
            if (!hint_pop(state, &value))
                return FONT_ENGINE_INVALID_FONT;
            fixed =
                fe_sfnt_truetype_hint_round((double)value, state->round_mode, state->custom_round,
                                             state->round_period, state->round_phase, state->round_threshold);
            if (!isfinite(fixed) || fixed < -2147483648.0 || fixed > 2147483647.0)
                return FONT_ENGINE_INVALID_FONT;
            rounded = (int32_t)fixed;
            /* Test bit 6 of the rounded F26Dot6 value, including negatives. */
            if (!hint_push(state, opcode == 0x56u ? (rounded & 64) != 0 : (rounded & 64) == 0))
                return FONT_ENGINE_INVALID_FONT;
        } else if (opcode == 0x50u || opcode == 0x51u || opcode == 0x52u || opcode == 0x53u ||
                   opcode == 0x54u || opcode == 0x55u || opcode == 0x5au || opcode == 0x5bu ||
                   opcode == 0x5cu || (opcode >= 0x60u && opcode <= 0x67u) || opcode == 0x8bu ||
                   opcode == 0x8cu || opcode == 0x88u) {
            FontEngineStatus math_status = fe_sfnt_truetype_hint_math(state->stack, &state->stack_count,
                                                                          opcode, state->hint_render_flags);
            if (math_status != FONT_ENGINE_OK)
                return math_status;
        } else if (opcode == 0x58u) {
            int32_t condition;
            uint32_t target;
            if (!hint_pop(state, &condition))
                return FONT_ENGINE_INVALID_FONT;
            if (condition == 0) {
                if (!fe_sfnt_truetype_hint_find_if_boundary(program, program_length, cursor, 1, &target))
                    return FONT_ENGINE_INVALID_FONT;
                cursor = target;
            }
        } else if (opcode == 0x1bu) {
            uint32_t target;
            if (!fe_sfnt_truetype_hint_find_if_boundary(program, program_length, cursor, 0, &target))
                return FONT_ENGINE_INVALID_FONT;
            cursor = target;
        } else if (opcode == 0x59u) {
            continue;
        } else if (opcode >= 0x6cu && opcode <= 0x6fu) {
            continue;
        } else if (opcode == 0x1cu || opcode == 0x78u || opcode == 0x79u) {
            int32_t condition = 1;
            int32_t offset;
            int64_t target;
            uint32_t opcode_position = cursor - 1u;
            if (opcode != 0x1cu && !hint_pop(state, &condition))
                return FONT_ENGINE_INVALID_FONT;
            if (!hint_pop(state, &offset))
                return FONT_ENGINE_INVALID_FONT;
            if ((opcode == 0x1cu || (opcode == 0x78u && condition != 0) ||
                 (opcode == 0x79u && condition == 0))) {
                target = (int64_t)opcode_position + offset;
                if (target < 0 || target > program_length)
                    return FONT_ENGINE_INVALID_FONT;
                cursor = (uint32_t)target;
            }
        } else {
            const TrueTypeHintFunction *function =
                hint_find_execute_function(state, -1 - (int32_t)opcode, &function_memo);
            if (function == 0 || call_depth >= FE_TT_HINT_CALL_DEPTH_LIMIT)
                return FONT_ENGINE_UNSUPPORTED;
            status = fe_sfnt_truetype_hint_execute(state, points, function->program, function->length,
                                                    call_depth + 1u, 1, 0);
            if (status != FONT_ENGINE_OK)
                return status;
        }
    }
    return FONT_ENGINE_OK;
}
