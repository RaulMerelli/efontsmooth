#include "fontengine/core/FontEngineInternal.h"

#include <stdlib.h>
#include <string.h>

#define FONT_ENGINE_SOURCE_CACHE_LIMIT (64u * 1024u * 1024u)

#ifdef FONT_ENGINE_TEST_FAULT_INJECTION
static uint32_t g_face_table_realloc_failures;
static uint32_t g_face_table_realloc_attempts;

__declspec(dllexport) void font_engine_test_face_table_realloc_failures(uint32_t failures)
{
    g_face_table_realloc_failures = failures;
    g_face_table_realloc_attempts = 0u;
}

__declspec(dllexport) uint32_t font_engine_test_face_table_realloc_attempts(void)
{
    return g_face_table_realloc_attempts;
}

__declspec(dllexport) int font_engine_test_set_source_blob_refcount(
    FontEngine *engine, uint64_t identity, uint32_t reference_count,
    uint32_t *out_previous)
{
    uint32_t index;

    if (engine == 0 || identity == 0u || out_previous == 0)
        return 0;
    for (index = 0u; index < engine->source_bytes_size; ++index) {
        FontEngineSourceBlob *blob;
        if (engine->source_bytes[index].source_identity != identity)
            continue;
        blob = engine->source_bytes[index].blob;
        *out_previous = blob->reference_count;
        blob->reference_count = reference_count;
        return 1;
    }
    return 0;
}

void *font_engine_test_face_table_realloc(void *memory, size_t size)
{
    ++g_face_table_realloc_attempts;
    if (g_face_table_realloc_failures != 0u) {
        --g_face_table_realloc_failures;
        return 0;
    }
    return realloc(memory, size);
}
#endif

FontEngineResolveSourceHandoff *font_engine_core_begin_resolve_source_handoff(
    FontEngine *engine, FontEngineResolveSourceHandoff *handoff)
{
    FontEngineResolveSourceHandoff *previous;

    memset(handoff, 0, sizeof(*handoff));
    previous = engine->resolve_source_handoff;
    engine->resolve_source_handoff = handoff;
    return previous;
}

void font_engine_core_clear_resolve_source_handoff(FontEngineResolveSourceHandoff *handoff)
{
    if (handoff == 0)
        return;
    free(handoff->bytes);
    memset(handoff, 0, sizeof(*handoff));
}

int font_engine_core_offer_resolve_source_handoff(
    FontEngine *engine, uint64_t identity, uint64_t generation,
    unsigned char *bytes, uint32_t byte_count)
{
    FontEngineResolveSourceHandoff *handoff = engine->resolve_source_handoff;

    if (handoff == 0 || handoff->bytes != 0 || bytes == 0)
        return 0;
    handoff->source_identity = identity;
    handoff->catalog_generation = generation;
    handoff->bytes = bytes;
    handoff->byte_count = byte_count;
    return 1;
}

void font_engine_core_end_resolve_source_handoff(
    FontEngine *engine, FontEngineResolveSourceHandoff *handoff,
    FontEngineResolveSourceHandoff *previous)
{
    font_engine_core_clear_resolve_source_handoff(handoff);
    if (engine->resolve_source_handoff == handoff)
        engine->resolve_source_handoff = previous;
}

void font_engine_core_release_source_blob(FontEngineSourceBlob *blob)
{
    if (blob == 0)
        return;
    if (blob->reference_count > 1u) {
        --blob->reference_count;
        return;
    }
    free(blob->bytes);
    free(blob);
}

void font_engine_core_release_font_source_bytes(FontEngineFont *font)
{
    if (font == 0)
        return;
    if (font->source_blob != 0)
        font_engine_core_release_source_blob(font->source_blob);
    else
        free(font->source_bytes);
    font->source_blob = 0;
    font->source_bytes = 0;
    font->source_byte_count = 0u;
}

void font_engine_core_clear_source_bytes(FontEngine *engine)
{
    uint32_t index;

    if (engine == 0)
        return;
    for (index = 0u; index < engine->source_bytes_size; ++index)
        font_engine_core_release_source_blob(engine->source_bytes[index].blob);
    free(engine->source_bytes);
    engine->source_bytes = 0;
    engine->source_bytes_size = 0u;
    engine->source_bytes_capacity = 0u;
    engine->source_bytes_total = 0u;
}

