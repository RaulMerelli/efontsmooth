#ifndef FONT_ENGINE_SHAPE_NORMALIZE_H
#define FONT_ENGINE_SHAPE_NORMALIZE_H

#include "fontengine/core/FontEngineInternal.h"

typedef struct FontEngineNormalizedScalar {
    uint32_t code, start, end;
} FontEngineNormalizedScalar;

FontEngineStatus font_engine_shape_normalize(const FontEngineFont *font, const uint32_t *text,
                                                    uint32_t length, int indic, uint32_t **normalized,
                                                    FontEngineNormalizedScalar **mapping, uint32_t *count);
void font_engine_shape_normalize_clusters(FontEngineGlyph *glyphs, uint32_t count,
                                              const FontEngineNormalizedScalar *mapping, uint32_t length);

#endif
