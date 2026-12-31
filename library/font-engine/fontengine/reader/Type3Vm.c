#include "fontengine/reader/Type3FontInternal.h"

#include <stdlib.h>
#include <string.h>

/* PostScript local VM snapshots. Strings survive restore unchanged; objects
   allocated since the snapshot are reclaimed. See PLRM 3.7.3 and restore. */
#define VM_SAVE_LIMIT (128u * 1024u * 1024u)
#define VM_COPY_LIMIT (256u * 1024u * 1024u)
#define VM_SAVE_DEPTH 32u

struct PsVmSave {
    PsVmSave *previous;
    uint32_t serial, graphics_depth, array_count, array_elements, array_object_elements;
    uint32_t dictionary_count, dictionary_entry_count, string_count, string_bytes, bound_count;
    uint32_t encoding_array_ref;
    uint32_t global_array_refs[512];
    unsigned int virtual_dictionary_access[3];
    PsArray *arrays;
    PsDictionary *dictionaries;
    size_t bytes;
};

static void release_arrays(PsArray *arrays, uint32_t count)
{
    uint32_t i;
    for (i = 0u; i < count; ++i) {
        free(arrays[i].numbers);
        free(arrays[i].objects);
    }
    free(arrays);
}

static void release_dictionaries(PsDictionary *dictionaries, uint32_t count)
{
    uint32_t i;
    for (i = 0u; i < count; ++i) free(dictionaries[i].entries);
    free(dictionaries);
}

static void release_save(PsVmSave *save)
{
    if (save == 0) return;
    release_arrays(save->arrays, save->arrays != 0 ? save->array_count : 0u);
    release_dictionaries(save->dictionaries, save->dictionaries != 0 ? save->dictionary_count : 0u);
    free(save);
}

static void *copy_block(PsExecution *state, PsVmSave *save, const void *source,
                        size_t count, size_t size)
{
    size_t remaining = VM_SAVE_LIMIT - state->vm_save_bytes - save->bytes;
    void *copy;
    if (count == 0u || size == 0u || count > remaining / size) return 0;
    copy = malloc(count * size);
    if (copy == 0) return 0;
    if (source != 0) memcpy(copy, source, count * size);
    else memset(copy, 0, count * size);
    save->bytes += count * size;
    return copy;
}

