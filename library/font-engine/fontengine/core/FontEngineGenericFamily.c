#include "fontengine/core/FontEngineInternal.h"

#include <string.h>

FontEngineStatus font_engine_find_generic_face(FontEngine *engine,
                                                      const FontEngineFontRequest *request,
                                                      uint64_t *out_source, uint32_t *out_face,
                                                      FontEngineFaceInfo *out_info)
{
    FontEngineFontRequest generic_request;
    FontEngineFamily family;
    uint16_t family_name[FONT_ENGINE_READER_NAME_CAPACITY];
    uint32_t family_length;
    uint32_t matched_family;
    FontEngineStatus status;

    if (engine->host.generic_family == 0)
        return FONT_ENGINE_UNSUPPORTED;
    family_length = 0u;
    status = engine->host.generic_family(engine->host.context, request->fallback_class, family_name,
                                         FONT_ENGINE_READER_NAME_CAPACITY, &family_length);
    if (status != FONT_ENGINE_OK)
        return status;
    if (family_length == 0u || family_length > FONT_ENGINE_READER_NAME_CAPACITY)
        return FONT_ENGINE_INVALID_FONT;
    family.name = family_name;
    family.name_length = family_length;
    memset(&generic_request, 0, sizeof(generic_request));
    memcpy(&generic_request, request, request->struct_size < sizeof(generic_request) ?
           request->struct_size : sizeof(generic_request));
    if (generic_request.struct_size > sizeof(generic_request))
        generic_request.struct_size = (uint32_t)sizeof(generic_request);
    generic_request.families = &family;
    generic_request.family_count = 1u;
    generic_request.fallback_class = FONT_ENGINE_FALLBACK_NONE;
    return font_engine_find_face(engine, &generic_request, out_source, out_face, out_info,
                                     &matched_family);
}
