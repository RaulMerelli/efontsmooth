#include "fontengine/reader/Type3FontInternal.h"

#include <stdlib.h>
#include <string.h>

#define DICTIONARY_BASE 4u
#define DICTIONARY_LIMIT 4096u
#define DICTIONARY_ENTRIES 4096u
#define DICTIONARY_TOTAL_ENTRIES 8192u

static int named(const unsigned char *op, uint32_t length, const char *name)
{
    return length == strlen(name) && memcmp(op, name, length) == 0;
}

static int push(PsExecution *state, const PsValue *value)
{
    if (state->stack_count >= 256u) return 0;
    state->stack[state->stack_count++] = *value;
    return 1;
}

static PsDictionary *dictionary(PsExecution *state, const PsValue *value)
{
    uint32_t index;
    if (value->kind != FE_PS_DICTIONARY || value->number < DICTIONARY_BASE ||
        value->number >= (double)(DICTIONARY_BASE + state->dictionary_count)) return 0;
    index = (uint32_t)value->number - DICTIONARY_BASE;
    return &state->dictionaries[index];
}

static int key_equal(const PsValue *a, const PsValue *b)
{
    int a_name = a->kind == FE_PS_NAME || a->kind == FE_PS_STRING;
    int b_name = b->kind == FE_PS_NAME || b->kind == FE_PS_STRING;
    if (a_name && b_name)
        return a->length == b->length && memcmp(a->bytes, b->bytes, a->length) == 0;
    return a->kind == b->kind &&
           (a->kind == FE_PS_NUMBER || a->kind == FE_PS_BOOLEAN) && a->number == b->number;
}

static int normalize_key(PsExecution *state, const PsValue *key, PsValue *out)
{
    const unsigned char *bytes;
    *out = *key;
    if (key->kind != FE_PS_STRING) return 1;
    bytes = fe_type3_string_data(state, key);
    if (!fe_type3_readable(state, key) || bytes == 0 || key->length > sizeof(out->bytes)) return 0;
    memset(out, 0, sizeof(*out));
    out->kind = FE_PS_NAME;
    out->length = key->length;
    memcpy(out->bytes, bytes, key->length);
    return 1;
}

int fe_type3_dictionary_create(PsExecution *state, PsValue *result)
{
    PsDictionary *items;
    uint32_t capacity;
    if (state->dictionary_count >= DICTIONARY_LIMIT) return 0;
    if (state->dictionary_count == state->dictionary_capacity) {
        capacity = state->dictionary_capacity == 0u ? 8u : state->dictionary_capacity * 2u;
        if (capacity > DICTIONARY_LIMIT) capacity = DICTIONARY_LIMIT;
        items = (PsDictionary *)realloc(state->dictionaries, (size_t)capacity * sizeof(*items));
        if (items == 0) return 0;
        state->dictionaries = items;
        state->dictionary_capacity = capacity;
    }
    memset(&state->dictionaries[state->dictionary_count], 0, sizeof(*items));
    memset(result, 0, sizeof(*result));
    result->kind = FE_PS_DICTIONARY;
    result->number = (double)(DICTIONARY_BASE + state->dictionary_count++);
    return 1;
}

int fe_type3_dictionary_get(PsExecution *state, const PsValue *dict,
                             const PsValue *key, PsValue *result)
{
    PsValue normalized;
    PsDictionary *d = dictionary(state, dict);
    uint32_t i;
    if (d == 0 || !fe_type3_readable(state, dict) || !normalize_key(state, key, &normalized)) return 0;
    for (i = 0u; i < d->count; ++i) {
        if (key_equal(&d->entries[i].key, &normalized)) {
            *result = d->entries[i].value;
            return 1;
        }
    }
    return 0;
}

