#ifndef FONT_ENGINE_GRAPHEME_H
#define FONT_ENGINE_GRAPHEME_H

#include "fontengine/abi/FontEngineTypes.h"

FontEngineStatus font_engine_grapheme_boundaries(const uint32_t *text, uint32_t text_length,
                                                        uint32_t *boundaries, uint32_t capacity,
                                                        uint32_t *out_boundary_count);

#endif
