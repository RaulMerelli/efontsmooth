#include "fontengine/reader/Type3FontInternal.h"

#include <stdlib.h>
#include <string.h>

/* Names handled by the Type 3 operator dispatcher. Boolean constants are
   values rather than operators and must remain dynamically resolved. */
int fe_type3_builtin(const PsValue *name, PsValue *result)
{
    static const char *const operators[] = {"<<",
                                            ">>",
                                            "[",
                                            "]",
                                            "abs",
                                            "ashow",
                                            "awidthshow",
                                            "add",
                                            "aload",
                                            "and",
                                            "arc",
                                            "arct",
                                            "arcto",
                                            "arcn",
                                            "array",
                                            "astore",
                                            "atan",
                                            "begin",
                                            "bind",
                                            "bitshift",
                                            "ceiling",
                                            "clear",
                                            "cleartomark",
                                            "clip",
                                            "closepath",
                                            "concat",
                                            "concatmatrix",
                                            "copy",
                                            "cos",
                                            "count",
                                            "counttomark",
                                            "cp",
                                            "currentdash",
                                            "currentblackgeneration",
                                            "currentcolor",
                                            "currentcolorspace",
                                            "currentflat",
                                            "currentfont",
                                            "currentgray",
                                            "currenthsbcolor",
                                            "currentrgbcolor",
                                            "currentundercolorremoval",
                                            "currentcmykcolor",
                                            "currentdict",
                                            "currentmatrix",
                                            "currentpoint",
                                            "curveto",
                                            "cvi",
                                            "cvlit",
                                            "cvn",
                                            "cvr",
                                            "cvrs",
                                            "cvs",
                                            "cvx",
                                            "d0",
                                            "d1",
                                            "def",
                                            "definefont",
                                            "dict",
                                            "div",
                                            "dtransform",
                                            "dup",
                                            "end",
                                            "eoclip",
                                            "eofill",
                                            "eq",
                                            "exit",
                                            "exch",
                                            "exec",
                                            "executeonly",
                                            "exp",
                                            "fill",
                                            "flattenpath",
                                            "findfont",
                                            "floor",
                                            "for",
                                            "forall",
                                            "ge",
                                            "get",
                                            "getinterval",
                                            "grestore",
                                            "gsave",
                                            "gt",
                                            "identmatrix",
                                            "idiv",
                                            "idtransform",
                                            "if",
                                            "ifelse",
                                            "imagemask",
                                            "image",
                                            "colorimage",
                                            "index",
                                            "initclip",
                                            "invertmatrix",
                                            "itransform",
                                            "known",
                                            "le",
                                            "length",
                                            "lineto",
                                            "ln",
                                            "loop",
                                            "load",
                                            "log",
                                            "lt",
                                            "mark",
                                            "matrix",
                                            "makefont",
                                            "mod",
                                            "moveto",
                                            "mt",
                                            "mul",
                                            "ne",
                                            "neg",
                                            "newpath",
                                            "noaccess",
                                            "not",
                                            "or",
                                            "pathbbox",
                                            "pathforall",
                                            "pop",
                                            "put",
                                            "putinterval",
                                            "rcheck",
                                            "rcurveto",
                                            "readonly",
                                            "rectclip",
                                            "rectfill",
                                            "rectstroke",
                                            "repeat",
                                            "restore",
                                            "reversepath",
                                            "rlineto",
                                            "rmoveto",
                                            "roll",
                                            "rotate",
                                            "round",
                                            "save",
                                            "scale",
                                            "scalefont",
                                            "selectfont",
                                            "setblackgeneration",
                                            "setcachedevice",
                                            "setcachedevice2",
                                            "setcolor",
                                            "setcolorspace",
                                            "setcharwidth",
                                            "setcmykcolor",
                                            "setdash",
                                            "setfont",
                                            "setflat",
                                            "setgray",
                                            "sethsbcolor",
                                            "setlinecap",
                                            "setlinejoin",
                                            "setlinewidth",
                                            "setmatrix",
                                            "setmiterlimit",
                                            "setrgbcolor",
                                            "setundercolorremoval",
                                            "shfill",
                                            "show",
                                            "sin",
                                            "sqrt",
                                            "store",
                                            "string",
                                            "stringwidth",
                                            "stroke",
                                            "stop",
                                            "stopped",
                                            "sub",
                                            "transform",
                                            "translate",
                                            "truncate",
                                            "type",
                                            "wcheck",
                                            "widthshow",
                                            "where",
                                            "xcheck",
                                            "xor",
                                            "xshow",
                                            "xyshow",
                                            "yshow"};
    uint32_t i;
    if (name->kind != FE_PS_NAME)
        return 0;
    for (i = 0u; i < sizeof(operators) / sizeof(operators[0]); ++i) {
        size_t n = strlen(operators[i]);
        if (n == name->length && memcmp(name->bytes, operators[i], n) == 0) {
            *result = *name;
            result->kind = FE_PS_OPERATOR;
            result->executable = 1;
            return 1;
        }
    }
    return 0;
}