int fe_type3_dictionary_entry(PsExecution *state, const PsValue *dict, uint32_t index,
                               PsValue *key, PsValue *value, uint32_t *count)
{
    PsDictionary *d = dictionary(state, dict);
    if (d == 0 || !fe_type3_readable(state, dict)) return -1;
    *count = d->count;
    if (index >= d->count) return 0;
    *key = d->entries[index].key;
    *value = d->entries[index].value;
    return 1;
}

int fe_type3_dictionary_put(PsExecution *state, const PsValue *dict,
                             const PsValue *key, const PsValue *value)
{
    PsValue normalized;
    PsDictionary *d = dictionary(state, dict);
    PsDictionaryEntry *entries;
    uint32_t i, capacity;
    if (d == 0 || !fe_type3_writable(state, dict) || !normalize_key(state, key, &normalized) ||
        (key->kind != FE_PS_NAME && key->kind != FE_PS_STRING &&
                   key->kind != FE_PS_NUMBER && key->kind != FE_PS_BOOLEAN)) return 0;
    for (i = 0u; i < d->count; ++i) {
        if (key_equal(&d->entries[i].key, &normalized)) {
            d->entries[i].value = *value;
            return 1;
        }
    }
    if (d->count >= DICTIONARY_ENTRIES || state->dictionary_entry_count >= DICTIONARY_TOTAL_ENTRIES) return 0;
    if (d->count == d->capacity) {
        capacity = d->capacity == 0u ? 4u : d->capacity * 2u;
        if (capacity > DICTIONARY_ENTRIES) capacity = DICTIONARY_ENTRIES;
        entries = (PsDictionaryEntry *)realloc(d->entries, (size_t)capacity * sizeof(*entries));
        if (entries == 0) return 0;
        d->entries = entries;
        d->capacity = capacity;
    }
    d->entries[d->count].key = normalized;
    d->entries[d->count].value = *value;
    ++d->count;
    ++state->dictionary_entry_count;
    return 1;
}

int fe_type3_dictionary_local(PsExecution *state, const PsValue *key, PsValue *result)
{
    uint32_t depth = state->dictionary_depth;
    while (depth != 0u) {
        PsValue dict;
        memset(&dict, 0, sizeof(dict));
        dict.kind = FE_PS_DICTIONARY;
        dict.number = state->dictionary_stack[--depth];
        if (fe_type3_dictionary_get(state, &dict, key, result)) return 1;
    }
    return 0;
}

static void scalar(PsValue *value, PsValueKind kind, double number)
{
    memset(value, 0, sizeof(*value));
    value->kind = kind;
    value->number = number;
}

