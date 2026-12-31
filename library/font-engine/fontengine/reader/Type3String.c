#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PS_STRING_LENGTH 65535u
#define PS_STRING_COUNT 4096u
#define PS_STRING_BYTES 1048576u

static int named(const unsigned char *op, uint32_t length, const char *name)
{
    return length == strlen(name) && memcmp(op, name, length) == 0;
}

static int integer(const PsValue *value, uint32_t limit, uint32_t *out)
{
    if (value->kind != FE_PS_NUMBER || !(value->number >= 0.0 && value->number <= limit) ||
        value->number != floor(value->number)) return 0;
    *out = (uint32_t)value->number;
    return 1;
}

const unsigned char *fe_type3_string_data(const PsExecution *state, const PsValue *value)
{
    const PsString *s;
    if (value->kind != FE_PS_STRING) return 0;
    if (value->string_ref == 0u) return value->length <= sizeof(value->bytes) ? value->bytes : 0;
    if (value->string_ref > state->string_count) return 0;
    s = &state->strings[value->string_ref - 1u];
    if (value->string_offset > s->length || value->length > s->length - value->string_offset) return 0;
    return s->bytes + value->string_offset;
}

static int create(PsExecution *state, const unsigned char *bytes, uint32_t length, PsValue *value)
{
    PsString *items, *s;
    uint32_t capacity;
    if (length > PS_STRING_LENGTH || length > PS_STRING_BYTES - state->string_bytes ||
        state->string_count >= PS_STRING_COUNT) return 0;
    if (state->string_count == state->string_capacity) {
        capacity = state->string_capacity == 0u ? 8u : state->string_capacity * 2u;
        if (capacity > PS_STRING_COUNT) capacity = PS_STRING_COUNT;
        items = (PsString *)realloc(state->strings, (size_t)capacity * sizeof(*items));
        if (items == 0) return 0;
        state->strings = items;
        state->string_capacity = capacity;
    }
    s = &state->strings[state->string_count];
    s->bytes = (unsigned char *)calloc(length == 0u ? 1u : length, 1u);
    if (s->bytes == 0) return 0;
    s->length = length;
    if (bytes != 0 && length != 0u) memcpy(s->bytes, bytes, length);
    memset(value, 0, sizeof(*value));
    value->kind = FE_PS_STRING;
    value->length = length;
    value->string_ref = ++state->string_count;
    state->string_bytes += length;
    return 1;
}

int fe_type3_string_create(PsExecution *state, const unsigned char *bytes, uint32_t length, PsValue *value)
{
    return create(state, bytes, length, value);
}

int fe_type3_string_materialize(PsExecution *state, PsValue *value)
{
    PsValue result;
    if (value->kind != FE_PS_STRING || value->string_ref != 0u) return 1;
    if (value->length > sizeof(value->bytes) || !create(state, value->bytes, value->length, &result)) return 0;
    *value = result;
    return 1;
}

