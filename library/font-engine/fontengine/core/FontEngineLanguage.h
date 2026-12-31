#ifndef FONT_ENGINE_LANGUAGE_H
#define FONT_ENGINE_LANGUAGE_H

#include "fontengine/abi/FontEngineTypes.h"

FontEngineStatus font_engine_language_to_opentype_tag(const char *language, uint32_t length,
                                                             uint32_t *out_tag);
FontEngineStatus font_engine_language_from_shape_request(const FontEngineShapeRequest *request,
                                                                uint32_t *out_tag, int *out_requested);

#endif
