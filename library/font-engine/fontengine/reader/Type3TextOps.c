#include "fontengine/reader/Type3FontInternal.h"

#include <stdlib.h>
#include <string.h>

static int push_value(PsExecution *state, const PsValue *value)
{
    if (state->stack_count >= 256u)
        return 0;
    state->stack[state->stack_count++] = *value;
    return 1;
}

static int same(const unsigned char *bytes, uint32_t length, const char *text)
{
    size_t text_length = strlen(text);
    return length == text_length && memcmp(bytes, text, text_length) == 0;
}

static int add_text_run(PsExecution *state, const PsValue *text)
{
    Type3TextRun *replacement;
    Type3TextRun *run;
    uint32_t capacity;
    double size = state->state.font_matrix[0];
    double x, y;
    if (state->state.font_matrix[1] != 0.0 || state->state.font_matrix[2] != 0.0 ||
        state->state.font_matrix[3] != size || size == 0.0)
        return 0;
    x = y = 0.0;
    if (text->kind != FE_PS_STRING || state->glyph->text_run_count >= 65536u || state->state.skew_x != 0.0 ||
        state->state.skew_y != 0.0 ||
        (state->current_path_count != 0u && !fe_type3_current_point(state, &x, &y)) ||
        !fe_type3_transform_point(&state->state, &x, &y))
        return 0;
    if (state->glyph->text_run_count == state->glyph->text_run_capacity) {
        capacity = state->glyph->text_run_capacity == 0u ? 4u : state->glyph->text_run_capacity * 2u;
        replacement =
            (Type3TextRun *)realloc(state->glyph->text_runs, (size_t)capacity * sizeof(*replacement));
        if (replacement == 0)
            return 0;
        state->glyph->text_runs = replacement;
        state->glyph->text_run_capacity = capacity;
    }
    run = &state->glyph->text_runs[state->glyph->text_run_count];
    memset(run, 0, sizeof(*run));
    if (state->state.font_name_length != 0u) {
        run->family = (unsigned char *)malloc(state->state.font_name_length);
        if (run->family == 0)
            return 0;
        memcpy(run->family, state->state.font_name, state->state.font_name_length);
    }
    if (text->length != 0u) {
        run->text = (unsigned char *)malloc(text->length);
        if (run->text == 0) {
            free(run->family);
            run->family = 0;
            return 0;
        }
        {
            const unsigned char *bytes = fe_type3_string_data(state, text);
            if (bytes == 0) {
                free(run->text);
                free(run->family);
                return 0;
            }
            memcpy(run->text, bytes, text->length);
        }
    }
    run->family_length = state->state.font_name_length;
    run->text_length = text->length;
    run->font_size = size;
    run->scale_x = state->state.scale_x;
    run->scale_y = state->state.scale_y;
    run->offset_x = x;
    run->offset_y = y;
    ++state->glyph->text_run_count;
    return 1;
}

