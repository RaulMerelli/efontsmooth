#include "fontengine/reader/Type3FontInternal.h"

#include <stdlib.h>
#include <string.h>

static int same(const unsigned char *bytes, uint32_t length, const char *name)
{
    return length == strlen(name) && memcmp(bytes, name, length) == 0;
}

static const unsigned char *find_bytes(const unsigned char *bytes, uint32_t length, const char *needle)
{
    uint32_t i, n = (uint32_t)strlen(needle);
    if (n > length)
        return 0;
    for (i = 0u; i <= length - n; ++i)
        if (memcmp(bytes + i, needle, n) == 0)
            return bytes + i;
    return 0;
}

int fe_type3_resource(const unsigned char **bytes, uint32_t *length)
{
    const unsigned char *start, *end;
    uint32_t remaining;
    start = find_bytes(*bytes, *length, "%%BeginFont:");
    if (start == 0)
        return 1;
    remaining = *length - (uint32_t)(start - *bytes);
    end = find_bytes(start, remaining, "%%EndFont");
    if (end == 0)
        return 0;
    *bytes = start;
    *length = (uint32_t)(end - start);
    return 1;
}

void fe_type3_globals(const unsigned char *bytes, uint32_t length, FontEngineType3View *view)
{
    uint32_t position = 0u;
    int in_centers = 0;
    while (position < length && view->global_count < 512u) {
        PsValue name, value;
        uint32_t definition_offset = position;
        uint32_t next;
        if (!fe_type3_read_value(bytes, length, &position, &name))
            break;
        if (name.kind == FE_PS_NAME && name.executable && same(name.bytes, name.length, "Centers")) {
            PsValue next_token;
            next = position;
            if (fe_type3_read_value(bytes, length, &next, &next_token) &&
                same(next_token.bytes, next_token.length, "begin")) {
                in_centers = 1;
                position = next;
            }
        } else if (in_centers && name.kind == FE_PS_NAME && name.executable &&
                   same(name.bytes, name.length, "end"))
            in_centers = 0;
        if (name.kind != FE_PS_NAME || name.executable || name.length >= 128u)
            continue;
        next = position;
        if (!fe_type3_read_value(bytes, length, &next, &value))
            continue;
        if (value.kind == FE_PS_NUMBER) {
            PsValue def;
            if (!fe_type3_read_value(bytes, length, &next, &def) || !same(def.bytes, def.length, "def"))
                continue;
        } else if (same(value.bytes, value.length, "[")) {
            value.kind = FE_PS_ARRAY;
            value.number_count = 0u;
            for (;;) {
                PsValue item;
                if (!fe_type3_read_value(bytes, length, &next, &item))
                    break;
                if (same(item.bytes, item.length, "]"))
                    break;
                if (item.kind != FE_PS_NUMBER || value.number_count >= FE_PS_ARRAY_CAPACITY) {
                    value.number_count = 0u;
                    break;
                }
                value.numbers[value.number_count++] = item.number;
            }
            if (value.number_count == 0u)
                continue;
        } else
            continue;
        {
            PsVariable *entry = &view->globals[view->global_count++];
            memcpy(entry->name, name.bytes, name.length);
            entry->name_length = name.length;
            entry->definition_offset = definition_offset;
            entry->value = value;
            entry->in_centers = in_centers;
        }
        position = next;
    }
}

static void dictionary(PsValue *value, uint32_t id)
{
    memset(value, 0, sizeof(*value));
    value->kind = FE_PS_DICTIONARY;
    value->number = (double)id;
}

static int global_value(PsExecution *state, uint32_t i, PsValue *result)
{
    const PsValue *value = &state->font_view->globals[i].value;
    *result = *value;
    if (value->kind != FE_PS_ARRAY)
        return 1;
    if (state->global_array_refs[i] == 0u) {
        if (!fe_type3_array_create(state, value->numbers, value->number_count, result))
            return 0;
        state->global_array_refs[i] = result->array_ref;
    } else
        result->array_ref = state->global_array_refs[i];
    return 1;
}