int fe_type3_bound_procedure(PsExecution *state, PsValue *value)
{
    uint32_t i;
    if (value->kind != FE_PS_PROCEDURE)
        return 0;
    for (i = 0u; i < state->bound_count; ++i) {
        const PsBoundProcedure *b = &state->bound_procedures[i];
        if (b->bytes == value->procedure && b->length == value->procedure_length) {
            unsigned int access = value->access;
            memset(value, 0, sizeof(*value));
            value->kind = FE_PS_ARRAY;
            value->array_ref = b->array_ref;
            value->number_count = b->count;
            value->executable = 1;
            value->access = access;
            return 1;
        }
    }
    return 0;
}

static int materialize(PsExecution *state, PsValue *value)
{
    PsValue *items = 0, item, array;
    PsBoundProcedure *entries, *entry;
    uint32_t position = 0u, count = 0u, capacity = 0u, i;
    const unsigned char *bytes = value->procedure;
    uint32_t length = value->procedure_length;
    if (fe_type3_bound_procedure(state, value))
        return 1;
    while (position < length) {
        fe_type3_skip_space(bytes, length, &position);
        if (position == length)
            break;
        if (count == 4096u || !fe_type3_read_execution_value(bytes, length, &position, state, &item))
            goto fail;
        if (count == capacity) {
            uint32_t next = capacity == 0u ? 8u : capacity * 2u;
            PsValue *p = (PsValue *)realloc(items, (size_t)next * sizeof(*p));
            if (p == 0)
                goto fail;
            items = p;
            capacity = next;
        }
        items[count++] = item;
    }
    if (state->bound_count >= 4096u || !fe_type3_array_create(state, 0, count, &array))
        goto fail;
    if (state->bound_count == state->bound_capacity) {
        uint32_t next = state->bound_capacity == 0u ? 8u : state->bound_capacity * 2u;
        entries = (PsBoundProcedure *)realloc(state->bound_procedures, (size_t)next * sizeof(*entries));
        if (entries == 0)
            goto fail;
        state->bound_procedures = entries;
        state->bound_capacity = next;
    }
    entry = &state->bound_procedures[state->bound_count++];
    entry->bytes = bytes;
    entry->length = length;
    entry->array_ref = array.array_ref;
    entry->count = count;
    for (i = 0u; i < count; ++i)
        if (!fe_type3_array_put(state, &array, i, &items[i]))
            goto fail;
    free(items);
    array.executable = 1;
    *value = array;
    return 1;
fail:
    free(items);
    return 0;
}

static int bind_array(PsExecution *state, PsValue *value, uint32_t depth, uint32_t *seen)
{
    uint32_t i;
    if (depth >= 32u || !value->executable)
        return depth < 32u;
    if (!fe_type3_writable(state, value))
        return 1;
    if (value->kind == FE_PS_PROCEDURE && !materialize(state, value))
        return 0;
    if (value->kind != FE_PS_ARRAY)
        return 0;
    for (i = 0u; i < depth; ++i)
        if (seen[i] == value->array_ref)
            return 1;
    seen[depth] = value->array_ref;
    for (i = 0u; i < value->number_count; ++i) {
        PsValue item, replacement, found;
        uint32_t p;
        if (++state->operations > 2000000u || !fe_type3_array_get(state, value, i, &item))
            return 0;
        if (!item.executable)
            continue;
        if (item.kind == FE_PS_NAME) {
            if (fe_type3_dictionary_local(state, &item, &found) || fe_type3_global(state, &item, &found)) {
                if (found.kind != FE_PS_OPERATOR)
                    continue;
                item = found;
                if (!fe_type3_array_put(state, value, i, &item))
                    return 0;
                continue;
            }
            for (p = 0u; p < state->procedure_count; ++p) {
                const PsProcedure *proc = &state->procedures[p];
                if (!proc->charproc && proc->name_length == item.length &&
                    memcmp(proc->name, item.bytes, item.length) == 0)
                    break;
            }
            if (p != state->procedure_count || !fe_type3_builtin(&item, &replacement))
                continue;
            item = replacement;
        } else if (item.kind == FE_PS_PROCEDURE || item.kind == FE_PS_ARRAY) {
            if (!fe_type3_writable(state, &item))
                continue;
            if (!bind_array(state, &item, depth + 1u, seen))
                return 0;
            item.access = 1u;
        } else
            continue;
        if (!fe_type3_array_put(state, value, i, &item))
            return 0;
    }
    return 1;
}

int fe_type3_bind(PsExecution *state, PsValue *value)
{
    uint32_t seen[32];
    if (!fe_type3_is_procedure(value))
        return 0;
    return bind_array(state, value, 0u, seen);
}
