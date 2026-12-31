#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

int fe_type3_pop_numbers(PsExecution *state, uint32_t count, double *numbers)
{
    uint32_t index, start;
    if (count > 10u || state->stack_count < count)
        return 0;
    start = state->stack_count - count;
    for (index = 0u; index < count; ++index) {
        if (state->stack[start + index].kind != FE_PS_NUMBER)
            return 0;
        numbers[index] = state->stack[start + index].number;
    }
    state->stack_count = start;
    return 1;
}

static int same(const unsigned char *bytes, uint32_t length, const char *text)
{
    return length == strlen(text) && memcmp(bytes, text, length) == 0;
}

int fe_type3_graphics_save(PsExecution *state)
{
    PsSavedPath *path;
    if (state->graphics_count >= 32u)
        return 0;
    path = &state->saved_paths[state->graphics_count];
    if (state->current_path_count != 0u) {
        path->commands =
            (FontEngineVectorCommand *)malloc((size_t)state->current_path_count * sizeof(*path->commands));
        if (path->commands == 0)
            return 0;
        memcpy(path->commands, state->current_path,
               (size_t)state->current_path_count * sizeof(*path->commands));
    }
    path->count = state->current_path_count;
    state->graphics[state->graphics_count++] = state->state;
    return 1;
}

int fe_type3_compare(const unsigned char *op, uint32_t length, PsExecution *state)
{
    PsValue result, a, b;
    int value;
    if (same(op, length, "true") || same(op, length, "false")) {
        value = same(op, length, "true");
    } else {
        if (!same(op, length, "eq") && !same(op, length, "ne") && !same(op, length, "lt") &&
            !same(op, length, "le") && !same(op, length, "gt") && !same(op, length, "ge"))
            return -1;
        if (state->stack_count < 2u)
            return 0;
        b = state->stack[--state->stack_count];
        a = state->stack[--state->stack_count];
        if ((a.kind == FE_PS_STRING && !fe_type3_readable(state, &a)) ||
            (b.kind == FE_PS_STRING && !fe_type3_readable(state, &b)))
            return 0;
        if (same(op, length, "eq") || same(op, length, "ne")) {
            int equal = a.kind == b.kind;
            if ((a.kind == FE_PS_NAME || a.kind == FE_PS_STRING) &&
                (b.kind == FE_PS_NAME || b.kind == FE_PS_STRING)) {
                const unsigned char *left =
                    a.kind == FE_PS_STRING ? fe_type3_string_data(state, &a) : a.bytes;
                const unsigned char *right =
                    b.kind == FE_PS_STRING ? fe_type3_string_data(state, &b) : b.bytes;
                equal = left != 0 && right != 0 && a.length == b.length && memcmp(left, right, a.length) == 0;
            } else if (equal && a.kind == FE_PS_ARRAY)
                equal = a.array_ref == b.array_ref && a.array_offset == b.array_offset &&
                        a.number_count == b.number_count;
            else if (equal && a.kind == FE_PS_PROCEDURE)
                equal = a.procedure == b.procedure;
            else if (equal && a.kind == FE_PS_OPERATOR)
                equal = a.length == b.length && memcmp(a.bytes, b.bytes, a.length) == 0;
            else if (equal)
                equal = a.number == b.number;
            value = same(op, length, "eq") ? equal : !equal;
        } else {
            if (a.kind == FE_PS_STRING && b.kind == FE_PS_STRING) {
                const unsigned char *left = fe_type3_string_data(state, &a);
                const unsigned char *right = fe_type3_string_data(state, &b);
                uint32_t count = a.length < b.length ? a.length : b.length;
                int order;
                if (left == 0 || right == 0)
                    return 0;
                order = memcmp(left, right, count);
                if (order == 0)
                    order = a.length < b.length ? -1 : a.length > b.length;
                a.number = order;
                b.number = 0.0;
            } else if (a.kind != FE_PS_NUMBER || b.kind != FE_PS_NUMBER)
                return 0;
            if (same(op, length, "lt"))
                value = a.number < b.number;
            else if (same(op, length, "le"))
                value = a.number <= b.number;
            else if (same(op, length, "gt"))
                value = a.number > b.number;
            else
                value = a.number >= b.number;
        }
    }
    if (state->stack_count >= 256u)
        return 0;
    memset(&result, 0, sizeof(result));
    result.kind = FE_PS_BOOLEAN;
    result.number = value;
    state->stack[state->stack_count++] = result;
    return 1;
}