int fe_type3_vm_save(PsExecution *state)
{
    PsVmSave *s;
    PsValue value;
    uint32_t i;
    if (state->stack_count >= 256u || state->vm_save_count >= VM_SAVE_DEPTH ||
        state->vm_save_serial == 0xffffffffu || state->vm_save_bytes > VM_SAVE_LIMIT - sizeof(*s)) return 0;
    s = (PsVmSave *)calloc(1u, sizeof(*s));
    if (s == 0) return 0;
    s->bytes = sizeof(*s);
    s->array_count = state->array_count;
    s->array_elements = state->array_elements;
    s->array_object_elements = state->array_object_elements;
    s->dictionary_count = state->dictionary_count;
    s->dictionary_entry_count = state->dictionary_entry_count;
    s->string_count = state->string_count;
    s->string_bytes = state->string_bytes;
    s->bound_count = state->bound_count;
    s->encoding_array_ref = state->encoding_array_ref;
    memcpy(s->global_array_refs, state->global_array_refs, sizeof(s->global_array_refs));
    memcpy(s->virtual_dictionary_access, state->virtual_dictionary_access, sizeof(s->virtual_dictionary_access));
    if (s->array_count != 0u) {
        s->arrays = (PsArray *)copy_block(state, s, 0, s->array_count, sizeof(*s->arrays));
        if (s->arrays == 0) goto fail;
        for (i = 0u; i < s->array_count; ++i) {
            PsArray *dst = &s->arrays[i], *src = &state->arrays[i];
            *dst = *src;
            dst->numbers = 0;
            dst->objects = 0;
            if (src->length != 0u) {
                dst->numbers = (double *)copy_block(state, s, src->numbers, src->length, sizeof(*dst->numbers));
                if (dst->numbers == 0) goto fail;
                if (src->objects != 0) {
                    dst->objects = (PsValue *)copy_block(state, s, src->objects, src->length, sizeof(*dst->objects));
                    if (dst->objects == 0) goto fail;
                }
            }
        }
    }
    if (s->dictionary_count != 0u) {
        s->dictionaries = (PsDictionary *)copy_block(state, s, 0, s->dictionary_count, sizeof(*s->dictionaries));
        if (s->dictionaries == 0) goto fail;
        for (i = 0u; i < s->dictionary_count; ++i) {
            PsDictionary *dst = &s->dictionaries[i], *src = &state->dictionaries[i];
            *dst = *src;
            dst->entries = 0;
            dst->capacity = src->count;
            if (src->count != 0u) {
                dst->entries = (PsDictionaryEntry *)copy_block(state, s, src->entries, src->count, sizeof(*dst->entries));
                if (dst->entries == 0) goto fail;
            }
        }
    }
    s->graphics_depth = state->graphics_count;
    if (s->bytes > VM_COPY_LIMIT - state->vm_copy_work || !fe_type3_graphics_save(state)) goto fail;
    s->serial = ++state->vm_save_serial;
    s->previous = state->vm_saves;
    state->vm_saves = s;
    ++state->vm_save_count;
    state->vm_save_bytes += s->bytes;
    state->vm_copy_work += s->bytes;
    memset(&value, 0, sizeof(value));
    value.kind = FE_PS_SAVE;
    value.number = s->serial;
    state->stack[state->stack_count++] = value;
    return 1;
fail:
    release_save(s);
    return 0;
}

static int newer(const PsValue *value, const PsVmSave *save)
{
    if (value->kind == FE_PS_ARRAY) return value->array_ref > save->array_count;
    if (value->kind == FE_PS_PROCEDURE && value->vm_generation >= save->serial) return 1;
    if (value->kind == FE_PS_STRING || value->kind == FE_PS_PROCEDURE)
        return value->string_ref > save->string_count;
    if (value->kind == FE_PS_DICTIONARY) return value->number >= (double)(4u + save->dictionary_count);
    if (value->kind == FE_PS_SAVE) return value->number > (double)save->serial;
    return 0;
}

int fe_type3_vm_restore(PsExecution *state)
{
    PsVmSave *s, *p;
    PsValue *operand;
    uint32_t i;
    if (state->stack_count == 0u) return 0;
    operand = &state->stack[state->stack_count - 1u];
    if (operand->kind != FE_PS_SAVE) return 0;
    for (s = state->vm_saves; s != 0 && (double)s->serial != operand->number; s = s->previous) {}
    if (s == 0 || state->graphics_count <= s->graphics_depth) return 0;
    for (i = 0u; i + 1u < state->stack_count; ++i) if (newer(&state->stack[i], s)) return 0;
    for (i = 0u; i < state->dictionary_depth; ++i)
        if (state->dictionary_stack[i] >= 4u + s->dictionary_count) return 0;
    for (i = 0u; i < state->execution_ref_count; ++i)
        if (state->execution_refs[i].array_ref > s->array_count ||
            state->execution_refs[i].string_ref > s->string_count ||
            state->execution_refs[i].vm_generation >= s->serial) return 0;
    --state->stack_count;
    while (state->graphics_count > s->graphics_depth)
        if (!fe_type3_graphics_restore(state)) return 0;
    release_arrays(state->arrays, state->array_count);
    release_dictionaries(state->dictionaries, state->dictionary_count);
    for (i = s->string_count; i < state->string_count; ++i) free(state->strings[i].bytes);
    state->string_count = s->string_count;
    state->string_bytes = s->string_bytes;
    state->arrays = s->arrays; s->arrays = 0;
    state->array_count = state->array_capacity = s->array_count;
    state->array_elements = s->array_elements;
    state->array_object_elements = s->array_object_elements;
    state->dictionaries = s->dictionaries; s->dictionaries = 0;
    state->dictionary_count = state->dictionary_capacity = s->dictionary_count;
    state->dictionary_entry_count = s->dictionary_entry_count;
    state->bound_count = s->bound_count;
    state->encoding_array_ref = s->encoding_array_ref;
    memcpy(state->global_array_refs, s->global_array_refs, sizeof(state->global_array_refs));
    memcpy(state->virtual_dictionary_access, s->virtual_dictionary_access, sizeof(state->virtual_dictionary_access));
    do {
        p = state->vm_saves;
        state->vm_saves = p->previous;
        state->vm_save_bytes -= p->bytes;
        --state->vm_save_count;
        i = p == s;
        release_save(p);
    } while (!i);
    return 1;
}