static int encoding_value(PsExecution *state, PsValue *result)
{
    uint32_t code;
    if (state->encoding_array_ref != 0u) {
        memset(result, 0, sizeof(*result));
        result->kind = FE_PS_ARRAY;
        result->array_ref = state->encoding_array_ref;
        result->number_count = 256u;
        return 1;
    }
    if (!fe_type3_array_create(state, 0, 256u, result))
        return 0;
    for (code = 0u; code < 256u; ++code) {
        PsValue name;
        const unsigned char *bytes = state->font_view->encoding[code];
        size_t length = strlen((const char *)bytes);
        if (length == 0u) {
            bytes = (const unsigned char *)".notdef";
            length = 7u;
        }
        memset(&name, 0, sizeof(name));
        name.kind = FE_PS_NAME;
        name.length = (uint32_t)length;
        memcpy(name.bytes, bytes, length);
        if (!fe_type3_array_put(state, result, code, &name))
            return 0;
    }
    state->encoding_array_ref = result->array_ref;
    return 1;
}

int fe_type3_global(PsExecution *state, const PsValue *key, PsValue *result)
{
    uint32_t i;
    const FontEngineType3View *view = state->font_view;
    const PsProcedure *procedure = 0;
    if (view == 0 || key->kind != FE_PS_NAME)
        return 0;
    if (same(key->bytes, key->length, "StandardEncoding")) {
        uint32_t code;
        unsigned char (*encoding)[256] = (unsigned char (*)[256])malloc(256u * 256u);
        if (encoding == 0)
            return 0;
        fe_type3_standard_encoding(encoding);
        if (!fe_type3_array_create(state, 0, 256u, result)) {
            free(encoding);
            return 0;
        }
        for (code = 0u; code < 256u; ++code) {
            PsValue name;
            const unsigned char *bytes = encoding[code];
            size_t length = strlen((const char *)bytes);
            memset(&name, 0, sizeof(name));
            name.kind = FE_PS_NAME;
            if (length == 0u) {
                bytes = (const unsigned char *)".notdef";
                length = 7u;
            }
            memcpy(name.bytes, bytes, length);
            name.length = (uint32_t)length;
            if (!fe_type3_array_put(state, result, code, &name)) {
                free(encoding);
                return 0;
            }
        }
        free(encoding);
        return 1;
    }
    if (same(key->bytes, key->length, "CharProcs")) {
        dictionary(result, 2u);
        return 1;
    }
    if (same(key->bytes, key->length, "Centers")) {
        dictionary(result, 3u);
        return 1;
    }
    if (same(key->bytes, key->length, "Encoding"))
        return encoding_value(state, result);
    for (i = state->procedure_count; i != 0u;) {
        const PsProcedure *candidate = &state->procedures[--i];
        if (!candidate->charproc && candidate->name_length == key->length &&
            memcmp(candidate->name, key->bytes, key->length) == 0) {
            procedure = candidate;
            break;
        }
    }
    for (i = view->global_count; i != 0u;) {
        const PsVariable *entry = &view->globals[--i];
        if (!entry->in_centers && entry->name_length == key->length &&
            memcmp(entry->name, key->bytes, key->length) == 0 &&
            (procedure == 0 || entry->definition_offset > procedure->definition_offset)) {
            return global_value(state, i, result);
        }
    }
    if (procedure != 0) {
        memset(result, 0, sizeof(*result));
        result->kind = FE_PS_PROCEDURE;
        result->executable = 1;
        result->procedure = procedure->bytes;
        result->procedure_length = procedure->length;
        return 1;
    }
    return 0;
}

