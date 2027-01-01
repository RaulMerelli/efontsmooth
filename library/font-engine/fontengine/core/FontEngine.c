#include "fontengine/abi/FontEngineAbi.h"
#include "fontengine/abi/FontEngineReaderAbi.h"
#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineWoff.h"
#include "fontengine/core/FontEngineMacContainer.h"
#include "fontengine/core/FontEngineEotInternal.h"
#include "fontengine/core/FontEngineAmigaAnimFont.h"
#include "fontengine/core/FontEngineRasterize.h"
#include "fontengine/core/FontEngineSfntMacBitmap.h"
#include "fontengine/core/FontEngineGrapheme.h"
#include "fontengine/core/FontEngineFallback.h"
#include "fontengine/core/FontEngineWindowsFonSource.h"
#include "fontengine/reader/Woff2Reader.h"

#include <stdlib.h>
#include <stddef.h>
#include <string.h>

#ifdef FONT_ENGINE_TEST_FAULT_INJECTION
void *font_engine_test_face_table_realloc(void *memory, size_t size);
#define face_table_realloc font_engine_test_face_table_realloc
#else
#define face_table_realloc realloc
#endif

FontEngineStatus font_engine_core_read_source(FontEngine *engine, uint64_t identity,
                                                     unsigned char **out_bytes, uint32_t *out_byte_count)
{
    uint32_t required = 0;
    uint32_t actual = 0;
    uint32_t attempt;
    unsigned char *bytes;
    FontEngineStatus status;

    status = engine->host.read_source(engine->host.context, identity, 0, 0, &required);
    if ((status != FONT_ENGINE_OK && status != FONT_ENGINE_BUFFER_TOO_SMALL) || required == 0)
        return status == FONT_ENGINE_OK || status == FONT_ENGINE_BUFFER_TOO_SMALL
                   ? FONT_ENGINE_INVALID_FONT
                   : status;
    if (required > FONT_ENGINE_MAX_SOURCE_BYTES)
        return FONT_ENGINE_UNSUPPORTED;

    bytes = (unsigned char *)malloc(required);
    if (bytes == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;

    for (attempt = 0; attempt < 4; ++attempt) {
        actual = 0;
        status = engine->host.read_source(engine->host.context, identity, bytes, required, &actual);
        if (status == FONT_ENGINE_OK && actual != 0 && actual <= required) {
            *out_bytes = bytes;
            *out_byte_count = actual;
            return FONT_ENGINE_OK;
        }
        if (status != FONT_ENGINE_BUFFER_TOO_SMALL || actual <= required ||
            actual > FONT_ENGINE_MAX_SOURCE_BYTES)
            break;
        {
            unsigned char *larger = (unsigned char *)realloc(bytes, actual);
            if (larger == 0) {
                free(bytes);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
            bytes = larger;
            required = actual;
        }
    }
    free(bytes);
    if (status == FONT_ENGINE_OK || status == FONT_ENGINE_BUFFER_TOO_SMALL)
        return FONT_ENGINE_INVALID_FONT;
    return status;
}

static int valid_related_path(const uint16_t *path, uint32_t length)
{
    uint32_t index, segment_start;

    if (path == 0 || length == 0u || length > 32768u || path[0] == '/' || path[0] == '\\')
        return 0;
    segment_start = 0u;
    for (index = 0u; index <= length; ++index) {
        const uint16_t value = index < length ? path[index] : '/';
        if (value == 0u || value == ':')
            return 0;
        if (value == '/' || value == '\\') {
            const uint32_t segment_length = index - segment_start;
            if (segment_length == 0u || (segment_length == 1u && path[segment_start] == '.') ||
                (segment_length == 2u && path[segment_start] == '.' && path[segment_start + 1u] == '.'))
                return 0;
            segment_start = index + 1u;
        }
    }
    return 1;
}

FontEngineStatus font_engine_core_read_related_source(FontEngine *engine, uint64_t identity,
                                                             const uint16_t *relative_path,
                                                             uint32_t path_length, unsigned char **out_bytes,
                                                             uint32_t *out_byte_count)
{
    uint32_t required = 0u, actual = 0u, attempt;
    unsigned char *bytes;
    FontEngineStatus status;

    if (engine == 0 || identity == 0u || out_bytes == 0 || out_byte_count == 0 ||
        !valid_related_path(relative_path, path_length))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_bytes = 0;
    *out_byte_count = 0u;
    if (engine->host.struct_size < (uint32_t)offsetof(FontEngineHostAbi, read_sibling_source) ||
        engine->host.read_related_source == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = engine->host.read_related_source(engine->host.context, identity, relative_path, path_length, 0,
                                              0u, &required);
    if ((status != FONT_ENGINE_OK && status != FONT_ENGINE_BUFFER_TOO_SMALL) || required == 0u)
        return status == FONT_ENGINE_OK || status == FONT_ENGINE_BUFFER_TOO_SMALL
                   ? FONT_ENGINE_INVALID_FONT
                   : status;
    if (required > FONT_ENGINE_MAX_SOURCE_BYTES)
        return FONT_ENGINE_UNSUPPORTED;
    bytes = (unsigned char *)malloc(required);
    if (bytes == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (attempt = 0u; attempt < 4u; ++attempt) {
        actual = 0u;
        status = engine->host.read_related_source(engine->host.context, identity, relative_path, path_length,
                                                  bytes, required, &actual);
        if (status == FONT_ENGINE_OK && actual != 0u && actual <= required) {
            *out_bytes = bytes;
            *out_byte_count = actual;
            return FONT_ENGINE_OK;
        }
        if (status != FONT_ENGINE_BUFFER_TOO_SMALL || actual <= required ||
            actual > FONT_ENGINE_MAX_SOURCE_BYTES)
            break;
        {
            unsigned char *larger = (unsigned char *)realloc(bytes, actual);
            if (larger == 0) {
                free(bytes);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
            bytes = larger;
            required = actual;
        }
    }
    free(bytes);
    return status == FONT_ENGINE_OK || status == FONT_ENGINE_BUFFER_TOO_SMALL
               ? FONT_ENGINE_INVALID_FONT
               : status;
}

static void free_cached_faces(FontEngineCachedFace *faces, uint32_t count)
{
    uint32_t index;
    for (index = 0u; index < count; ++index) {
        font_engine_clear_face_properties(&faces[index]);
        free(faces[index].eot_root_string);
        free(faces[index].svg_sizes);
    }
    free(faces);
}

static void clear_catalog_eot(FontEngine *engine)
{
    if (engine->catalog_eot_view != 0) {
        font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION)->specialized.eot.close(engine->catalog_eot_view);
        engine->catalog_eot_view = 0;
    }
}

static void clear_face_count_cache(FontEngine *engine)
{
    uint32_t index;

    font_engine_core_clear_resolve_source_handoff(engine->resolve_source_handoff);
    clear_catalog_eot(engine);
    font_engine_core_clear_source_bytes(engine);
    for (index = 0u; index < engine->face_count_size; ++index)
        free_cached_faces(engine->face_counts[index].faces, engine->face_counts[index].face_count);
    engine->face_count_size = 0u;
}

static FontEngineStatus source_face_count(FontEngine *engine, uint64_t identity,
                                          const unsigned char *sfnt, uint32_t sfnt_size, const FontEngineEotView *eot,
                                          uint32_t *out_count)
{
    uint64_t generation;
    uint32_t index;
    uint32_t count;
    uint32_t capacity;
    uint32_t byte_count;
    unsigned char *bytes;
    FontEngineCachedFace *faces;
    FontEngineCachedFace bitmap_face;
    FontEngineFaceCountEntry *entries;
    const FontEngineReaderAbi *reader;
    FontEngineStatus status;

    if (engine == 0 || identity == 0 || out_count == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    generation = engine->host.catalog_generation(engine->host.context);
    if (generation != engine->catalog_generation) {
        clear_face_count_cache(engine);
        engine->catalog_generation = generation;
    }
    for (index = 0; index < engine->face_count_size; ++index) {
        if (engine->face_counts[index].source_identity == identity) {
            *out_count = engine->face_counts[index].face_count;
            return FONT_ENGINE_OK;
        }
    }

    font_engine_core_clear_resolve_source_handoff(engine->resolve_source_handoff);
    bytes = 0;
    byte_count = 0;
    faces = 0;
    if (eot != 0) {
        reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
        status = font_engine_eot_view_faces(eot, reader, &count, &faces);
        goto catalog_ready;
    }
    if (sfnt != 0) {
        status = font_engine_count_sfnt_faces(sfnt, sfnt_size, &count, &faces);
        goto catalog_ready;
    }
    status = font_engine_core_read_source(engine, identity, &bytes, &byte_count);
    if (status != FONT_ENGINE_OK)
        return status;
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    if (reader == 0) {
        free(bytes);
        return FONT_ENGINE_UNSUPPORTED;
    }
    if (byte_count >= 7u && memcmp(bytes, "Cloanto", 7u) == 0) {
        status = font_engine_amiga_animfont_source_face(engine, identity, bytes, byte_count, reader,
                                                            &bitmap_face);
    } else if (byte_count >= 2u && bytes[0] == 0u && bytes[1] >= 1u && bytes[1] <= 3u) {
        status = font_engine_bitmap_source_info(bytes, byte_count, reader, &bitmap_face);
        if (status != FONT_ENGINE_OK && status != FONT_ENGINE_OUT_OF_MEMORY)
            status = FONT_ENGINE_UNSUPPORTED;
    } else {
        status = font_engine_eot_source_faces(bytes, byte_count, reader, &count, &faces);
    }
    if (status == FONT_ENGINE_UNSUPPORTED)
        status = font_engine_windows_fon_source_faces(bytes, byte_count, reader, &count, &faces);
    if (status == FONT_ENGINE_UNSUPPORTED)
        status = font_engine_svg_source_faces(bytes, byte_count, reader, &count, &faces);
    if (status == FONT_ENGINE_UNSUPPORTED)
        status = font_engine_type3_source_faces(bytes, byte_count, reader, &count, &faces);
    if (status == FONT_ENGINE_UNSUPPORTED)
        status = font_engine_afm_source_face(bytes, byte_count, reader, &bitmap_face);
    if (status == FONT_ENGINE_UNSUPPORTED)
        status = font_engine_pfm_source_face(bytes, byte_count, reader, &bitmap_face);
    if (status == FONT_ENGINE_UNSUPPORTED)
        status = font_engine_type1_source_faces(bytes, byte_count, reader, &count, &faces);
    if (status == FONT_ENGINE_UNSUPPORTED)
        status = font_engine_sfn_source_faces(bytes, byte_count, reader, &count, &faces);
    if (status == FONT_ENGINE_UNSUPPORTED)
        status = font_engine_shp_source_faces(bytes, byte_count, reader, &count, &faces);
    if (status == FONT_ENGINE_UNSUPPORTED)
        status = font_engine_mac_container_source_faces(bytes, byte_count, reader, &count, &faces);
    if (status == FONT_ENGINE_UNSUPPORTED)
        status = font_engine_bitmap_source_info(bytes, byte_count, reader, &bitmap_face);
    if (status == FONT_ENGINE_UNSUPPORTED)
        status = font_engine_amiga_animfont_source_face(engine, identity, bytes, byte_count, reader,
                                                            &bitmap_face);
    if (status == FONT_ENGINE_OK && faces == 0) {
        faces = (FontEngineCachedFace *)malloc(sizeof(FontEngineCachedFace));
        if (faces == 0)
            status = FONT_ENGINE_OUT_OF_MEMORY;
        else {
            *faces = bitmap_face;
            count = 1u;
        }
    } else if (status == FONT_ENGINE_UNSUPPORTED) {
        status = font_engine_count_sfnt_faces(bytes, byte_count, &count, &faces);
        if (status == FONT_ENGINE_INVALID_FONT || status == FONT_ENGINE_UNSUPPORTED) {
            faces = (FontEngineCachedFace *)calloc(1u, sizeof(*faces));
            if (faces == 0)
                status = FONT_ENGINE_OUT_OF_MEMORY;
            else {
                status = font_engine_mac_bitmap_sfnt_source_info(bytes, byte_count, faces);
                if (status == FONT_ENGINE_OK)
                    count = 1u;
            }
        }
    }
catalog_ready:
    if (status != FONT_ENGINE_OK) {
        free(bytes);
        free(faces);
        return status;
    }
    for (index = 0u; index < count; ++index) {
        if (engine->next_face_identity == 0u) {
            free(bytes);
            free_cached_faces(faces, count);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        faces[index].source_identity = identity;
        faces[index].source_face_index = index;
        if (faces[index].source_kind == 0)
            faces[index].source_kind = FONT_ENGINE_SOURCE_SFNT;
        faces[index].face_identity = engine->next_face_identity++;
    }

    if (engine->face_count_size == engine->face_count_capacity) {
        capacity = engine->face_count_capacity == 0 ? 8u : engine->face_count_capacity * 2u;
        if (capacity < engine->face_count_capacity ||
            capacity > (uint32_t)(((size_t)-1) / sizeof(FontEngineFaceCountEntry))) {
            free(bytes);
            free_cached_faces(faces, count);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        if (engine->resolve_source_handoff == 0) {
            free(bytes);
            bytes = 0;
        }
        entries = (FontEngineFaceCountEntry *)face_table_realloc(
            engine->face_counts, (size_t)capacity * sizeof(FontEngineFaceCountEntry));
        if (entries == 0) {
            if (bytes == 0) {
                free_cached_faces(faces, count);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
            free(bytes);
            bytes = 0;
            font_engine_core_clear_resolve_source_handoff(engine->resolve_source_handoff);
            entries = (FontEngineFaceCountEntry *)face_table_realloc(
                engine->face_counts, (size_t)capacity * sizeof(FontEngineFaceCountEntry));
            if (entries == 0) {
                free_cached_faces(faces, count);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
        }
        engine->face_counts = entries;
        engine->face_count_capacity = capacity;
    }
    engine->face_counts[engine->face_count_size].source_identity = identity;
    engine->face_counts[engine->face_count_size].face_count = count;
    engine->face_counts[engine->face_count_size].faces = faces;
    ++engine->face_count_size;
    *out_count = count;
    if (!font_engine_core_offer_resolve_source_handoff(engine, identity, generation, bytes, byte_count))
        free(bytes);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_core_source_face_count(FontEngine *engine, uint64_t identity,
                                                     uint32_t *out_count)
{
    return source_face_count(engine, identity, 0, 0u, 0, out_count);
}

FontEngineStatus font_engine_catalog_ifi_eot_bytes(FontEngine *engine, uint64_t identity,
                                                   const unsigned char *bytes, uint32_t length, uint32_t *count)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineEotView *view = 0;
    FontEngineStatus status;
    if (engine == 0 || reader == 0 || bytes == 0 || count == 0 || identity == 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = reader->specialized.eot.open(bytes, length, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    status = source_face_count(engine, identity, 0, 0u, view, count);
    if (status == FONT_ENGINE_OK) {
        clear_catalog_eot(engine);
        engine->catalog_eot_view = view;
        engine->catalog_eot_identity = identity;
    } else {
        reader->specialized.eot.close(view);
    }
    return status;
}

FontEngineStatus font_engine_catalog_sfnt_bytes(FontEngine *engine, uint64_t identity,
                                                const unsigned char *bytes, uint32_t byte_count,
                                                uint32_t *out_count)
{
    if (bytes == 0 || byte_count == 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    return source_face_count(engine, identity, bytes, byte_count, 0, out_count);
}

FontEngineStatus font_engine_core_source_face_name(FontEngine *engine, uint64_t identity,
                                                          uint32_t face_index, FontEngineNameKind kind,
                                                          uint16_t *buffer, uint32_t capacity,
                                                          uint32_t *out_required)
{
    uint32_t face_count;
    uint32_t index;
    const uint16_t *name;
    uint32_t name_length;
    FontEngineStatus status;

    if (engine == 0 || identity == 0 || out_required == 0 || (buffer == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    if ((int)kind < (int)FONT_ENGINE_NAME_FAMILY || kind > FONT_ENGINE_NAME_POSTSCRIPT)
        return FONT_ENGINE_UNSUPPORTED;
    status = font_engine_core_source_face_count(engine, identity, &face_count);
    if (status != FONT_ENGINE_OK)
        return status;
    if (face_index >= face_count)
        return FONT_ENGINE_NOT_FOUND;
    for (index = 0u; index < engine->face_count_size; ++index) {
        if (engine->face_counts[index].source_identity == identity)
            break;
    }
    if (index == engine->face_count_size)
        return FONT_ENGINE_NOT_FOUND;
    if (kind == FONT_ENGINE_NAME_FAMILY) {
        FontEngineCachedFace *face = &engine->face_counts[index].faces[face_index];
        if ((face->property_flags & FONT_ENGINE_FACE_HAS_FAMILY) != 0u) {
            name = face->override_family;
            name_length = face->override_family_length;
        } else {
            name = face->family;
            name_length = face->family_length;
        }
    } else if (kind == FONT_ENGINE_NAME_SUBFAMILY) {
        name = engine->face_counts[index].faces[face_index].style;
        name_length = engine->face_counts[index].faces[face_index].style_length;
    } else if (kind == FONT_ENGINE_NAME_FULL) {
        name = engine->face_counts[index].faces[face_index].full_name;
        name_length = engine->face_counts[index].faces[face_index].full_name_length;
    } else {
        name = engine->face_counts[index].faces[face_index].postscript_name;
        name_length = engine->face_counts[index].faces[face_index].postscript_name_length;
    }
    *out_required = name_length;
    if (name_length == 0u)
        return FONT_ENGINE_NOT_FOUND;
    if (buffer == 0 && capacity == 0u)
        return FONT_ENGINE_OK;
    if (capacity < name_length)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    memcpy(buffer, name, (size_t)name_length * sizeof(uint16_t));
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_core_source_face_info(FontEngine *engine, uint64_t identity,
                                                          uint32_t face_index,
                                                          FontEngineFaceInfo *out_info)
{
    uint32_t face_count;
    uint32_t index;
    FontEngineStatus status;

    if (engine == 0 || identity == 0 || out_info == 0 ||
        out_info->struct_size < (uint32_t)sizeof(FontEngineFaceInfo) ||
        out_info->version != FONT_ENGINE_ABI_VERSION)
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = font_engine_core_source_face_count(engine, identity, &face_count);
    if (status != FONT_ENGINE_OK)
        return status;
    if (face_index >= face_count)
        return FONT_ENGINE_NOT_FOUND;
    for (index = 0u; index < engine->face_count_size; ++index) {
        if (engine->face_counts[index].source_identity == identity)
            break;
    }
    if (index == engine->face_count_size)
        return FONT_ENGINE_NOT_FOUND;
    {
        const FontEngineCachedFace *face = &engine->face_counts[index].faces[face_index];
        *out_info = face->info;
        if ((face->property_flags & FONT_ENGINE_FACE_HAS_WEIGHT_RANGE) != 0u)
            out_info->weight = face->weight_min + (face->weight_max - face->weight_min) / 2u;
        if ((face->property_flags & FONT_ENGINE_FACE_HAS_WIDTH_RANGE) != 0u)
            out_info->width = face->width_min + (face->width_max - face->width_min) / 2.0;
        if ((face->property_flags & FONT_ENGINE_FACE_HAS_STYLE) != 0u)
            out_info->style = face->property_style;
    }
    return FONT_ENGINE_OK;
}

static FontEngine *font_engine_create(const FontEngineHostAbi *host)
{
    FontEngine *engine;
    size_t host_size;

    if (!font_engine_host_abi_valid(host))
        return 0;

    engine = (FontEngine *)malloc(sizeof(FontEngine));
    if (engine == 0)
        return 0;

    memset(&engine->host, 0, sizeof(engine->host));
    host_size = host->struct_size < (uint32_t)sizeof(engine->host) ? host->struct_size : sizeof(engine->host);
    memcpy(&engine->host, host, host_size);
    engine->catalog_generation = 0;
    engine->next_face_identity = 1u;
    engine->face_counts = 0;
    engine->face_count_size = 0;
    engine->face_count_capacity = 0;
    engine->source_bytes = 0;
    engine->source_bytes_size = 0;
    engine->source_bytes_capacity = 0;
    engine->source_bytes_total = 0;
    engine->resolve_source_handoff = 0;
    engine->catalog_eot_view = 0;
    engine->catalog_eot_identity = 0;
    return engine;
}

static void font_engine_destroy(FontEngine *engine)
{
    uint32_t index;

    if (engine == 0)
        return;
    clear_catalog_eot(engine);
    font_engine_core_clear_source_bytes(engine);
    for (index = 0u; index < engine->face_count_size; ++index)
        free_cached_faces(engine->face_counts[index].faces, engine->face_counts[index].face_count);
    free(engine->face_counts);
    free(engine);
}

static const FontEngineAbi g_font_engine_abi = {(uint32_t)sizeof(FontEngineAbi),
                                                   FONT_ENGINE_ABI_VERSION,
                                                   font_engine_create,
                                                   font_engine_destroy,
                                                   font_engine_set_face_properties,
                                                   font_engine_core_source_face_count,
                                                   font_engine_core_source_face_info,
                                                   font_engine_core_source_face_name,
                                                   font_engine_resolve_font_abi,
                                                   font_engine_release_font,
                                                   font_engine_font_info,
                                                   font_engine_font_metrics,
                                                   font_engine_supports_character,
                                                   font_engine_shape_unicode_abi,
                                                   font_engine_glyph_outline,
                                                   font_engine_glyph_bounds,
                                                   font_engine_rasterize_glyph,
                                                   font_engine_glyph_image,
                                                   font_engine_glyph_vector,
                                                   font_engine_face_metrics,
                                                   font_engine_grapheme_boundaries,
                                                   font_engine_glyph_metrics,
                                                   font_engine_amiga_animfont_shape_animated_text,
                                                   font_engine_font_face_name,
                                                   font_engine_font_face_info,
                                                   font_engine_retain_font,
                                                   font_engine_glyph_raster_bounds,
                                                   font_engine_glyph_image_view,
                                                   font_engine_woff_block,
                                                   font_engine_map_character,
                                                   font_engine_glyph_horizontal_metrics};

const FontEngineAbi *font_engine_get_abi(uint32_t requested_version)
{
    if (requested_version != FONT_ENGINE_ABI_VERSION)
        return 0;
    return &g_font_engine_abi;
}