/* grestore cannot pop the graphics frame owned by an unmatched save. */
int fe_type3_vm_grestore(PsExecution *state)
{
    PsVmSave *s = state->vm_saves;
    PsSavedPath *path;
    FontEngineVectorCommand *copy = 0;
    if (s == 0 && state->graphics_count == 0u) return 1;
    if (s == 0 || state->graphics_count > s->graphics_depth + 1u)
        return fe_type3_graphics_restore(state);
    if (state->graphics_count != s->graphics_depth + 1u) return 0;
    path = &state->saved_paths[s->graphics_depth];
    if (path->count != 0u) {
        copy = (FontEngineVectorCommand *)malloc((size_t)path->count * sizeof(*copy));
        if (copy == 0) return 0;
        memcpy(copy, path->commands, (size_t)path->count * sizeof(*copy));
    }
    free(state->current_path);
    state->current_path = copy;
    state->current_path_count = state->current_path_capacity = path->count;
    state->state = state->graphics[s->graphics_depth];
    return 1;
}

int fe_type3_execution_pin(PsExecution *state, const PsValue *value)
{
    PsExecutionReference *ref;
    if (state->execution_ref_count >= 64u) return 0;
    ref = &state->execution_refs[state->execution_ref_count++];
    ref->array_ref = value->kind == FE_PS_ARRAY ? value->array_ref : 0u;
    ref->string_ref = value->kind == FE_PS_STRING || value->kind == FE_PS_PROCEDURE ? value->string_ref : 0u;
    ref->vm_generation = value->kind == FE_PS_PROCEDURE ? value->vm_generation : 0u;
    return 1;
}

uint32_t fe_type3_vm_generation(const PsExecution *state)
{
    return state->vm_saves != 0 ? state->vm_saves->serial : 0u;
}

void fe_type3_execution_unpin(PsExecution *state)
{
    if (state->execution_ref_count != 0u) --state->execution_ref_count;
}

void fe_type3_vm_clear(PsExecution *state)
{
    while (state->vm_saves != 0) {
        PsVmSave *s = state->vm_saves;
        state->vm_saves = s->previous;
        release_save(s);
    }
    state->vm_save_bytes = 0u;
    state->vm_save_count = 0u;
}

int fe_type3_execute_owned(const unsigned char *bytes, uint32_t length, PsExecution *state,
                            uint32_t depth, uint32_t string_ref, uint32_t generation, int procedure)
{
    uint32_t previous = state->source_string_ref, previous_generation = state->source_generation;
    int previous_procedure = state->source_is_procedure, result;
    state->source_string_ref = string_ref;
    state->source_generation = generation;
    state->source_is_procedure = procedure;
    result = fe_type3_execute_source(bytes, length, state, depth);
    state->source_string_ref = previous;
    state->source_generation = previous_generation;
    state->source_is_procedure = previous_procedure;
    return result;
}

int fe_type3_execute(const unsigned char *bytes, uint32_t length, PsExecution *state, uint32_t depth)
{
    /* Font source and CharProcs were parsed before glyph execution. */
    return state != 0 && fe_type3_execute_owned(bytes, length, state, depth, 0u, 0u, 1);
}
