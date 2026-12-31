#ifndef FONT_ENGINE_GLYPH_METRICS_H
#define FONT_ENGINE_GLYPH_METRICS_H

#include "fontengine/abi/FontEngineAbi.h"

#define FONT_ENGINE_HORIZONTAL_CACHE_ENTRIES 512u
typedef struct FontEngineHorizontalCacheEntry {
    uint32_t glyph_id;
    int valid;
    double advance, left, right;
} FontEngineHorizontalCacheEntry;

FontEngineStatus font_engine_glyph_horizontal_metrics(FontEngine *engine, const FontEngineFont *font,
                                                         uint64_t face_identity, uint32_t glyph_id,
                                                         double *advance, double *left, double *right);

FontEngineStatus font_engine_glyph_metrics(FontEngine *engine, const FontEngineFont *font,
                                                  uint64_t face_identity, uint32_t glyph_id,
                                                  FontEngineGlyphMetrics *out_metrics);

#endif
