#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#define TYPE3_MAX_COMMANDS 100000u
#define TYPE3_MAX_OPERATIONS 2000000u
#define TYPE3_MAX_DEPTH 32u
#define TYPE3_COORD_LIMIT 10000000.0

static int same(const unsigned char *bytes, uint32_t length, const char *text)
{
    size_t text_length = strlen(text);
    return length == text_length && memcmp(bytes, text, text_length) == 0;
}

static int append_command(FontEngineVectorCommand **commands, uint32_t *count, uint32_t *capacity,
                          const FontEngineVectorCommand *command)
{
    FontEngineVectorCommand *replacement;
    uint32_t next_capacity;
    if (*count >= TYPE3_MAX_COMMANDS)
        return 0;
    if (*count == *capacity) {
        next_capacity = *capacity == 0u ? 32u : *capacity * 2u;
        if (next_capacity > TYPE3_MAX_COMMANDS)
            next_capacity = TYPE3_MAX_COMMANDS;
        replacement =
            (FontEngineVectorCommand *)realloc(*commands, (size_t)next_capacity * sizeof(**commands));
        if (replacement == 0)
            return 0;
        *commands = replacement;
        *capacity = next_capacity;
    }
    (*commands)[(*count)++] = *command;
    return 1;
}

static int push_value(PsExecution *state, const PsValue *value)
{
    if (state->stack_count >= 256u)
        return 0;
    state->stack[state->stack_count++] = *value;
    return 1;
}

static int pop_values(PsExecution *state, uint32_t count, PsValue *values)
{
    uint32_t index;
    if (state->stack_count < count)
        return 0;
    for (index = 0u; index < count; ++index)
        values[index] = state->stack[state->stack_count - count + index];
    state->stack_count -= count;
    return 1;
}

int fe_type3_append_paint(PsExecution *state, const FontEngineVectorCommand *command)
{
    return append_command(&state->glyph->commands, &state->glyph->command_count,
                          &state->glyph->command_capacity, command);
}

int fe_type3_append_mapped(PsExecution *state, FontEngineVectorCommand command)
{
    if (!fe_type3_transform_point(&state->state, &command.x1, &command.y1) ||
        (command.opcode == FONT_ENGINE_VECTOR_CUBIC &&
         (!fe_type3_transform_point(&state->state, &command.x2, &command.y2) ||
          !fe_type3_transform_point(&state->state, &command.x3, &command.y3))))
        return 0;
    return append_command(&state->current_path, &state->current_path_count, &state->current_path_capacity,
                          &command);
}