int fe_type3_lookup(PsExecution *state, const PsValue *dict, const PsValue *key, PsValue *result)
{
    uint32_t i;
    if (dict->kind != FE_PS_DICTIONARY)
        return 0;
    if (!fe_type3_readable(state, dict))
        return 0;
    if (dict->number >= 4.0)
        return fe_type3_dictionary_get(state, dict, key, result);
    if (key->kind != FE_PS_NAME)
        return 0;
    if (dict->number == 2.0) {
        for (i = 0u; i < state->procedure_count; ++i) {
            const PsProcedure *p = &state->procedures[i];
            if (p->charproc && p->name_length == key->length &&
                memcmp(p->name, key->bytes, key->length) == 0) {
                memset(result, 0, sizeof(*result));
                result->kind = FE_PS_PROCEDURE;
                result->executable = 1;
                result->procedure = p->bytes;
                result->procedure_length = p->length;
                return 1;
            }
        }
        return 0;
    }
    if (dict->number == 3.0 && state->font_view != 0) {
        const FontEngineType3View *view = state->font_view;
        for (i = view->global_count; i != 0u;) {
            const PsVariable *entry = &view->globals[--i];
            if (entry->in_centers && entry->value.kind == FE_PS_ARRAY && entry->name_length == key->length &&
                memcmp(entry->name, key->bytes, key->length) == 0) {
                return global_value(state, i, result);
            }
        }
        return 0;
    }
    return dict->number == 1.0 && fe_type3_global(state, key, result);
}

int fe_type3_build_glyph(const PsProcedure *procedures, uint32_t count, const unsigned char *name,
                          uint32_t length, PsExecution *state)
{
    uint32_t i;
    for (i = 0u; i < count; ++i) {
        const PsProcedure *p = &procedures[i];
        if (p->charproc || !same(p->name, p->name_length, "BuildGlyph"))
            continue;
        dictionary(&state->stack[0], 1u);
        memset(&state->stack[1], 0, sizeof(state->stack[1]));
        state->stack[1].kind = FE_PS_NAME;
        state->stack[1].length = length;
        memcpy(state->stack[1].bytes, name, length);
        state->stack_count = 2u;
        return fe_type3_execute(p->bytes, p->length, state, 0u);
    }
    return -1;
}

int fe_type3_build_char(const PsProcedure *procedures, uint32_t count, uint32_t code,
                         PsExecution *state)
{
    uint32_t i;
    for (i = 0u; i < count; ++i) {
        const PsProcedure *p = &procedures[i];
        if (p->charproc || !same(p->name, p->name_length, "BuildChar"))
            continue;
        dictionary(&state->stack[0], 1u);
        memset(&state->stack[1], 0, sizeof(state->stack[1]));
        state->stack[1].kind = FE_PS_NUMBER;
        state->stack[1].number = code;
        state->stack_count = 2u;
        return fe_type3_execute(p->bytes, p->length, state, 0u);
    }
    return -1;
}

int fe_type3_build_named_char(const PsProcedure *procedures, uint32_t count, const unsigned char *name,
                               uint32_t length, PsExecution *state)
{
    uint32_t code;
    if (state->font_view == 0)
        return 0;
    for (code = 0u; code < 256u; ++code) {
        const unsigned char *entry = state->font_view->encoding[code];
        size_t n = strlen((const char *)entry);
        if (n == 0u) {
            entry = (const unsigned char *)".notdef";
            n = 7u;
        }
        if (n == length && memcmp(entry, name, length) == 0)
            break;
    }
    if (code == 256u)
        return -1;
    return fe_type3_build_char(procedures, count, code, state);
}

static int push(PsExecution *state, const PsValue *value)
{
    if (state->stack_count >= 256u)
        return 0;
    state->stack[state->stack_count++] = *value;
    return 1;
}

