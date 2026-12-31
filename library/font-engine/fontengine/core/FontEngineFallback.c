#include "fontengine/core/FontEngineFallback.h"
#include "fontengine/core/FontEngineBidiResolve.h"

#include <stdlib.h>
#include <string.h>

#define SCRIPT_FALLBACK_FAMILY_INDEX ((uint32_t)-2)

typedef struct FontEngineFallbackEntry {
    uint32_t family_index;
    uint32_t script_tag;
    uint32_t script_family_index;
    FontEngineFont *font;
} FontEngineFallbackEntry;

struct FontEngineFallbackState {
    FontEngineFontRequest request;
    FontEngineFamily *families;
    uint16_t *family_names;
    FontEngineVariationAxis *axes;
    unsigned char *tried;
    FontEngineFallbackEntry *entries;
    uint32_t entry_count;
    uint32_t entry_capacity;
    int generic_tried;
};

static int is_variation_selector(uint32_t codepoint)
{
    return (codepoint >= 0xfe00u && codepoint <= 0xfe0fu) || (codepoint >= 0xe0100u && codepoint <= 0xe01efu);
}

static int is_nonrendered_control(uint32_t codepoint)
{
    return codepoint == 0x200cu || codepoint == 0x200du || is_variation_selector(codepoint);
}

