#include "fontengine/reader/Type3FontInternal.h"

#include <string.h>

/* Access belongs to the object, except for dictionaries, where it belongs
   to the shared value. Zero is unlimited, then read, execute and none. */
static int named(const unsigned char *op, uint32_t length, const char *name)
{
    return length == strlen(name) && memcmp(op, name, length) == 0;
}

static int composite(const PsValue *value)
{
    return value->kind == FE_PS_ARRAY || value->kind == FE_PS_PROCEDURE ||
           value->kind == FE_PS_STRING || value->kind == FE_PS_DICTIONARY;
}

static unsigned int access_of(const PsExecution *state, const PsValue *value)
{
    if (value->kind == FE_PS_DICTIONARY) {
        uint32_t id = (uint32_t)value->number;
        if (id >= 4u && id - 4u < state->dictionary_count)
            return state->dictionaries[id - 4u].access;
        if (id >= 1u && id <= 3u)
            return state->virtual_dictionary_access[id - 1u];
    }
    return value->access;
}

int fe_type3_readable(const PsExecution *state, const PsValue *value)
{
    return access_of(state, value) <= 1u;
}

int fe_type3_writable(const PsExecution *state, const PsValue *value)
{
    return access_of(state, value) == 0u;
}

int fe_type3_attribute_operator(const unsigned char *op, uint32_t length, PsExecution *state)
{
    PsValue *value;
    unsigned int access, requested;
    int test, result;
    if (named(op, length, "type")) {
        const char *name;
        if (state->stack_count == 0u) return 0;
        value = &state->stack[state->stack_count - 1u];
        switch (value->kind) {
        case FE_PS_NUMBER: name = value->real ? "realtype" : "integertype"; break;
        case FE_PS_NAME: name = "nametype"; break;
        case FE_PS_STRING: name = "stringtype"; break;
        case FE_PS_PROCEDURE: case FE_PS_ARRAY: name = "arraytype"; break;
        case FE_PS_DICTIONARY: name = "dicttype"; break;
        case FE_PS_BOOLEAN: name = "booleantype"; break;
        case FE_PS_FONT: name = "fonttype"; break;
        case FE_PS_MARK: name = "marktype"; break;
        case FE_PS_NULL: name = "nulltype"; break;
        case FE_PS_OPERATOR: name = "operatortype"; break;
        case FE_PS_SAVE: name = "savetype"; break;
        default: return 0;
        }
        memset(value, 0, sizeof(*value));
        value->kind = FE_PS_NAME;
        value->executable = 1;
        value->length = (uint32_t)strlen(name);
        memcpy(value->bytes, name, value->length);
        return 1;
    }
    if (length == 0u || (op[0] != 'b' && op[0] != 'c' && op[0] != 'e' && op[0] != 'n' &&
                         op[0] != 'r' && op[0] != 'w' && op[0] != 'x')) return -1;
    if (named(op, length, "bind"))
        return state->stack_count != 0u && fe_type3_bind(state, &state->stack[state->stack_count - 1u]);
    test = named(op, length, "xcheck") ? 1 : named(op, length, "rcheck") ? 2 :
           named(op, length, "wcheck") ? 3 : 0;
    requested = named(op, length, "readonly") ? 1u : named(op, length, "executeonly") ? 2u :
                named(op, length, "noaccess") ? 3u : 0u;
    if (!test && !requested && !named(op, length, "cvx") && !named(op, length, "cvlit"))
        return -1;
    if (state->stack_count == 0u) return 0;
    value = &state->stack[state->stack_count - 1u];
    if (named(op, length, "cvx") || named(op, length, "cvlit")) {
        value->executable = named(op, length, "cvx");
        return 1;
    }
    access = access_of(state, value);
    if (test) {
        if (test != 1 && !composite(value)) return 0;
        result = test == 1 ? value->executable : test == 2 ? access <= 1u : access == 0u;
        memset(value, 0, sizeof(*value));
        value->kind = FE_PS_BOOLEAN;
        value->number = result != 0;
        return 1;
    }
    if (!composite(value) || (value->kind == FE_PS_DICTIONARY && (requested == 2u || access > 1u)))
        return 0;
    if (requested > access) {
        if (value->kind == FE_PS_DICTIONARY) {
            uint32_t id = (uint32_t)value->number;
            if (id >= 4u && id - 4u < state->dictionary_count) state->dictionaries[id - 4u].access = requested;
            else if (id >= 1u && id <= 3u) state->virtual_dictionary_access[id - 1u] = requested;
            else return 0;
        } else value->access = requested;
    }
    return 1;
}