int fe_type3_graphics_restore(PsExecution *state)
{
    PsSavedPath *path;
    if (state->graphics_count == 0u)
        return 0;
    path = &state->saved_paths[--state->graphics_count];
    free(state->current_path);
    state->current_path = path->commands;
    state->current_path_count = path->count;
    state->current_path_capacity = path->count;
    state->state = state->graphics[state->graphics_count];
    path->commands = 0;
    path->count = 0u;
    return 1;
}

void fe_type3_execution_clear(PsExecution *state)
{
    uint32_t index;
    PsClip *clip = state->allocated_clips;
    fe_type3_vm_clear(state);
    while (clip != 0) {
        PsClip *next = clip->allocated_next;
        free(clip->commands);
        free(clip);
        clip = next;
    }
    free(state->current_path);
    for (index = 0u; index < state->array_count; ++index) {
        free(state->arrays[index].numbers);
        free(state->arrays[index].objects);
    }
    free(state->arrays);
    free(state->bound_procedures);
    for (index = 0u; index < state->string_count; ++index)
        free(state->strings[index].bytes);
    free(state->strings);
    for (index = 0u; index < state->dictionary_count; ++index)
        free(state->dictionaries[index].entries);
    free(state->dictionaries);
    for (index = 0u; index < state->graphics_count; ++index)
        free(state->saved_paths[index].commands);
}

int fe_type3_transform_point(const PsGraphicsState *state, double *x, double *y)
{
    double old_x = *x, old_y = *y;
    *x = old_x * state->scale_x + old_y * state->skew_x + state->offset_x;
    *y = old_x * state->skew_y + old_y * state->scale_y + state->offset_y;
    return *x == *x && *y == *y && fabs(*x) <= 10000000.0 && fabs(*y) <= 10000000.0;
}

int fe_type3_transform(const unsigned char *op, uint32_t length, PsExecution *state)
{
    double numbers[2], a, b, c, d;
    PsGraphicsState *s = &state->state;
    if (same(op, length, "scale") || same(op, length, "translate")) {
        if (!fe_type3_pop_numbers(state, 2u, numbers))
            return 0;
        if (same(op, length, "scale")) {
            s->scale_x *= numbers[0];
            s->skew_y *= numbers[0];
            s->skew_x *= numbers[1];
            s->scale_y *= numbers[1];
        } else {
            s->offset_x += s->scale_x * numbers[0] + s->skew_x * numbers[1];
            s->offset_y += s->skew_y * numbers[0] + s->scale_y * numbers[1];
        }
    } else if (same(op, length, "rotate")) {
        double angle, cosine, sine;
        if (!fe_type3_pop_numbers(state, 1u, numbers))
            return 0;
        angle = numbers[0] * 3.14159265358979323846 / 180.0;
        cosine = cos(angle);
        sine = sin(angle);
        a = s->scale_x * cosine + s->skew_x * sine;
        b = s->skew_y * cosine + s->scale_y * sine;
        c = -s->scale_x * sine + s->skew_x * cosine;
        d = -s->skew_y * sine + s->scale_y * cosine;
        s->scale_x = a;
        s->skew_y = b;
        s->skew_x = c;
        s->scale_y = d;
    } else
        return -1;
    return s->scale_x == s->scale_x && s->scale_y == s->scale_y && s->skew_x == s->skew_x &&
           s->skew_y == s->skew_y;
}