static FontEngineStatus copy_request(FontEngineFont *font, const FontEngineFontRequest *request)
{
    struct FontEngineFallbackState *state;
    size_t name_units, name_bytes;
    uint32_t index;
    if (request->family_count == 0u || request->families == 0)
        return FONT_ENGINE_OK;
    state = (struct FontEngineFallbackState *)calloc(1u, sizeof(*state));
    if (state == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    memset(&state->request, 0, sizeof(state->request));
    memcpy(&state->request, request,
           request->struct_size < sizeof(state->request) ? request->struct_size : sizeof(state->request));
    state->request.struct_size = (uint32_t)sizeof(state->request);
    state->families = (FontEngineFamily *)calloc(request->family_count, sizeof(*state->families));
    state->tried = (unsigned char *)calloc(request->family_count, sizeof(*state->tried));
    if (state->families == 0 || state->tried == 0)
        goto out_of_memory;
    name_units = 0u;
    for (index = 0u; index < request->family_count; ++index) {
        if (request->families[index].name_length > (size_t)-1 - name_units)
            goto out_of_memory;
        name_units += request->families[index].name_length;
    }
    if (name_units > (size_t)-1 / sizeof(*state->family_names))
        goto out_of_memory;
    name_bytes = name_units * sizeof(*state->family_names);
    if (name_bytes != 0u) {
        state->family_names = (uint16_t *)malloc(name_bytes);
        if (state->family_names == 0)
            goto out_of_memory;
    }
    name_units = 0u;
    for (index = 0u; index < request->family_count; ++index) {
        state->families[index].name_length = request->families[index].name_length;
        state->families[index].name = state->family_names + name_units;
        memcpy(state->family_names + name_units, request->families[index].name,
               (size_t)request->families[index].name_length * sizeof(*state->family_names));
        name_units += request->families[index].name_length;
    }
    if (request->variation_axis_count != 0u) {
        if ((size_t)request->variation_axis_count > (size_t)-1 / sizeof(*state->axes))
            goto out_of_memory;
        state->axes = (FontEngineVariationAxis *)malloc((size_t)request->variation_axis_count *
                                                           sizeof(*state->axes));
        if (state->axes == 0)
            goto out_of_memory;
        memcpy(state->axes, request->variation_axes,
               (size_t)request->variation_axis_count * sizeof(*state->axes));
    }
    state->request.families = state->families;
    state->request.variation_axes = state->axes;
    font->fallback = state;
    return FONT_ENGINE_OK;
out_of_memory:
    free(state->families);
    free(state->family_names);
    free(state->axes);
    free(state->tried);
    free(state);
    return FONT_ENGINE_OUT_OF_MEMORY;
}

FontEngineStatus font_engine_resolve_font_abi(FontEngine *engine,
                                                     const FontEngineFontRequest *request,
                                                     FontEngineFont **out_font)
{
    FontEngineStatus status;
    status = font_engine_resolve_font(engine, request, out_font);
    if (status != FONT_ENGINE_OK)
        return status;
    if ((*out_font)->eudc_font == 0 &&
        ((*out_font)->matched_family_index == (uint32_t)-1 ||
        ((*out_font)->matched_family_index + 1u >= request->family_count &&
         request->fallback_class == FONT_ENGINE_FALLBACK_NONE)))
        return FONT_ENGINE_OK;
    status = copy_request(*out_font, request);
    if (status != FONT_ENGINE_OK) {
        font_engine_release_font(engine, *out_font);
        *out_font = 0;
    }
    return status;
}

static FontEngineStatus append_fallback(struct FontEngineFallbackState *state, uint32_t family_index,
                                           uint32_t script_tag, uint32_t script_family_index,
                                           FontEngineFont *font)
{
    FontEngineFallbackEntry *entries;
    uint32_t capacity;
    if (state->entry_count == state->entry_capacity) {
        capacity = state->entry_capacity == 0u ? 4u : state->entry_capacity * 2u;
        if (capacity < state->entry_capacity || (size_t)capacity > (size_t)-1 / sizeof(*entries))
            return FONT_ENGINE_OUT_OF_MEMORY;
        entries = (FontEngineFallbackEntry *)realloc(state->entries, (size_t)capacity * sizeof(*entries));
        if (entries == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        state->entries = entries;
        state->entry_capacity = capacity;
    }
    state->entries[state->entry_count].family_index = family_index;
    state->entries[state->entry_count].script_tag = script_tag;
    state->entries[state->entry_count].script_family_index = script_family_index;
    state->entries[state->entry_count].font = font;
    ++state->entry_count;
    return FONT_ENGINE_OK;
}

static FontEngineStatus resolve_family(FontEngine *engine, FontEngineFont *parent,
                                          uint32_t family_index, FontEngineFont **out_font)
{
    struct FontEngineFallbackState *state = parent->fallback;
    FontEngineFontRequest request;
    FontEngineFontInfo info;
    FontEngineFont *candidate;
    uint64_t source_identity;
    uint32_t face_index, matched_family;
    FontEngineFaceInfo face_info;
    FontEngineStatus status;
    if (state->tried[family_index] != 0u) {
        uint32_t entry;
        for (entry = 0u; entry < state->entry_count; ++entry)
            if (state->entries[entry].family_index == family_index) {
                *out_font = state->entries[entry].font;
                return FONT_ENGINE_OK;
            }
        return FONT_ENGINE_NOT_FOUND;
    }
    request = state->request;
    request.families = &state->families[family_index];
    request.family_count = 1u;
    request.fallback_class = FONT_ENGINE_FALLBACK_NONE;
    memset(&face_info, 0, sizeof(face_info));
    face_info.struct_size = (uint32_t)sizeof(face_info);
    face_info.version = FONT_ENGINE_ABI_VERSION;
    status = font_engine_find_face(engine, &request, &source_identity, &face_index, &face_info,
                                       &matched_family);
    if (status != FONT_ENGINE_OK) {
        if (status == FONT_ENGINE_NOT_FOUND)
            state->tried[family_index] = 1u;
        return status;
    }
    status = font_engine_resolve_font(engine, &request, &candidate);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_ABI_VERSION;
    status = font_engine_font_info(engine, candidate, &info);
    if (status != FONT_ENGINE_OK || info.primary_face_identity == parent->face_identity) {
        font_engine_release_font(engine, candidate);
        state->tried[family_index] = 1u;
        return status == FONT_ENGINE_OK ? FONT_ENGINE_NOT_FOUND : status;
    }
    state->tried[family_index] = 1u;
    status = append_fallback(state, family_index, 0u, 0u, candidate);
    if (status != FONT_ENGINE_OK) {
        font_engine_release_font(engine, candidate);
        return status;
    }
    *out_font = candidate;
    return FONT_ENGINE_OK;
}

static FontEngineStatus resolve_generic(FontEngine *engine, FontEngineFont *parent,
                                           FontEngineFont **out_font)
{
    struct FontEngineFallbackState *state = parent->fallback;
    FontEngineFontRequest request = state->request;
    FontEngineFont *candidate;
    FontEngineFontInfo info;
    FontEngineStatus status;
    uint32_t index;
    if (state->generic_tried != 0)
        return FONT_ENGINE_NOT_FOUND;
    state->generic_tried = 1;
    request.families = 0;
    request.family_count = 0u;
    status = font_engine_resolve_font(engine, &request, &candidate);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_ABI_VERSION;
    status = font_engine_font_info(engine, candidate, &info);
    if (status != FONT_ENGINE_OK || info.primary_face_identity == parent->face_identity) {
        font_engine_release_font(engine, candidate);
        return status == FONT_ENGINE_OK ? FONT_ENGINE_NOT_FOUND : status;
    }
    for (index = 0u; index < state->entry_count; ++index)
        if (state->entries[index].font != 0 &&
            state->entries[index].font->face_identity == candidate->face_identity) {
            font_engine_release_font(engine, candidate);
            *out_font = state->entries[index].font;
            return FONT_ENGINE_OK;
        }
    status = append_fallback(state, (uint32_t)-1, 0u, 0u, candidate);
    if (status != FONT_ENGINE_OK) {
        font_engine_release_font(engine, candidate);
        return status;
    }
    *out_font = candidate;
    return FONT_ENGINE_OK;
}

static FontEngineStatus resolve_script_family(FontEngine *engine, FontEngineFont *parent,
                                                 uint32_t script_tag, uint32_t family_index,
                                                 FontEngineFont **out_font)
{
    struct FontEngineFallbackState *state = parent->fallback;
    FontEngineFontRequest request = state->request;
    FontEngineFamily family;
    FontEngineFontInfo info;
    FontEngineFont *candidate = 0;
    uint16_t *name = 0;
    uint32_t family_count = 0u, name_length = 0u, entry;
    uint64_t source_identity;
    uint32_t face_index, matched_family;
    FontEngineFaceInfo face_info;
    FontEngineStatus status;
    if (engine->host.script_fallback_family_count == 0 || engine->host.script_fallback_family_at == 0)
        return FONT_ENGINE_UNSUPPORTED;
    for (entry = 0u; entry < state->entry_count; ++entry) {
        if (state->entries[entry].family_index == SCRIPT_FALLBACK_FAMILY_INDEX &&
            state->entries[entry].script_tag == script_tag &&
            state->entries[entry].script_family_index == family_index) {
            if (state->entries[entry].font == 0)
                return FONT_ENGINE_NOT_FOUND;
            *out_font = state->entries[entry].font;
            return FONT_ENGINE_OK;
        }
    }
    status = engine->host.script_fallback_family_count(engine->host.context, script_tag, &family_count);
    if (status != FONT_ENGINE_OK)
        return status;
    if (family_index >= family_count)
        return FONT_ENGINE_NOT_FOUND;
    status = engine->host.script_fallback_family_at(engine->host.context, script_tag, family_index, 0, 0u,
                                                    &name_length);
    if (status != FONT_ENGINE_BUFFER_TOO_SMALL && status != FONT_ENGINE_OK)
        return status;
    if (name_length == 0u || name_length > 4096u)
        return FONT_ENGINE_INVALID_FONT;
    name = (uint16_t *)malloc((size_t)name_length * sizeof(*name));
    if (name == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    status = engine->host.script_fallback_family_at(engine->host.context, script_tag, family_index, name,
                                                    name_length, &name_length);
    if (status != FONT_ENGINE_OK) {
        free(name);
        return status;
    }
    family.name = name;
    family.name_length = name_length;
    request.families = &family;
    request.family_count = 1u;
    request.fallback_class = FONT_ENGINE_FALLBACK_NONE;
    memset(&face_info, 0, sizeof(face_info));
    face_info.struct_size = (uint32_t)sizeof(face_info);
    face_info.version = FONT_ENGINE_ABI_VERSION;
    status = font_engine_find_face(engine, &request, &source_identity, &face_index, &face_info,
                                       &matched_family);
    if (status == FONT_ENGINE_OK)
        status = font_engine_resolve_font(engine, &request, &candidate);
    free(name);
    if (status != FONT_ENGINE_OK && status != FONT_ENGINE_NOT_FOUND)
        return status;
    if (candidate != 0) {
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_ABI_VERSION;
        status = font_engine_font_info(engine, candidate, &info);
        if (status != FONT_ENGINE_OK || info.primary_face_identity == parent->face_identity) {
            font_engine_release_font(engine, candidate);
            candidate = 0;
            if (status != FONT_ENGINE_OK)
                return status;
        }
    }
    status = append_fallback(state, SCRIPT_FALLBACK_FAMILY_INDEX, script_tag, family_index, candidate);
    if (status != FONT_ENGINE_OK) {
        font_engine_release_font(engine, candidate);
        return status;
    }
    if (candidate == 0)
        return FONT_ENGINE_NOT_FOUND;
    *out_font = candidate;
    return FONT_ENGINE_OK;
}

static FontEngineStatus supports(FontEngine *engine, FontEngineFont *font, uint32_t codepoint,
                                    int *out_supported)
{
    FontEngineStatus status;
    *out_supported = 0;
    status = font_engine_supports_character(engine, font, codepoint, out_supported);
    return status == FONT_ENGINE_UNSUPPORTED ? FONT_ENGINE_OK : status;
}

static FontEngineStatus supports_cluster(FontEngine *engine, FontEngineFont *font,
                                            const uint32_t *text, uint32_t start, uint32_t end,
                                            int *out_supported)
{
    uint32_t index;
    FontEngineStatus status;
    int supported;
    *out_supported = 1;
    for (index = start; index < end; ++index) {
        if (is_nonrendered_control(text[index]))
            continue;
        status = supports(engine, font, text[index], &supported);
        if (status != FONT_ENGINE_OK)
            return status;
        if (supported == 0) {
            *out_supported = 0;
            return FONT_ENGINE_OK;
        }
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_fallback_select_cluster(FontEngine *engine, FontEngineFont *font,
                                                            const uint32_t *text, uint32_t start,
                                                            uint32_t end, FontEngineFont **out_selected)
{
    struct FontEngineFallbackState *state;
    FontEngineFont *candidate;
    uint32_t index, first_family, script_tag;
    int supported;
    FontEngineStatus status;
    if (engine == 0 || font == 0 || text == 0 || start >= end || out_selected == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_selected = font;
    if (font->fallback == 0 && font->eudc_font == 0)
        return FONT_ENGINE_OK;
    status = supports_cluster(engine, font, text, start, end, &supported);
    if (status != FONT_ENGINE_OK || supported != 0)
        return status;
    if (font->eudc_font != 0) {
        status = supports_cluster(engine, font->eudc_font, text, start, end, &supported);
        if (status != FONT_ENGINE_OK)
            return status;
        if (supported != 0) {
            *out_selected = font->eudc_font;
            return FONT_ENGINE_OK;
        }
    }
    if (font->fallback == 0)
        return FONT_ENGINE_OK;
    state = font->fallback;
    first_family = font->matched_family_index == (uint32_t)-1 ? state->request.family_count
                                                              : font->matched_family_index + 1u;
    for (index = first_family; index < state->request.family_count; ++index) {
        status = resolve_family(engine, font, index, &candidate);
        if (status == FONT_ENGINE_NOT_FOUND)
            continue;
        if (status != FONT_ENGINE_OK)
            return status;
        status = supports_cluster(engine, candidate, text, start, end, &supported);
        if (status != FONT_ENGINE_OK)
            return status;
        if (supported != 0) {
            *out_selected = candidate;
            return FONT_ENGINE_OK;
        }
    }
    if (font->matched_family_index != (uint32_t)-1 &&
        state->request.fallback_class != FONT_ENGINE_FALLBACK_NONE) {
        status = resolve_generic(engine, font, &candidate);
        if (status == FONT_ENGINE_OK) {
            status = supports_cluster(engine, candidate, text, start, end, &supported);
            if (status != FONT_ENGINE_OK)
                return status;
            if (supported != 0)
                *out_selected = candidate;
        } else if (status != FONT_ENGINE_NOT_FOUND && status != FONT_ENGINE_UNSUPPORTED)
            return status;
    }
    script_tag = font_engine_shape_infer_script_tag(text[start]);
    if (engine->host.script_fallback_family_count != 0 && engine->host.script_fallback_family_at != 0) {
        uint32_t family_count = 0u;
        status = engine->host.script_fallback_family_count(engine->host.context, script_tag, &family_count);
        if (status != FONT_ENGINE_OK && status != FONT_ENGINE_UNSUPPORTED)
            return status;
        if (status == FONT_ENGINE_OK) {
            for (index = 0u; index < family_count; ++index) {
                status = resolve_script_family(engine, font, script_tag, index, &candidate);
                if (status == FONT_ENGINE_NOT_FOUND || status == FONT_ENGINE_UNSUPPORTED)
                    continue;
                if (status != FONT_ENGINE_OK)
                    return status;
                status = supports_cluster(engine, candidate, text, start, end, &supported);
                if (status != FONT_ENGINE_OK)
                    return status;
                if (supported != 0) {
                    *out_selected = candidate;
                    return FONT_ENGINE_OK;
                }
            }
        }
    }
    return FONT_ENGINE_OK;
}

const FontEngineFont *font_engine_font_for_face(const FontEngineFont *font, uint64_t face_identity)
{
    struct FontEngineFallbackState *state;
    uint32_t index;
    if (font == 0 || face_identity == 0u)
        return 0;
    if (font->face_identity == face_identity)
        return font;
    if (font->eudc_font != 0 && font->eudc_font->face_identity == face_identity)
        return font->eudc_font;
    state = font->fallback;
    if (state == 0)
        return 0;
    for (index = 0u; index < state->entry_count; ++index)
        if (state->entries[index].font != 0 && state->entries[index].font->face_identity == face_identity)
            return state->entries[index].font;
    return 0;
}

void font_engine_fallback_release(FontEngine *engine, FontEngineFont *font)
{
    struct FontEngineFallbackState *state;
    uint32_t index;
    if (font == 0 || font->fallback == 0)
        return;
    state = font->fallback;
    for (index = 0u; index < state->entry_count; ++index)
        font_engine_release_font(engine, state->entries[index].font);
    free(state->families);
    free(state->family_names);
    free(state->axes);
    free(state->tried);
    free(state->entries);
    free(state);
    font->fallback = 0;
}

FontEngineStatus font_engine_shape_unicode_abi(FontEngine *engine, FontEngineFont *font,
                                                      const uint32_t *text, uint32_t text_length,
                                                      const FontEngineShapeRequest *request,
                                                      FontEngineGlyphRun *in_out_run)
{
    uint32_t index;
    FontEngineStatus status;
    if (engine == 0 || font == 0 || in_out_run == 0 || (text_length != 0u && text == 0) ||
        (font->fallback == 0 && font->eudc_font == 0))
        return font_engine_shape_unicode(engine, font, text, text_length, request, in_out_run);
    status = font_engine_shape_unicode(engine, font, text, text_length, request, in_out_run);
    if (status == FONT_ENGINE_UNSUPPORTED)
        return font_engine_shape_mixed_direction(engine, font, text, text_length, request, in_out_run);
    if (status != FONT_ENGINE_OK)
        return status;
    for (index = 0u; index < in_out_run->glyph_count; ++index)
        if (in_out_run->glyphs[index].glyph_id == 0u)
            return font_engine_shape_mixed_direction(engine, font, text, text_length, request,
                                                         in_out_run);
    return FONT_ENGINE_OK;
}
