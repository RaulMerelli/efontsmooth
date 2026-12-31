#include "fontengine/reader/Type3FontInternal.h"

#include <string.h>

#define TYPE3_EXEC_DEPTH 32u
#define TYPE3_EXEC_OPERATIONS 2000000u

int fe_type3_is_procedure(const PsValue *value)
{
    return value->executable && (value->kind == FE_PS_PROCEDURE || value->kind == FE_PS_ARRAY);
}

static int push(PsExecution *state, const PsValue *value)
{
    if (state->stack_count >= 256u)
        return 0;
    state->stack[state->stack_count++] = *value;
    return 1;
}

/* Objects obtained through a name or exec are invoked. Arrays encountered
   directly within an executable array are pushed as procedure literals. */
static int run_value(PsExecution *state, const PsValue *value, uint32_t depth)
{
    uint32_t i;
    if (depth > TYPE3_EXEC_DEPTH || ++state->operations > TYPE3_EXEC_OPERATIONS)
        return 0;
    if (!value->executable)
        return push(state, value);
    if (value->kind == FE_PS_NAME)
        return fe_type3_resolve(state, value, depth + 1u);
    if (value->kind == FE_PS_OPERATOR)
        return fe_type3_invoke_operator(value->bytes, value->length, state, depth + 1u);
    if (value->kind == FE_PS_PROCEDURE) {
        PsValue bound = *value;
        if (value->access >= 3u)
            return 0;
        if (fe_type3_bound_procedure(state, &bound))
            return fe_type3_run_value(state, &bound, depth + 1u);
        return fe_type3_execute_owned(value->procedure, value->procedure_length, state, depth + 1u,
                                       value->string_ref, value->vm_generation, 1);
    }
    if (value->kind == FE_PS_STRING) {
        const unsigned char *bytes = fe_type3_string_data(state, value);
        if (value->access >= 3u || bytes == 0)
            return 0;
        return fe_type3_execute_owned(bytes, value->length, state, depth + 1u, value->string_ref, 0u, 0);
    }
    if (value->kind == FE_PS_ARRAY) {
        if (value->access >= 3u)
            return 0;
        for (i = 0u; i < value->number_count; ++i) {
            PsValue item;
            if (!fe_type3_array_get(state, value, i, &item))
                return 0;
            if (item.kind == FE_PS_NAME && item.executable) {
                if (!fe_type3_resolve(state, &item, depth + 1u))
                    return 0;
            } else if (item.kind == FE_PS_OPERATOR && item.executable) {
                if (!fe_type3_run_value(state, &item, depth + 1u))
                    return 0;
            } else if (item.kind == FE_PS_STRING && item.executable) {
                if (!fe_type3_run_value(state, &item, depth + 1u))
                    return 0;
            } else if (!push(state, &item))
                return 0;
            if (state->control)
                break;
        }
        return 1;
    }
    if (value->kind == FE_PS_NULL)
        return 1;
    return push(state, value);
}

int fe_type3_run_value(PsExecution *state, const PsValue *value, uint32_t depth)
{
    int result;
    if (!fe_type3_execution_pin(state, value))
        return 0;
    result = run_value(state, value, depth);
    fe_type3_execution_unpin(state);
    return result;
}

int fe_type3_execute_operator(const unsigned char *op, uint32_t length, PsExecution *state,
                               uint32_t depth)
{
    PsValue value;
    if (length != 4u || memcmp(op, "exec", 4u) != 0)
        return -1;
    if (state->stack_count == 0)
        return 0;
    value = state->stack[--state->stack_count];
    return fe_type3_run_value(state, &value, depth + 1u);
}

static int pop(PsExecution *state, uint32_t count, PsValue *values)
{
    uint32_t i;
    if (state->stack_count < count)
        return 0;
    for (i = 0u; i < count; ++i)
        values[i] = state->stack[state->stack_count - count + i];
    state->stack_count -= count;
    return 1;
}

static int named(const unsigned char *op, uint32_t length, const char *name)
{
    return length == strlen(name) && memcmp(op, name, length) == 0;
}

int fe_type3_loop_leave(PsExecution *state)
{
    if (state->loop_depth == 0)
        return 0;
    --state->loop_depth;
    if (state->control == FE_PS_CONTROL_EXIT)
        state->control = FE_PS_CONTROL_NONE;
    return 1;
}

