#include "fontengine/core/FontEngineFallback.h"

FontEngineStatus font_engine_font_face_info(FontEngine *engine, const FontEngineFont *font,
                                                   uint64_t face_identity, FontEngineFaceInfo *out_info)
{
    const FontEngineFont *face_font;
    if (engine == 0 || font == 0 || face_identity == 0u || out_info == 0 ||
        out_info->struct_size < (uint32_t)sizeof(*out_info) ||
        out_info->version != FONT_ENGINE_ABI_VERSION)
        return FONT_ENGINE_INVALID_ARGUMENT;
    face_font = font_engine_font_for_face(font, face_identity);
    if (face_font == 0)
        return FONT_ENGINE_NOT_FOUND;
    *out_info = face_font->face_info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_font_face_name(FontEngine *engine,
                                                   const FontEngineFont *font,
                                                   uint64_t face_identity,
                                                   FontEngineNameKind kind,
                                                   uint16_t *buffer, uint32_t capacity,
                                                   uint32_t *out_required)
{
    const FontEngineFont *face_font;
    if (engine == 0 || font == 0 || face_identity == 0u || out_required == 0 ||
        (buffer == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    face_font = font_engine_font_for_face(font, face_identity);
    if (face_font == 0)
        return FONT_ENGINE_NOT_FOUND;
    return font_engine_core_source_face_name(engine, face_font->source_identity,
                                                 face_font->face_index, kind, buffer,
                                                 capacity, out_required);
}