int fe_type3_flush_path(PsExecution *state, uint32_t opcode)
{
    uint32_t index;
    FontEngineVectorCommand marker;
    const PsClip *clips[64], *clip = state->state.clip;
    uint32_t clip_count = 0u;
    if (state->color_transform_active)
        return 0;
    if (state->current_path_count == 0u)
        return 1;
    if (state->state.no_paint) {
        state->current_path_count = 0u;
        return 1;
    }
    if (opcode == FONT_ENGINE_VECTOR_STROKE && state->state.dash_count != 0u &&
        !fe_type3_dash_path(state))
        return 0;
    while (clip != 0) {
        if (clip_count >= 64u)
            return 0;
        clips[clip_count++] = clip;
        clip = clip->previous;
    }
    while (clip_count != 0u) {
        clip = clips[--clip_count];
        for (index = 0u; index < clip->count; ++index)
            if (!append_command(&state->glyph->commands, &state->glyph->command_count,
                                &state->glyph->command_capacity, &clip->commands[index]))
                return 0;
        memset(&marker, 0, sizeof(marker));
        marker.opcode = (FontEngineVectorCommandOpcode)clip->opcode;
        if (!append_command(&state->glyph->commands, &state->glyph->command_count,
                            &state->glyph->command_capacity, &marker))
            return 0;
    }
    if (state->glyph->has_color) {
        memset(&marker, 0, sizeof(marker));
        marker.opcode = FONT_ENGINE_VECTOR_COLOR;
        marker.x1 = state->state.explicit_color ? state->state.color[0] : -1.0;
        marker.y1 = state->state.color[1];
        marker.x2 = state->state.color[2];
        if (!append_command(&state->glyph->commands, &state->glyph->command_count,
                            &state->glyph->command_capacity, &marker))
            return 0;
    }
    if (opcode == FONT_ENGINE_VECTOR_STROKE && state->font_view != 0 && state->state.line_width != 0.0) {
        const PsGraphicsState *g = &state->state;
        double ctm[6];
        int has_segment = 0;
        ctm[0] = g->scale_x;
        ctm[1] = g->skew_y;
        ctm[2] = g->skew_x;
        ctm[3] = g->scale_y;
        ctm[4] = g->offset_x;
        ctm[5] = g->offset_y;
        for (index = 0u; index < state->current_path_count; ++index)
            if (state->current_path[index].opcode != FONT_ENGINE_VECTOR_MOVE)
                has_segment = 1;
        if (has_segment && (!fe_type3_similarity(ctm) || !fe_type3_similarity(state->font_view->matrix))) {
            FontEngineVectorCommand *expanded = 0;
            uint32_t count = 0u;
            const double *f = state->font_view->matrix;
            double magnitude = state->font_view->units_per_em *
                               (fabs(f[0] * ctm[0] + f[2] * ctm[1]) + fabs(f[1] * ctm[0] + f[3] * ctm[1]) +
                                fabs(f[0] * ctm[2] + f[2] * ctm[3]) + fabs(f[1] * ctm[2] + f[3] * ctm[3]));
            int ok = fe_type3_affine_stroke(state->current_path, state->current_path_count, g->line_width,
                                             g->line_cap, g->line_join, g->miter_limit, ctm, magnitude,
                                             &expanded, &count);
            if (!ok)
                return 0;
            for (index = 0u; index < count; ++index)
                if (!fe_type3_append_paint(state, &expanded[index])) {
                    free(expanded);
                    return 0;
                }
            free(expanded);
            state->current_path_count = 0u;
            return 1;
        }
    }
    for (index = 0u; index < state->current_path_count; ++index)
        if (!append_command(&state->glyph->commands, &state->glyph->command_count,
                            &state->glyph->command_capacity, &state->current_path[index]))
            return 0;
    memset(&marker, 0, sizeof(marker));
    marker.opcode = (FontEngineVectorCommandOpcode)opcode;
    if (opcode == FONT_ENGINE_VECTOR_STROKE) {
        marker.stroke_width =
            state->state.line_width * sqrt(fabs(state->state.scale_x * state->state.scale_y -
                                                state->state.skew_x * state->state.skew_y));
        marker.line_cap = state->state.line_cap;
        marker.x2 = (double)state->state.line_join;
        marker.y2 = state->state.miter_limit;
    }
    state->current_path_count = 0u;
    return append_command(&state->glyph->commands, &state->glyph->command_count,
                          &state->glyph->command_capacity, &marker);
}

static int execute_procedure(const unsigned char *bytes, uint32_t length, PsExecution *state,
                             uint32_t depth);