FontEngineSourceBlob *font_engine_core_share_source_bytes(FontEngine *engine, uint64_t identity,
                                                          unsigned char *bytes, uint32_t byte_count)
{
    uint32_t index;
    if (engine == 0 || bytes == 0 || identity == 0u)
        return 0;
    for (index = 0u; index < engine->source_bytes_size; ++index)
        if (engine->source_bytes[index].source_identity == identity)
            return 0;
    if (byte_count == 0u || byte_count > FONT_ENGINE_SOURCE_CACHE_LIMIT - engine->source_bytes_total)
        return 0;
    if (engine->source_bytes_size == engine->source_bytes_capacity) {
        uint32_t capacity = engine->source_bytes_capacity == 0u ? 4u : engine->source_bytes_capacity * 2u;
        FontEngineSourceBytesEntry *entries;
        if (capacity < engine->source_bytes_capacity ||
            capacity > (uint32_t)(((size_t)-1) / sizeof(FontEngineSourceBytesEntry)))
            return 0;
        entries = (FontEngineSourceBytesEntry *)realloc(
            engine->source_bytes, (size_t)capacity * sizeof(FontEngineSourceBytesEntry));
        if (entries == 0)
            return 0;
        engine->source_bytes = entries;
        engine->source_bytes_capacity = capacity;
    }
    {
        FontEngineSourceBlob *blob = (FontEngineSourceBlob *)malloc(sizeof(*blob));
        if (blob == 0)
            return 0;
        blob->reference_count = 2u;
        blob->byte_count = byte_count;
        blob->bytes = bytes;
        engine->source_bytes[engine->source_bytes_size].source_identity = identity;
        engine->source_bytes[engine->source_bytes_size].blob = blob;
        ++engine->source_bytes_size;
        engine->source_bytes_total += byte_count;
        return blob;
    }
}

FontEngineStatus font_engine_core_read_resolved_source(FontEngine *engine, uint64_t identity,
                                                              unsigned char **out_bytes,
                                                              uint32_t *out_byte_count,
                                                              FontEngineSourceBlob **out_blob)
{
    uint32_t index;
    FontEngineStatus status;

    if (engine == 0 || identity == 0u || out_bytes == 0 || out_byte_count == 0 || out_blob == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_bytes = 0;
    *out_byte_count = 0u;
    *out_blob = 0;
    for (index = 0u; index < engine->source_bytes_size; ++index) {
        FontEngineSourceBlob *blob;
        if (engine->source_bytes[index].source_identity != identity)
            continue;
        blob = engine->source_bytes[index].blob;
        if (blob->reference_count != (uint32_t)-1) {
            font_engine_core_clear_resolve_source_handoff(engine->resolve_source_handoff);
            ++blob->reference_count;
            *out_blob = blob;
            *out_bytes = blob->bytes;
            *out_byte_count = blob->byte_count;
            return FONT_ENGINE_OK;
        }
        *out_bytes = (unsigned char *)malloc(blob->byte_count);
        font_engine_core_clear_resolve_source_handoff(engine->resolve_source_handoff);
        if (*out_bytes == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        memcpy(*out_bytes, blob->bytes, blob->byte_count);
        *out_byte_count = blob->byte_count;
        return FONT_ENGINE_OK;
    }

    if (engine->resolve_source_handoff != 0 && engine->resolve_source_handoff->bytes != 0 &&
        engine->resolve_source_handoff->source_identity == identity &&
        engine->resolve_source_handoff->catalog_generation == engine->catalog_generation) {
        *out_bytes = engine->resolve_source_handoff->bytes;
        *out_byte_count = engine->resolve_source_handoff->byte_count;
        engine->resolve_source_handoff->bytes = 0;
        font_engine_core_clear_resolve_source_handoff(engine->resolve_source_handoff);
        status = FONT_ENGINE_OK;
    } else {
        font_engine_core_clear_resolve_source_handoff(engine->resolve_source_handoff);
        status = font_engine_core_read_source(engine, identity, out_bytes, out_byte_count);
    }
    if (status != FONT_ENGINE_OK)
        return status;
    *out_blob = font_engine_core_share_source_bytes(engine, identity, *out_bytes, *out_byte_count);
    return FONT_ENGINE_OK;
}