static int convert_string(PsExecution *state, int with_radix)
{
    static const char digits[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    uint32_t n = state->stack_count, length = 0u, radix = 10u;
    PsValue value, target;
    const unsigned char *source = 0, *destination;
    char text[64], reversed[32];
    if (n < (with_radix ? 3u : 2u)) return 0;
    target = state->stack[n - 1u];
    value = state->stack[n - (with_radix ? 3u : 2u)];
    destination = fe_type3_string_data(state, &target);
    if (!fe_type3_writable(state, &target) || destination == 0 || target.string_ref == 0u) return 0;
    if (with_radix && (!integer(&state->stack[n - 2u], 36u, &radix) || radix < 2u ||
                       value.kind != FE_PS_NUMBER)) return 0;
    if (value.kind == FE_PS_STRING) {
        if (!fe_type3_readable(state, &value) || (source = fe_type3_string_data(state, &value)) == 0) return 0;
        length = value.length;
    } else if (value.kind == FE_PS_NAME || value.kind == FE_PS_OPERATOR) {
        source = value.bytes; length = value.length;
    } else {
        if (value.kind == FE_PS_NUMBER && radix != 10u) {
            double number = value.number < 0.0 ? ceil(value.number) : floor(value.number);
            uint32_t bits, count = 0u;
            if (number < INT_MIN || number > INT_MAX) return 0;
            bits = (uint32_t)(int32_t)number;
            do { reversed[count++] = digits[bits % radix]; bits /= radix; } while (bits != 0u);
            while (count != 0u) text[length++] = reversed[--count];
        } else if (value.kind == FE_PS_NUMBER) {
            if (value.real || value.number < INT_MIN || value.number > INT_MAX) {
                sprintf(text, "%.15g", value.number);
                if (strchr(text, '.') == 0 && strchr(text, 'e') == 0 && strchr(text, 'E') == 0) strcat(text, ".0");
            } else sprintf(text, "%.0f", value.number);
            length = (uint32_t)strlen(text);
        } else {
            const char *literal = value.kind == FE_PS_BOOLEAN ? (value.number ? "true" : "false") : "--nostringval--";
            strcpy(text, literal); length = (uint32_t)strlen(text);
        }
        source = (const unsigned char *)text;
    }
    if (length > target.length) return 0;
    memmove((unsigned char *)destination, source, length);
    target.length = length;
    state->stack[n - (with_radix ? 3u : 2u)] = target;
    state->stack_count -= with_radix ? 2u : 1u;
    return 1;
}

int fe_type3_string_operator(const unsigned char *op, uint32_t length, PsExecution *state)
{
    PsValue a, b, result;
    const unsigned char *source, *destination;
    uint32_t n = state->stack_count, index, count;
    int get = named(op, length, "get"), put = named(op, length, "put");
    int interval = named(op, length, "getinterval"), replace = named(op, length, "putinterval");
    int copy = named(op, length, "copy");
    if (named(op, length, "cvs") || named(op, length, "cvrs"))
        return convert_string(state, named(op, length, "cvrs"));
    if (named(op, length, "cvn")) {
        if (n == 0u) return 0;
        a = state->stack[n - 1u];
        source = fe_type3_string_data(state, &a);
        if (!fe_type3_readable(state, &a) || source == 0 || a.length > sizeof(result.bytes)) return 0;
        memset(&result, 0, sizeof(result));
        result.kind = FE_PS_NAME;
        result.length = a.length;
        result.executable = a.executable;
        memcpy(result.bytes, source, a.length);
        state->stack[n - 1u] = result;
        return 1;
    }
    if (named(op, length, "string")) {
        if (n == 0u || !integer(&state->stack[n - 1u], PS_STRING_LENGTH, &count) ||
            !create(state, 0, count, &result)) return 0;
        state->stack[n - 1u] = result;
        return 1;
    }
    if (named(op, length, "length") && n != 0u && state->stack[n - 1u].kind == FE_PS_STRING) {
        if (!fe_type3_readable(state, &state->stack[n - 1u])) return 0;
        count = state->stack[n - 1u].length;
        memset(&state->stack[n - 1u], 0, sizeof(result));
        state->stack[n - 1u].kind = FE_PS_NUMBER;
        state->stack[n - 1u].number = count;
        return 1;
    }
    if (get && n >= 2u && state->stack[n - 2u].kind == FE_PS_STRING) {
        a = state->stack[n - 2u];
        source = fe_type3_string_data(state, &a);
        if (!fe_type3_readable(state, &a) || source == 0 || !integer(&state->stack[n - 1u], a.length, &index) || index == a.length) return 0;
        memset(&result, 0, sizeof(result));
        result.kind = FE_PS_NUMBER;
        result.number = source[index];
        state->stack[n - 2u] = result;
        --state->stack_count;
        return 1;
    }
    if (put && n >= 3u && state->stack[n - 3u].kind == FE_PS_STRING) {
        a = state->stack[n - 3u];
        destination = fe_type3_string_data(state, &a);
        if (!fe_type3_writable(state, &a) || destination == 0 || a.string_ref == 0u ||
            !integer(&state->stack[n - 2u], a.length, &index) || index == a.length ||
            !integer(&state->stack[n - 1u], 255u, &count)) return 0;
        ((unsigned char *)destination)[index] = (unsigned char)count;
        state->stack_count -= 3u;
        return 1;
    }
    if ((interval || replace) && n >= 3u && state->stack[n - 3u].kind == FE_PS_STRING) {
        a = state->stack[n - 3u];
        if (!(replace ? fe_type3_writable(state, &a) : fe_type3_readable(state, &a))) return 0;
        destination = fe_type3_string_data(state, &a);
        if (destination == 0 || !integer(&state->stack[n - 2u], a.length, &index)) return 0;
        if (interval) {
            if (!integer(&state->stack[n - 1u], a.length - index, &count)) return 0;
            a.string_offset += index;
            a.length = count;
            state->stack[n - 3u] = a;
            state->stack_count -= 2u;
        } else {
            b = state->stack[n - 1u];
            source = fe_type3_string_data(state, &b);
            if (!fe_type3_readable(state, &b) || source == 0 || a.string_ref == 0u || b.length > a.length - index) return 0;
            memmove((unsigned char *)destination + index, source, b.length);
            state->stack_count -= 3u;
        }
        return 1;
    }
    if (copy && n >= 2u && state->stack[n - 1u].kind == FE_PS_STRING) {
        a = state->stack[n - 2u]; b = state->stack[n - 1u];
        source = fe_type3_string_data(state, &a);
        destination = fe_type3_string_data(state, &b);
        if (!fe_type3_readable(state, &a) || !fe_type3_writable(state, &b) ||
            source == 0 || destination == 0 || b.string_ref == 0u || a.length > b.length) return 0;
        memmove((unsigned char *)destination, source, a.length);
        b.length = a.length;
        state->stack[n - 2u] = b;
        --state->stack_count;
        return 1;
    }
    return -1;
}
