#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TYPE3_ARRAY_LIMIT 4096u
#define TYPE3_ARRAY_LENGTH 65535u
#define TYPE3_ARRAY_ELEMENTS 1048576u
#define TYPE3_OBJECT_ELEMENTS 32768u

static int named(const unsigned char *op, uint32_t length, const char *name)
{
    return length == strlen(name) && memcmp(op, name, length) == 0;
}

static PsArray *array(PsExecution *state, const PsValue *value)
{
    PsArray *a;
    if (value->kind != FE_PS_ARRAY || value->array_ref == 0u || value->array_ref > state->array_count)
        return 0;
    a = &state->arrays[value->array_ref - 1u];
    if (value->array_offset > a->length || value->number_count > a->length - value->array_offset)
        return 0;
    return a;
}

static int make_objects(PsExecution *state, PsArray *a)
{
    uint32_t i;
    if (a->objects != 0) return 1;
    if (a->length > TYPE3_OBJECT_ELEMENTS - state->array_object_elements) return 0;
    if (a->length == 0u) return 1;
    a->objects = (PsValue *)calloc(a->length, sizeof(*a->objects));
    if (a->objects == 0) return 0;
    for (i = 0u; i < a->length; ++i) {
        a->objects[i].kind = FE_PS_NUMBER;
        a->objects[i].number = a->numbers[i];
        a->objects[i].real = a->numbers[i] != floor(a->numbers[i]);
    }
    state->array_object_elements += a->length;
    return 1;
}

int fe_type3_array_create(PsExecution *state, const double *numbers, uint32_t count, PsValue *result)
{
    PsArray *arrays, *a;
    uint32_t capacity, i;
    if (count > TYPE3_ARRAY_LENGTH || count > TYPE3_ARRAY_ELEMENTS - state->array_elements ||
        state->array_count >= TYPE3_ARRAY_LIMIT) return 0;
    if (state->array_count == state->array_capacity) {
        capacity = state->array_capacity == 0u ? 8u : state->array_capacity * 2u;
        if (capacity > TYPE3_ARRAY_LIMIT) capacity = TYPE3_ARRAY_LIMIT;
        arrays = (PsArray *)realloc(state->arrays, (size_t)capacity * sizeof(*arrays));
        if (arrays == 0) return 0;
        state->arrays = arrays;
        state->array_capacity = capacity;
    }
    a = &state->arrays[state->array_count];
    memset(a, 0, sizeof(*a));
    if (count != 0u) {
        a->numbers = (double *)calloc(count, sizeof(*a->numbers));
        if (a->numbers == 0) return 0;
        if (numbers != 0) memcpy(a->numbers, numbers, (size_t)count * sizeof(*numbers));
    }
    a->length = count;
    if (numbers == 0 && count != 0u) {
        if (!make_objects(state, a)) { free(a->numbers); return 0; }
        for (i = 0u; i < count; ++i) a->objects[i].kind = FE_PS_NULL;
        a->nonnumeric_count = count;
    }
    state->array_elements += count;
    memset(result, 0, sizeof(*result));
    result->kind = FE_PS_ARRAY;
    result->number_count = count;
    result->array_ref = ++state->array_count;
    return 1;
}

double *fe_type3_array_data(PsExecution *state, const PsValue *value)
{
    PsArray *a = array(state, value);
    uint32_t i;
    if (a == 0) return 0;
    if (a->length == 0u) return &a->empty;
    if (a->numbers == 0) return 0;
    if (a->nonnumeric_count != 0u)
        for (i = 0u; i < value->number_count; ++i)
            if (a->objects[value->array_offset + i].kind != FE_PS_NUMBER) return 0;
    return a->numbers + value->array_offset;
}

int fe_type3_array_get(PsExecution *state, const PsValue *value, uint32_t index, PsValue *out)
{
    PsArray *a = array(state, value);
    if (a == 0 || index >= value->number_count) return 0;
    index += value->array_offset;
    if (a->objects != 0) {
        *out = a->objects[index];
        if (out->kind == FE_PS_NUMBER) out->number = a->numbers[index];
    }
    else {
        memset(out, 0, sizeof(*out));
        out->kind = FE_PS_NUMBER;
        out->number = a->numbers[index];
        out->real = out->number != floor(out->number);
    }
    return 1;
}

int fe_type3_array_put(PsExecution *state, const PsValue *value, uint32_t index, const PsValue *item)
{
    PsArray *a = array(state, value);
    if (a == 0 || index >= value->number_count) return 0;
    index += value->array_offset;
    if ((item->kind != FE_PS_NUMBER || item->real) && !make_objects(state, a)) return 0;
    if (a->objects != 0) {
        if (a->objects[index].kind != FE_PS_NUMBER) --a->nonnumeric_count;
        if (item->kind != FE_PS_NUMBER) ++a->nonnumeric_count;
        a->objects[index] = *item;
    }
    if (item->kind == FE_PS_NUMBER) a->numbers[index] = item->number;
    return 1;
}