int fe_type3_invoke_operator(const unsigned char *op, uint32_t op_length, PsExecution *state,
                              uint32_t depth)
{
    PsValue values[4];
    double number[6];
    int arithmetic_result = fe_type3_arithmetic(op, op_length, state);
    if (same(op, op_length, "null")) {
        PsValue value;
        memset(&value, 0, sizeof(value));
        value.kind = FE_PS_NULL;
        return push_value(state, &value);
    }
    if (arithmetic_result >= 0)
        return arithmetic_result;
    {
        int attribute_result = fe_type3_attribute_operator(op, op_length, state);
        if (attribute_result >= 0)
            return attribute_result;
    }
    {
        int execution_result = fe_type3_execute_operator(op, op_length, state, depth);
        if (execution_result >= 0)
            return execution_result;
    }
    {
        int compare_result = fe_type3_compare(op, op_length, state);
        if (compare_result >= 0)
            return compare_result;
    }
    arithmetic_result = fe_type3_string_operator(op, op_length, state);
    if (arithmetic_result >= 0)
        return arithmetic_result;
    {
        int array_result = fe_type3_array_operator(op, op_length, state);
        if (array_result >= 0)
            return array_result;
    }
    {
        int stack_result = fe_type3_stack_operator(op, op_length, state);
        if (stack_result >= 0)
            return stack_result;
    }
    {
        int dictionary_result = fe_type3_dictionary_operator(op, op_length, state);
        if (dictionary_result >= 0)
            return dictionary_result;
    }
    {
        int composite_result = fe_type3_composite(op, op_length, state);
        if (composite_result >= 0)
            return composite_result;
    }
    if (same(op, op_length, "if") || same(op, op_length, "ifelse")) {
        uint32_t count = same(op, op_length, "if") ? 2u : 3u;
        if (!pop_values(state, count, values) || values[0].kind != FE_PS_BOOLEAN ||
            !fe_type3_is_procedure(&values[1]) || values[1].access >= 3u ||
            (count == 3u && (!fe_type3_is_procedure(&values[2]) || values[2].access >= 3u))) {
            return 0;
        }
        if (values[0].number != 0.0)
            return fe_type3_run_value(state, &values[1], depth + 1u);
        if (count == 3u)
            return fe_type3_run_value(state, &values[2], depth + 1u);
        return 1;
    }
    if (same(op, op_length, "exch")) {
        if (!pop_values(state, 2u, values))
            return 0;
        return push_value(state, &values[1]) && push_value(state, &values[0]);
    }
    if (same(op, op_length, "dup"))
        return state->stack_count != 0u && push_value(state, &state->stack[state->stack_count - 1u]);
    if (same(op, op_length, "pop"))
        return state->stack_count != 0u && (--state->stack_count, 1);
    if (same(op, op_length, "definefont"))
        return 1;
    if (same(op, op_length, "gsave"))
        return fe_type3_graphics_save(state);
    if (same(op, op_length, "grestore"))
        return fe_type3_vm_grestore(state);
    if (same(op, op_length, "save"))
        return fe_type3_vm_save(state);
    if (same(op, op_length, "restore"))
        return fe_type3_vm_restore(state);
    {
        int matrix_result = fe_type3_matrix_operator(op, op_length, state);
        if (matrix_result >= 0)
            return matrix_result;
    }
    {
        int transform_result = fe_type3_transform(op, op_length, state);
        if (transform_result >= 0)
            return transform_result;
    }
    if (same(op, op_length, "currentpoint")) {
        PsValue point;
        double x, y;
        if (!fe_type3_current_point(state, &x, &y))
            return 0;
        memset(&point, 0, sizeof(point));
        point.kind = FE_PS_NUMBER;
        point.number = x;
        if (!push_value(state, &point))
            return 0;
        point.number = y;
        return push_value(state, &point);
    }
    {
        int path_result = fe_type3_path_query(op, op_length, state, depth);
        if (path_result >= 0)
            return path_result;
    }
    if (same(op, op_length, "rmoveto") || same(op, op_length, "rlineto") || same(op, op_length, "rcurveto")) {
        FontEngineVectorCommand command;
        double x, y;
        int curve = same(op, op_length, "rcurveto");
        if (!fe_type3_current_point(state, &x, &y) || !fe_type3_pop_numbers(state, curve ? 6u : 2u, number))
            return 0;
        memset(&command, 0, sizeof(command));
        command.opcode = curve                            ? FONT_ENGINE_VECTOR_CUBIC
                         : same(op, op_length, "rmoveto") ? FONT_ENGINE_VECTOR_MOVE
                                                          : FONT_ENGINE_VECTOR_LINE;
        command.x1 = x + number[0];
        command.y1 = y + number[1];
        if (curve) {
            command.x2 = command.x1 + number[2];
            command.y2 = command.y1 + number[3];
            command.x3 = command.x2 + number[4];
            command.y3 = command.y2 + number[5];
        }
        return fe_type3_append_mapped(state, command);
    }
    if (same(op, op_length, "moveto") || same(op, op_length, "lineto") || same(op, op_length, "mt")) {
        FontEngineVectorCommand command;
        if (!fe_type3_pop_numbers(state, 2u, number))
            return 0;
        memset(&command, 0, sizeof(command));
        command.opcode = (same(op, op_length, "moveto") || same(op, op_length, "mt"))
                             ? FONT_ENGINE_VECTOR_MOVE
                             : FONT_ENGINE_VECTOR_LINE;
        command.x1 = number[0];
        command.y1 = number[1];
        state->current_x = number[0];
        state->current_y = number[1];
        return fe_type3_append_mapped(state, command);
    }
    if (same(op, op_length, "curveto")) {
        FontEngineVectorCommand command;
        if (!fe_type3_pop_numbers(state, 6u, number))
            return 0;
        memset(&command, 0, sizeof(command));
        command.opcode = FONT_ENGINE_VECTOR_CUBIC;
        command.x1 = number[0];
        command.y1 = number[1];
        command.x2 = number[2];
        command.y2 = number[3];
        command.x3 = number[4];
        command.y3 = number[5];
        state->current_x = command.x3;
        state->current_y = command.y3;
        return fe_type3_append_mapped(state, command);
    }
    if (same(op, op_length, "closepath") || same(op, op_length, "cp")) {
        FontEngineVectorCommand command;
        if (state->current_path_count == 0u ||
            state->current_path[state->current_path_count - 1u].opcode == FONT_ENGINE_VECTOR_CLOSE)
            return 1;
        memset(&command, 0, sizeof(command));
        command.opcode = FONT_ENGINE_VECTOR_CLOSE;
        return append_command(&state->current_path, &state->current_path_count, &state->current_path_capacity,
                              &command);
    }
    if (same(op, op_length, "newpath")) {
        state->current_path_count = 0u;
        return 1;
    }
    if (same(op, op_length, "clip") || same(op, op_length, "eoclip"))
        return fe_type3_clip_path(state, same(op, op_length, "clip") ? FONT_ENGINE_VECTOR_CLIP
                                                                      : FONT_ENGINE_VECTOR_EOCLIP);
    if (same(op, op_length, "initclip")) {
        state->state.clip = 0;
        return 1;
    }
    {
        int result = fe_type3_tangent_arc(op, op_length, state);
        if (result >= 0)
            return result;
    }
    {
        int arc_result = fe_type3_arc(op, op_length, state);
        if (arc_result >= 0)
            return arc_result;
    }
    {
        int rect_result = fe_type3_rect_paint(op, op_length, state);
        if (rect_result >= 0)
            return rect_result;
    }
    {
        int r = fe_type3_image_mask(op, op_length, state, depth);
        if (r >= 0)
            return r;
    }
    {
        int r = fe_type3_image(op, op_length, state, depth);
        if (r >= 0)
            return r;
    }
    if (same(op, op_length, "shfill"))
        return fe_type3_shading(op, op_length, state);
    if (same(op, op_length, "fill"))
        return fe_type3_flush_path(state, FONT_ENGINE_VECTOR_FILL);
    if (same(op, op_length, "eofill"))
        return fe_type3_flush_path(state, FONT_ENGINE_VECTOR_EOFILL);
    if (same(op, op_length, "stroke"))
        return fe_type3_flush_path(state, FONT_ENGINE_VECTOR_STROKE);
    {
        int stroke_result = fe_type3_stroke_state(op, op_length, state);
        if (stroke_result >= 0)
            return stroke_result;
    }
    {
        int color_result = fe_type3_color_operator(op, op_length, state);
        if (color_result >= 0)
            return color_result;
    }
    if (same(op, op_length, "setcachedevice"))
        return fe_type3_set_width(state, 6u);
    if (same(op, op_length, "setcachedevice2"))
        return fe_type3_set_width(state, 10u);
    if (same(op, op_length, "d1"))
        return fe_type3_set_width(state, 6u);
    if (same(op, op_length, "setcharwidth") || same(op, op_length, "d0"))
        return fe_type3_set_width(state, 2u);
    {
        int text_result = fe_type3_text_operator(op, op_length, state);
        if (text_result >= 0)
            return text_result;
    }
    return fe_type3_control_operator(op, op_length, state, depth) == 1;
}