int fe_type3_dictionary_operator(const unsigned char *op, uint32_t length, PsExecution *state)
{
    PsValue a, b, result;
    uint32_t n = state->stack_count, i;
    PsDictionary *d;
    if (named(op, length, "dict")) {
        if (n == 0u) return 0;
        a = state->stack[--state->stack_count];
        if (a.kind != FE_PS_NUMBER || a.number < 0.0) return 0;
        return fe_type3_dictionary_create(state, &result) && push(state, &result);
    }
    if (named(op, length, "<<")) {
        scalar(&result, FE_PS_MARK, 0.0);
        return push(state, &result);
    }
    if (named(op, length, ">>")) {
        uint32_t mark;
        i = n;
        while (i != 0u && state->stack[i - 1u].kind != FE_PS_MARK) --i;
        if (i == 0u || ((n - i) & 1u) != 0u || !fe_type3_dictionary_create(state, &result)) return 0;
        mark = i;
        while (i < n) {
            if (!fe_type3_dictionary_put(state, &result, &state->stack[i], &state->stack[i + 1u])) return 0;
            i += 2u;
        }
        state->stack_count = mark - 1u;
        return push(state, &result);
    }
    if (named(op, length, "begin")) {
        if (n == 0u || state->dictionary_depth >= 32u) return 0;
        a = state->stack[--state->stack_count];
        if (a.kind != FE_PS_DICTIONARY || a.number < 1.0 || !fe_type3_readable(state, &a)) return 0;
        state->dictionary_stack[state->dictionary_depth++] = (uint32_t)a.number;
        return 1;
    }
    if (named(op, length, "end")) {
        if (state->dictionary_depth <= 1u) return 0;
        --state->dictionary_depth;
        return 1;
    }
    if (named(op, length, "currentdict")) {
        if (state->dictionary_depth == 0u) return 0;
        scalar(&result, FE_PS_DICTIONARY, state->dictionary_stack[state->dictionary_depth - 1u]);
        return push(state, &result);
    }
    if (named(op, length, "def") || named(op, length, "store")) {
        if (n < 2u || state->dictionary_depth == 0u) return 0;
        scalar(&result, FE_PS_DICTIONARY, state->dictionary_stack[state->dictionary_depth - 1u]);
        if (named(op, length, "store")) {
            PsValue unused;
            uint32_t depth = state->dictionary_depth;
            while (depth != 0u) {
                scalar(&a, FE_PS_DICTIONARY, state->dictionary_stack[--depth]);
                if (fe_type3_dictionary_get(state, &a, &state->stack[n - 2u], &unused)) {
                    result = a;
                    break;
                }
            }
        }
        if (!fe_type3_dictionary_put(state, &result, &state->stack[n - 2u], &state->stack[n - 1u])) return 0;
        state->stack_count -= 2u;
        return 1;
    }
    if (named(op, length, "load") || named(op, length, "where")) {
        int found;
        uint32_t depth;
        if (n == 0u) return 0;
        a = state->stack[--state->stack_count];
        found = fe_type3_dictionary_local(state, &a, &result);
        if (!found) found = fe_type3_global(state, &a, &result);
        if (!found) found = fe_type3_builtin(&a, &result);
        if (named(op, length, "load")) return found && push(state, &result);
        if (found) {
            depth = state->dictionary_depth;
            scalar(&b, FE_PS_DICTIONARY, 1.0);
            while (depth != 0u) {
                PsValue candidate;
                scalar(&candidate, FE_PS_DICTIONARY, state->dictionary_stack[--depth]);
                if (fe_type3_dictionary_get(state, &candidate, &a, &result)) {
                    b = candidate;
                    break;
                }
            }
            if (!push(state, &b)) return 0;
        }
        scalar(&result, FE_PS_BOOLEAN, found ? 1.0 : 0.0);
        return push(state, &result);
    }
    if ((named(op, length, "length") ? n >= 1u : n >= 2u) &&
        (named(op, length, "get") || named(op, length, "known") || named(op, length, "length")) &&
        state->stack[n - (named(op, length, "length") ? 1u : 2u)].kind == FE_PS_DICTIONARY) {
        uint32_t pos = n - (named(op, length, "length") ? 1u : 2u);
        d = dictionary(state, &state->stack[pos]);
        if (d == 0) return -1;
        if (!fe_type3_readable(state, &state->stack[pos])) return 0;
        if (named(op, length, "length")) {
            scalar(&result, FE_PS_NUMBER, d->count);
            state->stack_count = pos;
            return push(state, &result);
        }
        if (n < 2u) return 0;
        a = state->stack[pos]; b = state->stack[pos + 1u];
        state->stack_count = pos;
        if (named(op, length, "known")) {
            int found = fe_type3_dictionary_get(state, &a, &b, &result);
            scalar(&result, FE_PS_BOOLEAN, found ? 1.0 : 0.0);
            return push(state, &result);
        }
        return fe_type3_dictionary_get(state, &a, &b, &result) && push(state, &result);
    }
    if (named(op, length, "put") && n >= 3u && state->stack[n - 3u].kind == FE_PS_DICTIONARY) {
        if (!fe_type3_dictionary_put(state, &state->stack[n - 3u], &state->stack[n - 2u],
                                       &state->stack[n - 1u])) return 0;
        state->stack_count -= 3u;
        return 1;
    }
    return -1;
}