int fe_type3_composite(const unsigned char *op, uint32_t length, PsExecution *state)
{
    PsValue a, b, result;
    uint32_t n = state->stack_count, i;
    if (same(op, length, "known") || same(op, length, "get")) {
        int found;
        if (n < 2u)
            return 0;
        b = state->stack[--state->stack_count];
        a = state->stack[--state->stack_count];
        found = fe_type3_lookup(state, &a, &b, &result);
        if (same(op, length, "get"))
            return found && push(state, &result);
        memset(&result, 0, sizeof(result));
        result.kind = FE_PS_BOOLEAN;
        result.number = found;
        return push(state, &result);
    }
    if (same(op, length, "[")) {
        memset(&result, 0, sizeof(result));
        result.kind = FE_PS_MARK;
        return push(state, &result);
    }
    if (same(op, length, "]")) {
        double numbers[256];
        int numeric = 1;
        uint32_t mark = n;
        while (mark != 0u && state->stack[mark - 1u].kind != FE_PS_MARK)
            --mark;
        if (mark == 0u)
            return 0;
        for (i = mark; i < n; ++i) {
            if (state->stack[i].kind != FE_PS_NUMBER) {
                numeric = 0;
                break;
            }
            numbers[i - mark] = state->stack[i].number;
        }
        if (!fe_type3_array_create(state, numeric ? numbers : 0, n - mark, &result))
            return 0;
        for (i = mark; i < n; ++i)
            if (!fe_type3_array_put(state, &result, i - mark, &state->stack[i]))
                return 0;
        state->stack_count = mark - 1u;
        return push(state, &result);
    }
    if (same(op, length, "length")) {
        double count;
        if (n == 0u)
            return 0;
        a = state->stack[--state->stack_count];
        if (!fe_type3_readable(state, &a))
            return 0;
        if (a.kind == FE_PS_ARRAY)
            count = a.number_count;
        else if (a.kind == FE_PS_STRING || a.kind == FE_PS_NAME)
            count = a.length;
        else
            return 0;
        memset(&result, 0, sizeof(result));
        result.kind = FE_PS_NUMBER;
        result.number = count;
        return push(state, &result);
    }
    return -1;
}

int fe_type3_buildglyph_advance(const unsigned char *bytes, uint32_t length, double *out_advance,
                                 double *out_advance_y)
{
    uint32_t position = 0u;
    while (position < length) {
        PsValue token;
        if (!fe_type3_read_value(bytes, length, &position, &token))
            return 0;
        if (token.kind == FE_PS_NAME && !token.executable && same(token.bytes, token.length, "BuildGlyph")) {
            const unsigned char *body;
            uint32_t body_length;
            uint32_t body_position = 0u;
            double recent[10];
            uint32_t number_count = 0u;
            if (!fe_type3_read_procedure(bytes, length, &position, &body, &body_length))
                return 0;
            while (body_position < body_length) {
                PsValue instruction;
                if (!fe_type3_read_value(body, body_length, &body_position, &instruction))
                    return 0;
                if (instruction.kind == FE_PS_NUMBER) {
                    if (number_count < 10u)
                        recent[number_count++] = instruction.number;
                    else {
                        memmove(recent, recent + 1, 9u * sizeof(recent[0]));
                        recent[9] = instruction.number;
                    }
                } else if (instruction.kind == FE_PS_NAME &&
                           ((number_count >= 6u &&
                             same(instruction.bytes, instruction.length, "setcachedevice")) ||
                            (number_count >= 10u &&
                             same(instruction.bytes, instruction.length, "setcachedevice2")))) {
                    uint32_t index =
                        number_count -
                        (same(instruction.bytes, instruction.length, "setcachedevice2") ? 10u : 6u);
                    *out_advance = recent[index];
                    *out_advance_y = recent[index + 1u];
                    return 1;
                } else if (instruction.kind == FE_PS_NAME && number_count >= 2u &&
                           same(instruction.bytes, instruction.length, "setcharwidth")) {
                    uint32_t index = number_count - 2u;
                    *out_advance = recent[index];
                    *out_advance_y = recent[index + 1u];
                    return 1;
                } else if (instruction.kind != FE_PS_PROCEDURE) {
                    number_count = 0u;
                }
            }
            return 0;
        }
    }
    return 0;
}
