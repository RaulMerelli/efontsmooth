#ifndef FONT_ENGINE_SOURCE_CACHE_H
#define FONT_ENGINE_SOURCE_CACHE_H

#include "fontengine/abi/FontEngineAbi.h"

#define FONT_ENGINE_MAX_SOURCE_BYTES (64u * 1024u * 1024u)

typedef struct FontEngineSourceBlob {
    uint32_t reference_count;
    uint32_t byte_count;
    unsigned char *bytes;
} FontEngineSourceBlob;

typedef struct FontEngineSourceBytesEntry {
    uint64_t source_identity;
    FontEngineSourceBlob *blob;
} FontEngineSourceBytesEntry;

typedef struct FontEngineResolveSourceHandoff {
    uint64_t source_identity;
    uint64_t catalog_generation;
    unsigned char *bytes;
    uint32_t byte_count;
} FontEngineResolveSourceHandoff;

FontEngineStatus font_engine_core_read_related_source(FontEngine *engine, uint64_t identity,
                                                             const uint16_t *relative_path,
                                                             uint32_t path_length, unsigned char **out_bytes,
                                                             uint32_t *out_byte_count);
FontEngineStatus font_engine_core_read_resolved_source(FontEngine *engine, uint64_t identity,
                                                              unsigned char **out_bytes,
                                                              uint32_t *out_byte_count,
                                                              FontEngineSourceBlob **out_blob);
/* On success the cache and caller each retain a reference to the same bytes.
   On failure the caller retains sole ownership of its original allocation. */
FontEngineSourceBlob *font_engine_core_share_source_bytes(FontEngine *engine, uint64_t identity,
                                                          unsigned char *bytes, uint32_t byte_count);
void font_engine_core_release_source_blob(FontEngineSourceBlob *blob);
void font_engine_core_release_font_source_bytes(FontEngineFont *font);
void font_engine_core_clear_source_bytes(FontEngine *engine);
FontEngineResolveSourceHandoff *font_engine_core_begin_resolve_source_handoff(
    FontEngine *engine, FontEngineResolveSourceHandoff *handoff);
void font_engine_core_end_resolve_source_handoff(
    FontEngine *engine, FontEngineResolveSourceHandoff *handoff,
    FontEngineResolveSourceHandoff *previous);
void font_engine_core_clear_resolve_source_handoff(
    FontEngineResolveSourceHandoff *handoff);
int font_engine_core_offer_resolve_source_handoff(
    FontEngine *engine, uint64_t identity, uint64_t generation,
    unsigned char *bytes, uint32_t byte_count);

#endif