int fe_type3_text_operator(const unsigned char *op, uint32_t op_length, PsExecution *state)
{
    PsValue values[1];
    double number[1];
    if (same(op, op_length, "findfont")) {
        PsValue value;
        if (state->stack_count == 0u || state->stack[state->stack_count - 1u].kind != FE_PS_NAME ||
            state->stack[state->stack_count - 1u].length > sizeof(state->state.font_name))
            return 0;
        value = state->stack[--state->stack_count];
        value.kind = FE_PS_FONT;
        value.number = 1.0;
        memset(value.numbers, 0, 6u * sizeof(double));
        value.numbers[0] = value.numbers[3] = 1.0;
        return push_value(state, &value);
    }
    if (same(op, op_length, "scalefont")) {
        PsValue value;
        if (!fe_type3_pop_numbers(state, 1u, number) || state->stack_count == 0u ||
            state->stack[state->stack_count - 1u].kind != FE_PS_FONT)
            return 0;
        value = state->stack[--state->stack_count];
        {
            uint32_t i;
            for (i = 0u; i < 6u; ++i)
                value.numbers[i] *= number[0];
        }
        return push_value(state, &value);
    }
    if (same(op, op_length, "makefont") || same(op, op_length, "selectfont")) {
        PsValue matrix, value;
        double m[6], a[6];
        double *data;
        int select = same(op, op_length, "selectfont");
        uint32_t i;
        if (state->stack_count < 2u)
            return 0;
        matrix = state->stack[--state->stack_count];
        value = state->stack[--state->stack_count];
        if (select) {
            if (value.kind != FE_PS_NAME || value.executable ||
                value.length > sizeof(state->state.font_name))
                return 0;
            value.kind = FE_PS_FONT;
            memset(value.numbers, 0, 6u * sizeof(double));
            value.numbers[0] = value.numbers[3] = 1.0;
        } else if (value.kind != FE_PS_FONT)
            return 0;
        if (matrix.kind == FE_PS_NUMBER && select) {
            memset(m, 0, sizeof(m));
            m[0] = m[3] = matrix.number;
        } else {
            data = fe_type3_array_data(state, &matrix);
            if (data == 0 || matrix.number_count != 6u)
                return 0;
            memcpy(m, data, sizeof(m));
        }
        a[0] = m[0] * value.numbers[0] + m[2] * value.numbers[1];
        a[1] = m[1] * value.numbers[0] + m[3] * value.numbers[1];
        a[2] = m[0] * value.numbers[2] + m[2] * value.numbers[3];
        a[3] = m[1] * value.numbers[2] + m[3] * value.numbers[3];
        a[4] = m[0] * value.numbers[4] + m[2] * value.numbers[5] + m[4];
        a[5] = m[1] * value.numbers[4] + m[3] * value.numbers[5] + m[5];
        for (i = 0u; i < 6u; ++i)
            value.numbers[i] = a[i];
        if (!select)
            return push_value(state, &value);
        memcpy(state->state.font_name, value.bytes, value.length);
        state->state.font_name_length = value.length;
        memcpy(state->state.font_matrix, value.numbers, 6u * sizeof(double));
        state->state.font_size = 1.0;
        return 1;
    }
    if (same(op, op_length, "currentfont")) {
        PsValue value;
        memset(&value, 0, sizeof(value));
        value.kind = FE_PS_FONT;
        value.length = state->state.font_name_length;
        memcpy(value.bytes, state->state.font_name, value.length);
        memcpy(value.numbers, state->state.font_matrix, 6u * sizeof(double));
        return push_value(state, &value);
    }
    if (same(op, op_length, "setfont")) {
        PsValue value;
        if (state->stack_count == 0u || state->stack[state->stack_count - 1u].kind != FE_PS_FONT)
            return 0;
        value = state->stack[--state->stack_count];
        if (value.length > sizeof(state->state.font_name))
            return 0;
        memcpy(state->state.font_name, value.bytes, value.length);
        state->state.font_name_length = value.length;
        state->state.font_size = 1.0;
        memcpy(state->state.font_matrix, value.numbers, 6u * sizeof(double));
        return 1;
    }
    if (same(op, op_length, "stringwidth"))
        return fe_type3_stringwidth(state);
    if (same(op, op_length, "ashow") || same(op, op_length, "widthshow") ||
        same(op, op_length, "awidthshow")) {
        PsValue text, code;
        double args[4], ax = 0.0, ay = 0.0, cx = 0.0, cy = 0.0;
        int character = -1, all = same(op, op_length, "awidthshow");
        int uniform = all || same(op, op_length, "ashow");
        if (state->stack_count == 0u)
            return 0;
        text = state->stack[--state->stack_count];
        if (uniform) {
            if (!fe_type3_pop_numbers(state, 2u, args))
                return 0;
            ax = args[0];
            ay = args[1];
        }
        if (!uniform || all) {
            if (state->stack_count == 0u)
                return 0;
            code = state->stack[--state->stack_count];
            if (code.kind != FE_PS_NUMBER || code.real || code.number < 0.0 || code.number > 255.0 ||
                code.number != (int)code.number)
                return 0;
            character = (int)code.number;
            if (!fe_type3_pop_numbers(state, 2u, args))
                return 0;
            cx = args[0];
            cy = args[1];
        }
        {
            int result = fe_type3_show_spaced(state, &text, ax, ay, character, cx, cy);
            return result < 0 ? add_text_run(state, &text) : result;
        }
    }
    if (same(op, op_length, "xshow") || same(op, op_length, "yshow") || same(op, op_length, "xyshow")) {
        PsValue text, positions;
        double numbers[256];
        const double *data;
        uint32_t count;
        int mode = same(op, op_length, "xshow") ? 0 : same(op, op_length, "yshow") ? 1 : 2;
        if (state->stack_count < 2u || state->current_path_count == 0u)
            return 0;
        positions = state->stack[--state->stack_count];
        text = state->stack[--state->stack_count];
        if (positions.kind == FE_PS_ARRAY) {
            data = fe_type3_array_data(state, &positions);
            count = positions.number_count;
            if (data == 0)
                return 0;
        } else {
            if (!fe_type3_number_string(state, &positions, numbers, &count))
                return 0;
            data = numbers;
        }
        {
            int result = fe_type3_show_positioned(state, &text, data, count, mode);
            return result < 0 ? add_text_run(state, &text) : result;
        }
    }
    if (same(op, op_length, "show")) {
        if (state->stack_count == 0u)
            return 0;
        values[0] = state->stack[--state->stack_count];
        {
            int result = fe_type3_show(state, &values[0]);
            return result < 0 ? add_text_run(state, &values[0]) : result;
        }
    }
    return -1;
}