int fe_type3_arithmetic(const unsigned char *op, uint32_t length, PsExecution *state)
{
    PsValue result;
    double values[2], number;
    int real = 0;
    int binary = same(op, length, "add") || same(op, length, "sub") || same(op, length, "mul") ||
                 same(op, length, "div") || same(op, length, "idiv") || same(op, length, "mod") ||
                 same(op, length, "exp") || same(op, length, "atan") || same(op, length, "bitshift");
    if (!binary && !same(op, length, "abs") && !same(op, length, "neg") && !same(op, length, "floor") &&
        !same(op, length, "ceiling") && !same(op, length, "truncate") && !same(op, length, "round") &&
        !same(op, length, "sqrt") && !same(op, length, "sin") && !same(op, length, "cos") &&
        !same(op, length, "ln") && !same(op, length, "log") && !same(op, length, "cvi") &&
        !same(op, length, "cvr"))
        return -1;
    {
        uint32_t count = binary ? 2u : 1u;
        uint32_t index;
        if (state->stack_count < count)
            return 0;
        if ((same(op, length, "cvi") || same(op, length, "cvr")) &&
            state->stack[state->stack_count - 1u].kind == FE_PS_STRING) {
            PsValue *source = &state->stack[state->stack_count - 1u], parsed;
            const unsigned char *bytes = fe_type3_string_data(state, source);
            uint32_t position = 0u;
            if (!fe_type3_readable(state, source) || bytes == 0 ||
                !fe_type3_read_value(bytes, source->length, &position, &parsed) ||
                parsed.kind != FE_PS_NUMBER)
                return 0;
            *source = parsed;
        }
        for (index = 0u; index < count; ++index) {
            PsValue *value = &state->stack[state->stack_count - count + index];
            if (value->kind != FE_PS_NUMBER)
                return 0;
            values[index] = value->number;
            real |= value->real;
        }
        state->stack_count -= count;
    }
    number = values[0];
    if (same(op, length, "add"))
        number += values[1];
    else if (same(op, length, "sub"))
        number -= values[1];
    else if (same(op, length, "mul"))
        number *= values[1];
    else if (same(op, length, "div")) {
        if (values[1] == 0.0)
            return 0;
        number /= values[1];
    } else if (same(op, length, "idiv") || same(op, length, "mod")) {
        if (number != floor(number) || values[1] != floor(values[1]) || values[1] == 0.0 ||
            number < INT_MIN || number > INT_MAX || values[1] < INT_MIN || values[1] > INT_MAX)
            return 0;
        /* Divide as doubles so INT_MIN / -1 cannot overflow a signed C integer. */
        number = same(op, length, "idiv")
                     ? (number / values[1] < 0.0 ? ceil(number / values[1]) : floor(number / values[1]))
                     : fmod(number, values[1]);
        if (number < INT_MIN || number > INT_MAX)
            return 0;
    } else if (same(op, length, "bitshift")) {
        unsigned long bits;
        int shift;
        if (number != floor(number) || values[1] != floor(values[1]) || number < INT_MIN ||
            number > INT_MAX || values[1] < INT_MIN || values[1] > INT_MAX)
            return 0;
        bits = (unsigned long)(unsigned int)(int)number;
        shift = (int)values[1];
        if (shift <= -32 || shift >= 32)
            bits = 0ul;
        else if (shift < 0)
            bits >>= -shift;
        else
            bits = (bits << shift) & 0xfffffffful;
        number = bits > 0x7ffffffful ? (double)bits - 4294967296.0 : (double)bits;
    } else if (same(op, length, "atan")) {
        if (number == 0.0 && values[1] == 0.0)
            return 0;
        number = atan2(number, values[1]) * (180.0 / 3.14159265358979323846);
        if (number < 0.0)
            number += 360.0;
    } else if (same(op, length, "exp")) {
        if (number < 0.0 && values[1] != floor(values[1]))
            return 0;
        if (number == 0.0 && values[1] <= 0.0)
            return 0;
        number = pow(number, values[1]);
    } else if (same(op, length, "abs"))
        number = fabs(number);
    else if (same(op, length, "neg"))
        number = -number;
    else if (same(op, length, "floor"))
        number = floor(number);
    else if (same(op, length, "ceiling"))
        number = ceil(number);
    else if (same(op, length, "round"))
        number = floor(number + 0.5);
    else if (same(op, length, "sqrt")) {
        if (number < 0.0)
            return 0;
        number = sqrt(number);
    } else if (same(op, length, "sin") || same(op, length, "cos")) {
        double radians = fmod(number, 360.0) * (3.14159265358979323846 / 180.0);
        number = same(op, length, "sin") ? sin(radians) : cos(radians);
    } else if (same(op, length, "ln") || same(op, length, "log")) {
        if (number <= 0.0)
            return 0;
        number = same(op, length, "ln") ? log(number) : log10(number);
    } else if (same(op, length, "cvi")) {
        number = number < 0.0 ? ceil(number) : floor(number);
        if (number < INT_MIN || number > INT_MAX)
            return 0;
    } else if (same(op, length, "cvr")) {
        /* Numbers are stored as doubles. */
    } else
        number = number < 0.0 ? ceil(number) : floor(number);
    if (number != number || fabs(number) > 1e100)
        return 0;
    memset(&result, 0, sizeof(result));
    result.kind = FE_PS_NUMBER;
    result.number = number;
    result.real = real;
    if (same(op, length, "cvi") || same(op, length, "idiv") || same(op, length, "mod") ||
        same(op, length, "bitshift"))
        result.real = 0;
    if (same(op, length, "cvr") || same(op, length, "div") || same(op, length, "sqrt") ||
        same(op, length, "sin") || same(op, length, "cos") || same(op, length, "ln") ||
        same(op, length, "log") || same(op, length, "atan") || same(op, length, "exp") || number < INT_MIN ||
        number > INT_MAX)
        result.real = 1;
    if (state->stack_count >= 256u)
        return 0;
    state->stack[state->stack_count++] = result;
    return 1;
}