int fe_type3_resolve(PsExecution *state, const PsValue *value, uint32_t depth)
{
    PsValue result;
    if (depth > TYPE3_MAX_DEPTH || ++state->operations > TYPE3_MAX_OPERATIONS)
        return 0;
    if (value->kind != FE_PS_NAME || !value->executable)
        return push_value(state, value);
    if (fe_type3_dictionary_local(state, value, &result) || fe_type3_global(state, value, &result))
        return fe_type3_run_value(state, &result, depth + 1u);
    return fe_type3_invoke_operator(value->bytes, value->length, state, depth);
}

static int execute_procedure(const unsigned char *bytes, uint32_t length, PsExecution *state,
                             uint32_t depth)
{
    uint32_t position = 0u;
    if (depth > TYPE3_MAX_DEPTH)
        return 0;
    while (position < length) {
        PsValue value;
        fe_type3_skip_space(bytes, length, &position);
        if (position >= length)
            break;
        if (!fe_type3_read_execution_value(bytes, length, &position, state, &value))
            return 0;
        if (value.kind == FE_PS_PROCEDURE) {
            value.string_ref = state->source_string_ref;
            value.vm_generation =
                state->source_is_procedure ? state->source_generation : fe_type3_vm_generation(state);
        }
        if (++state->operations > TYPE3_MAX_OPERATIONS)
            return 0;
        if (value.kind == FE_PS_NAME && value.executable) {
            if (!fe_type3_resolve(state, &value, depth))
                return 0;
        } else if (!fe_type3_string_materialize(state, &value) || !push_value(state, &value)) {
            return 0;
        }
        if (state->control)
            break;
        if (fabs(state->state.scale_x) > TYPE3_COORD_LIMIT ||
            fabs(state->state.scale_y) > TYPE3_COORD_LIMIT ||
            fabs(state->state.offset_x) > TYPE3_COORD_LIMIT ||
            fabs(state->state.offset_y) > TYPE3_COORD_LIMIT)
            return 0;
    }
    return 1;
}

int fe_type3_execute_source(const unsigned char *bytes, uint32_t length, PsExecution *state,
                             uint32_t depth)
{
    if (state != 0 && state->dictionary_depth == 0u) {
        PsValue base;
        if (!fe_type3_dictionary_create(state, &base))
            return 0;
        state->dictionary_stack[state->dictionary_depth++] = (uint32_t)base.number;
    }
    return bytes != 0 && state != 0 && execute_procedure(bytes, length, state, depth);
}
