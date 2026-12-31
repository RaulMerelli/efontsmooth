#ifndef FONT_ENGINE_HOST_ABI_H
#define FONT_ENGINE_HOST_ABI_H

#include "fontengine/abi/FontEngineTypes.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FONT_ENGINE_HOST_ABI_VERSION 3u

typedef struct FontEngineHostSource {
    /* Opaque nonzero host identifier, stable until catalog_generation changes. */
    uint64_t identity;
    uint32_t flags;
} FontEngineHostSource;

typedef struct FontEngineHostAbi {
    uint32_t struct_size;
    uint32_t version;
    /* Set struct_size/version; the table, context, and callbacks outlive the engine. */
    /* Calls are synchronous; host callbacks may not retain engine-provided buffers. */
    void *context;
    /* Optional as a pair when family_source_count/family_source_at are set. */
    FontEngineStatus (*source_count)(void *context, uint32_t *out_count);
    FontEngineStatus (*source_at)(void *context, uint32_t index, FontEngineHostSource *out_source);
    /* Null buffer and zero capacity query required bytes. Otherwise copies the whole source. */
    /* On BUFFER_TOO_SMALL, out_required reports the current complete byte count. */
    /* Source bytes need remain stable only during each callback; the engine copies them. */
    FontEngineStatus (*read_source)(void *context, uint64_t identity, unsigned char *buffer,
                                       uint32_t capacity, uint32_t *out_required);
    /* Monotonic generation; change it when sources or their bytes change. */
    uint64_t (*catalog_generation)(void *context);
    /* Returns the concrete catalog family for a generic request. NONE asks for
     * the host's default generic family. UTF-16 output excludes a terminator. */
    /* Null buffer and zero capacity query required code units. */
    FontEngineStatus (*generic_family)(void *context, FontEngineFallbackClass fallback_class,
                                          uint16_t *buffer, uint32_t capacity, uint32_t *out_required);
    /* Optional catalog index. It may replace source_count/source_at. Results
     * are candidates; the engine parses them and verifies family names. */
    FontEngineStatus (*family_source_count)(void *context, const uint16_t *family, uint32_t family_length,
                                               uint32_t *out_count);
    FontEngineStatus (*family_source_at)(void *context, const uint16_t *family, uint32_t family_length,
                                            uint32_t index, FontEngineHostSource *out_source);
    /* Optional fallback families, ordered by host preference. script_tag zero
     * requests general symbol/common-script fallback candidates. */
    FontEngineStatus (*script_fallback_family_count)(void *context, uint32_t script_tag,
                                                        uint32_t *out_count);
    /* Null buffer and zero capacity query required UTF-16 code units. */
    FontEngineStatus (*script_fallback_family_at)(void *context, uint32_t script_tag, uint32_t index,
                                                     uint16_t *buffer, uint32_t capacity,
                                                     uint32_t *out_required);
    /* Optional related-resource access for font collections, such as glyph files. */
    /* relative_path is UTF-16, relative to the source identity, with no dot segments. */
    /* The usual null/zero query and BUFFER_TOO_SMALL rules apply. */
    FontEngineStatus (*read_related_source)(void *context, uint64_t identity,
                                               const uint16_t *relative_path, uint32_t path_length,
                                               unsigned char *buffer, uint32_t capacity,
                                               uint32_t *out_required);
    /* Optional companion file with the same base name and the given suffix (e.g. .afm).
       Suffix is UTF-16, includes the dot, and cannot contain path separators. */
    FontEngineStatus (*read_sibling_source)(void *context, uint64_t identity,
                                              const uint16_t *suffix, uint32_t suffix_length,
                                              unsigned char *buffer, uint32_t capacity,
                                              uint32_t *out_required);
} FontEngineHostAbi;

enum {
    /* The source belongs to the OS font catalog. */
    FONT_ENGINE_HOST_SOURCE_SYSTEM = 1u,
    /* read_source returns a container for fontengine to inspect. */
    FONT_ENGINE_HOST_SOURCE_CONTAINER = 2u,
    /* The source is application-provided, such as an embedded document font. */
    FONT_ENGINE_HOST_SOURCE_APPLICATION = 4u,
    /* family_source_at returned this application source for a registered CSS family alias. */
    FONT_ENGINE_HOST_SOURCE_FAMILY_ALIAS = 8u
};

#ifdef __cplusplus
}
#endif

#endif
