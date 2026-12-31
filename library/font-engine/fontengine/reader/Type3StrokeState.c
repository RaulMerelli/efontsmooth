#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <string.h>

static int named(const unsigned char *op, uint32_t length, const char *name)
{
    return length == strlen(name) && memcmp(op, name, length) == 0;
}

int fe_type3_stroke_state(const unsigned char *op, uint32_t length, PsExecution *state)
{
    double value;
    uint32_t i;
    int width = named(op, length, "setlinewidth");
    int cap = named(op, length, "setlinecap");
    int join = named(op, length, "setlinejoin");
    int limit = named(op, length, "setmiterlimit");
    if (named(op, length, "setdash")) {
        PsValue array, offset;
        double *data, sum = 0.0;
        if (state->stack_count < 2u) return 0;
        array = state->stack[state->stack_count - 2u];
        offset = state->stack[state->stack_count - 1u];
        data = fe_type3_array_data(state, &array);
        if (data == 0 || array.number_count > FE_PS_ARRAY_CAPACITY || offset.kind != FE_PS_NUMBER) return 0;
        for (i = 0u; i < array.number_count; ++i) {
            if (data[i] < 0.0) return 0;
            sum += data[i];
        }
        if (array.number_count != 0u && !(sum > 0.0)) return 0;
        memcpy(state->state.dash, data, (size_t)array.number_count * sizeof(*data));
        state->state.dash_count = array.number_count;
        state->state.dash_offset = offset.number;
        state->stack_count -= 2u;
        return 1;
    }
    if (named(op, length, "currentdash")) {
        PsValue *array, *offset;
        if (state->stack_count > 254u) return 0;
        array = &state->stack[state->stack_count];
        if (!fe_type3_array_create(state, state->state.dash, state->state.dash_count, array)) return 0;
        offset = array + 1;
        memset(offset, 0, sizeof(*offset));
        offset->kind = FE_PS_NUMBER;
        offset->number = state->state.dash_offset;
        state->stack_count += 2u;
        return 1;
    }
    if (!width && !cap && !join && !limit)
        return -1;
    if (!fe_type3_pop_numbers(state, 1u, &value) || value < 0.0)
        return 0;
    if (width)
        state->state.line_width = value;
    else if (limit) {
        if (value < 1.0)
            return 0;
        state->state.miter_limit = value;
    } else {
        if (value > 2.0 || floor(value) != value)
            return 0;
        if (cap)
            state->state.line_cap = (uint32_t)value;
        else
            state->state.line_join = (uint32_t)value;
    }
    return 1;
}