int fe_type3_current_point(const PsExecution *state, double *x, double *y)
{
    uint32_t index = state->current_path_count;
    const FontEngineVectorCommand *command;
    double determinant, dx, dy;
    if (index == 0u)
        return 0;
    command = &state->current_path[index - 1u];
    if (command->opcode == FONT_ENGINE_VECTOR_CLOSE) {
        while (index != 0u && state->current_path[index - 1u].opcode != FONT_ENGINE_VECTOR_MOVE)
            --index;
        if (index == 0u)
            return 0;
        command = &state->current_path[index - 1u];
    }
    if (command->opcode == FONT_ENGINE_VECTOR_CUBIC) {
        *x = command->x3;
        *y = command->y3;
    } else {
        *x = command->x1;
        *y = command->y1;
    }
    determinant = state->state.scale_x * state->state.scale_y - state->state.skew_x * state->state.skew_y;
    if (determinant == 0.0)
        return 0;
    dx = *x - state->state.offset_x;
    dy = *y - state->state.offset_y;
    *x = (state->state.scale_y * dx - state->state.skew_x * dy) / determinant;
    *y = (state->state.scale_x * dy - state->state.skew_y * dx) / determinant;
    return 1;
}

int fe_type3_arc(const unsigned char *op, uint32_t op_length, PsExecution *state)
{
    double number[6];
    uint32_t index;
    if (same(op, op_length, "arc") || same(op, op_length, "arcn") || same(op, op_length, "a") ||
        same(op, op_length, "an")) {
        double finish;
        double start;
        double cx, cy, radius, sweep;
        uint32_t segments;
        int clockwise = same(op, op_length, "arcn") || same(op, op_length, "an");
        if (!fe_type3_pop_numbers(state, 5u, number))
            return 0;
        cx = number[0];
        cy = number[1];
        radius = number[2];
        start = number[3];
        finish = number[4];
        if (clockwise && finish > start)
            finish -= 360.0 * ceil((finish - start) / 360.0);
        if (!clockwise && finish < start)
            finish += 360.0 * ceil((start - finish) / 360.0);
        sweep = finish - start;
        if (fabs(sweep) > 32400.0)
            return 0;
        segments = (uint32_t)ceil(fabs(sweep) / 90.0);
        if (segments < 1u)
            segments = 1u;
        {
            double angle = start * 3.14159265358979323846 / 180.0;
            double step = sweep * 3.14159265358979323846 / (180.0 * (double)segments);
            FontEngineVectorCommand command;
            memset(&command, 0, sizeof(command));
            command.opcode =
                state->current_path_count == 0u ? FONT_ENGINE_VECTOR_MOVE : FONT_ENGINE_VECTOR_LINE;
            command.x1 = cx + radius * cos(angle);
            command.y1 = cy + radius * sin(angle);
            state->current_x = command.x1;
            state->current_y = command.y1;
            if (!fe_type3_append_mapped(state, command))
                return 0;
            for (index = 0u; index < segments && sweep != 0.0; ++index) {
                double next = angle + step;
                double k = (4.0 / 3.0) * tan(step / 4.0);
                double x0 = cx + radius * cos(angle), y0 = cy + radius * sin(angle);
                double x3 = cx + radius * cos(next), y3 = cy + radius * sin(next);
                memset(&command, 0, sizeof(command));
                command.opcode = FONT_ENGINE_VECTOR_CUBIC;
                command.x1 = x0 - k * radius * sin(angle);
                command.y1 = y0 + k * radius * cos(angle);
                command.x2 = x3 + k * radius * sin(next);
                command.y2 = y3 - k * radius * cos(next);
                command.x3 = x3;
                command.y3 = y3;
                state->current_x = x3;
                state->current_y = y3;
                if (!fe_type3_append_mapped(state, command))
                    return 0;
                angle = next;
            }
        }
        return 1;
    }
    return -1;
}

int fe_type3_set_width(PsExecution *state, uint32_t count)
{
    double values[10];
    if (state->width_set || !fe_type3_pop_numbers(state, count, values))
        return 0;
    state->advance = values[0];
    state->advance_y = values[1];
    state->secondary_advance_x = count == 10u ? values[6] : values[0];
    state->secondary_advance_y = count == 10u ? values[7] : values[1];
    state->secondary_origin_x = count == 10u ? values[8] : 0.0;
    state->secondary_origin_y = count == 10u ? values[9] : 0.0;
    state->width_set = 1;
    return 1;
}