static int integer(const PsValue *value, uint32_t *out)
{
    if (value->kind != FE_PS_NUMBER || !(value->number >= 0.0 && value->number <= TYPE3_ARRAY_LENGTH) ||
        value->number != floor(value->number)) return 0;
    *out = (uint32_t)value->number;
    return 1;
}

static int transfer(PsExecution *state, const PsValue *source, const PsValue *destination,
                    uint32_t start)
{
    uint32_t i, n = source->number_count;
    int backwards;
    PsValue item;
    if (start > destination->number_count || n > destination->number_count - start) return 0;
    backwards = source->array_ref == destination->array_ref &&
                source->array_offset < destination->array_offset + start;
    for (i = 0u; i < n; ++i) {
        uint32_t j = backwards ? n - 1u - i : i;
        if (!fe_type3_array_get(state, source, j, &item) ||
            !fe_type3_array_put(state, destination, start + j, &item)) return 0;
    }
    return 1;
}

int fe_type3_array_operator(const unsigned char *op, uint32_t length, PsExecution *state)
{
    PsValue a, b, result;
    uint32_t n = state->stack_count, index, count, i;
    if (named(op, length, "array")) {
        if (n == 0u || !integer(&state->stack[n - 1u], &count) ||
            !fe_type3_array_create(state, 0, count, &result)) return 0;
        state->stack[n - 1u] = result;
        return 1;
    }
    if (named(op, length, "get") && n >= 2u && state->stack[n - 2u].kind == FE_PS_ARRAY) {
        a = state->stack[n - 2u];
        if (!fe_type3_readable(state, &a) || !integer(&state->stack[n - 1u], &index) || !fe_type3_array_get(state, &a, index, &result)) return 0;
        state->stack[n - 2u] = result;
        --state->stack_count;
        return 1;
    }
    if (named(op, length, "put") && n >= 3u && state->stack[n - 3u].kind == FE_PS_ARRAY) {
        if (!fe_type3_writable(state, &state->stack[n - 3u]) || !integer(&state->stack[n - 2u], &index) ||
            !fe_type3_array_put(state, &state->stack[n - 3u], index, &state->stack[n - 1u])) return 0;
        state->stack_count -= 3u;
        return 1;
    }
    if (named(op, length, "getinterval") || named(op, length, "putinterval")) {
        int put = named(op, length, "putinterval");
        if (n < 3u) return 0;
        a = state->stack[n - 3u];
        if (!(put ? fe_type3_writable(state, &a) : fe_type3_readable(state, &a)) ||
            array(state, &a) == 0 || !integer(&state->stack[n - 2u], &index) || index > a.number_count) return 0;
        if (put) {
            b = state->stack[n - 1u];
            if (!fe_type3_readable(state, &b) || array(state, &b) == 0 || !transfer(state, &b, &a, index)) return 0;
            state->stack_count -= 3u;
        } else {
            if (!integer(&state->stack[n - 1u], &count) || count > a.number_count - index) return 0;
            a.array_offset += index;
            a.number_count = count;
            state->stack_count -= 2u;
            state->stack[n - 3u] = a;
        }
        return 1;
    }
    if (named(op, length, "copy") && n >= 2u && state->stack[n - 1u].kind == FE_PS_ARRAY) {
        a = state->stack[n - 2u]; b = state->stack[n - 1u];
        if (!fe_type3_readable(state, &a) || !fe_type3_writable(state, &b) ||
            array(state, &a) == 0 || array(state, &b) == 0 || !transfer(state, &a, &b, 0u)) return 0;
        b.number_count = a.number_count;
        state->stack[n - 2u] = b;
        --state->stack_count;
        return 1;
    }
    if (named(op, length, "aload") || named(op, length, "astore")) {
        int store = named(op, length, "astore");
        if (n == 0u) return 0;
        a = state->stack[n - 1u];
        if (!(store ? fe_type3_writable(state, &a) : fe_type3_readable(state, &a)) || array(state, &a) == 0) return 0;
        if (store) {
            if (a.number_count > n - 1u) return 0;
            for (i = 0u; i < a.number_count; ++i)
                if (!fe_type3_array_put(state, &a, i, &state->stack[n - 1u - a.number_count + i])) return 0;
            state->stack_count -= a.number_count;
            state->stack[state->stack_count - 1u] = a;
        } else {
            if (a.number_count > 256u - n) return 0;
            --state->stack_count;
            for (i = 0u; i < a.number_count; ++i)
                if (!fe_type3_array_get(state, &a, i, &state->stack[state->stack_count++])) return 0;
            state->stack[state->stack_count++] = a;
        }
        return 1;
    }
    return -1;
}
