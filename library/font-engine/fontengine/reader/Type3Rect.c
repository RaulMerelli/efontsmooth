#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <string.h>

static int named(const unsigned char *op, uint32_t length, const char *name)
{
    return length == strlen(name) && memcmp(op, name, length) == 0;
}

static int append_point(PsExecution *state, uint32_t opcode, double x, double y)
{
    FontEngineVectorCommand command;
    memset(&command, 0, sizeof(command));
    command.opcode = (FontEngineVectorCommandOpcode)opcode;
    command.x1 = x;
    command.y1 = y;
    return fe_type3_append_mapped(state, command);
}

/* PLRM 3.14.5: an encoded number string contains one homogeneous number array. */
int fe_type3_number_string(const PsExecution *state, const PsValue *value, double numbers[256], uint32_t *count)
{
    const unsigned char *bytes = fe_type3_string_data(state, value);
    uint32_t representation, n, size, i, j;
    int little;
    if (bytes == 0 || value->length < 4u || bytes[0] != 149u)
        return 0;
    representation = bytes[1];
    little = representation >= 128u;
    if (little) representation -= 128u;
    if (representation > 49u) return 0;
    size = representation >= 32u && representation <= 47u ? 2u : 4u;
    n = little ? (uint32_t)bytes[2] | ((uint32_t)bytes[3] << 8)
               : ((uint32_t)bytes[2] << 8) | bytes[3];
    if (n > 256u || n > (value->length - 4u) / size || 4u + n * size != value->length)
        return 0;
    for (i = 0u; i < n; ++i) {
        uint32_t bits = 0u;
        double number;
        for (j = 0u; j < size; ++j)
            bits = (bits << 8) | bytes[4u + i * size + (little ? size - 1u - j : j)];
        if (representation >= 48u) {
            float real;
            if (sizeof(real) != sizeof(bits)) return 0;
            memcpy(&real, &bits, sizeof(real));
            number = (double)real;
        } else {
            double signed_value = size == 2u
                ? (bits >= 0x8000u ? (double)bits - 65536.0 : (double)bits)
                : (bits >= 0x80000000u ? (double)bits - 4294967296.0 : (double)bits);
            uint32_t fraction = representation >= 32u ? representation - 32u : representation;
            number = ldexp(signed_value, -(int)fraction);
        }
        if (!isfinite(number) || fabs(number) > 10000000.0) return 0;
        numbers[i] = number;
    }
    *count = n;
    return 1;
}

int fe_type3_rect_paint(const unsigned char *op, uint32_t length, PsExecution *state)
{
    int stroke = named(op, length, "rectstroke");
    int clip = named(op, length, "rectclip");
    double numbers[256];
    uint32_t count, i;
    int ok = 1;
    PsValue matrix;
    int has_matrix = 0;
    if (!stroke && !clip && !named(op, length, "rectfill"))
        return -1;
    if (state->stack_count == 0u)
        return 0;
    if (stroke && state->stack_count >= 2u &&
        state->stack[state->stack_count - 1u].kind == FE_PS_ARRAY &&
        state->stack[state->stack_count - 1u].number_count == 6u) {
        matrix = state->stack[--state->stack_count];
        has_matrix = 1;
    }
    if (state->stack[state->stack_count - 1u].kind == FE_PS_ARRAY) {
        const PsValue *array = &state->stack[--state->stack_count];
        double *data = fe_type3_array_data(state, array);
        count = array->number_count;
        if (data == 0 || count % 4u != 0u || count > FE_PS_ARRAY_CAPACITY)
            return 0;
        memcpy(numbers, data, (size_t)count * sizeof(numbers[0]));
    } else if (state->stack[state->stack_count - 1u].kind == FE_PS_STRING) {
        if (!fe_type3_number_string(state, &state->stack[--state->stack_count], numbers, &count) || count % 4u != 0u)
            return 0;
    } else {
        count = 4u;
        if (!fe_type3_pop_numbers(state, count, numbers))
            return 0;
    }
    if (!clip && !fe_type3_graphics_save(state))
        return 0;
    state->current_path_count = 0u;
    for (i = 0u; i < count && ok; i += 4u) {
        double x = numbers[i], y = numbers[i + 1u];
        double right = x + numbers[i + 2u], top = y + numbers[i + 3u], temp;
        /* Rectangle subpaths have the same winding even for negative sizes. */
        if (right < x) { temp = x; x = right; right = temp; }
        if (top < y) { temp = y; y = top; top = temp; }
        ok = append_point(state, FONT_ENGINE_VECTOR_MOVE, x, y)
             && append_point(state, FONT_ENGINE_VECTOR_LINE, right, y)
             && append_point(state, FONT_ENGINE_VECTOR_LINE, right, top)
             && append_point(state, FONT_ENGINE_VECTOR_LINE, x, top)
             && append_point(state, FONT_ENGINE_VECTOR_CLOSE, 0.0, 0.0);
    }
    if (ok && clip) {
        ok = fe_type3_clip_path(state, FONT_ENGINE_VECTOR_CLIP);
        state->current_path_count = 0u;
        return ok;
    }
    if (ok && has_matrix) {
        state->stack[state->stack_count++] = matrix;
        ok = fe_type3_matrix_operator((const unsigned char *)"concat", 6u, state) == 1;
    }
    if (ok)
        ok = fe_type3_flush_path(state, stroke ? FONT_ENGINE_VECTOR_STROKE : FONT_ENGINE_VECTOR_FILL);
    if (!clip && !fe_type3_graphics_restore(state))
        return 0;
    return ok;
}