int fe_type3_control_operator(const unsigned char *op, uint32_t length, PsExecution *state,
                               uint32_t depth)
{
    PsValue procedure;
    uint32_t barrier;
    int ok;
    PsValue values[4];
    uint32_t index;
    if (named(op, length, "for")) {
        double first, step, limit, value;
        if (!pop(state, 4u, values) || values[0].kind != FE_PS_NUMBER || values[1].kind != FE_PS_NUMBER ||
            values[2].kind != FE_PS_NUMBER || !fe_type3_is_procedure(&values[3]) ||
            values[3].access >= 3u || values[1].number == 0.0)
            return 0;
        first = values[0].number;
        step = values[1].number;
        limit = values[2].number;
        ++state->loop_depth;
        for (value = first; step > 0.0 ? value <= limit : value >= limit; value += step) {
            PsValue item;
            if (++state->operations > 2000000u || value != value || fabs(value) > 10000000.0)
                return 0;
            memset(&item, 0, sizeof(item));
            item.kind = FE_PS_NUMBER;
            item.number = value;
            if (!push(state, &item) || !fe_type3_run_value(state, &values[3], depth + 1u))
                return 0;
            if (state->control)
                break;
        }
        return fe_type3_loop_leave(state);
    }
    if (named(op, length, "repeat")) {
        uint32_t count;
        if (!pop(state, 2u, values) || values[0].kind != FE_PS_NUMBER ||
            !fe_type3_is_procedure(&values[1]) || values[1].access >= 3u || !(values[0].number >= 0.0) ||
            values[0].number > 2000000u || floor(values[0].number) != values[0].number)
            return 0;
        count = (uint32_t)values[0].number;
        ++state->loop_depth;
        for (index = 0u; index < count; ++index) {
            if (++state->operations > 2000000u || !fe_type3_run_value(state, &values[1], depth + 1u))
                return 0;
            if (state->control)
                break;
        }
        return fe_type3_loop_leave(state);
    }
    if (named(op, length, "forall")) {
        uint32_t count;
        if (!pop(state, 2u, values) || !fe_type3_is_procedure(&values[1]) || values[1].access >= 3u ||
            !fe_type3_readable(state, &values[0]))
            return 0;
        if (values[0].kind == FE_PS_ARRAY)
            count = values[0].number_count;
        else if (values[0].kind == FE_PS_STRING)
            count = values[0].length;
        else if (values[0].kind == FE_PS_DICTIONARY) {
            PsValue key, value;
            if (fe_type3_dictionary_entry(state, &values[0], 0u, &key, &value, &count) < 0)
                return 0;
        } else
            return 0;
        ++state->loop_depth;
        for (index = 0u; index < count; ++index) {
            PsValue item, key;
            if (++state->operations > 2000000u)
                return 0;
            if (values[0].kind == FE_PS_DICTIONARY) {
                uint32_t current_count;
                if (fe_type3_dictionary_entry(state, &values[0], index, &key, &item, &current_count) != 1 ||
                    !push(state, &key))
                    return 0;
            } else {
                if (values[0].kind == FE_PS_ARRAY) {
                    if (!fe_type3_array_get(state, &values[0], index, &item))
                        return 0;
                } else {
                    const unsigned char *data;
                    memset(&item, 0, sizeof(item));
                    item.kind = FE_PS_NUMBER;
                    data = fe_type3_string_data(state, &values[0]);
                    if (data == 0)
                        return 0;
                    item.number = data[index];
                }
            }
            if (!push(state, &item) || !fe_type3_run_value(state, &values[1], depth + 1u))
                return 0;
            if (state->control)
                break;
        }
        return fe_type3_loop_leave(state);
    }
    if (named(op, length, "exit")) {
        if (state->loop_depth <= state->loop_barrier)
            return 0;
        state->control = FE_PS_CONTROL_EXIT;
        return 1;
    }
    if (named(op, length, "stop")) {
        if (!state->stop_depth)
            return 0;
        state->control = FE_PS_CONTROL_STOP;
        return 1;
    }
    if (!named(op, length, "loop") && !named(op, length, "stopped"))
        return -1;
    if (!state->stack_count)
        return 0;
    procedure = state->stack[--state->stack_count];
    if (named(op, length, "stopped")) {
        barrier = state->loop_barrier;
        state->loop_barrier = state->loop_depth;
        ++state->stop_depth;
        ok = fe_type3_run_value(state, &procedure, depth + 1u);
        --state->stop_depth;
        state->loop_barrier = barrier;
        if (!ok)
            return 0;
        if (state->stack_count >= 256u)
            return 0;
        memset(&procedure, 0, sizeof(procedure));
        procedure.kind = FE_PS_BOOLEAN;
        procedure.number = state->control == FE_PS_CONTROL_STOP ? 1.0 : 0.0;
        state->control = FE_PS_CONTROL_NONE;
        state->stack[state->stack_count++] = procedure;
        return 1;
    }
    if (!fe_type3_is_procedure(&procedure) || procedure.access >= 3u)
        return 0;
    ++state->loop_depth;
    do {
        if (++state->operations > 2000000u || !fe_type3_run_value(state, &procedure, depth + 1u))
            return 0;
    } while (!state->control);
    return fe_type3_loop_leave(state);
}
