#ifndef FONT_ENGINE_BITMAP_GLYPH_METRICS_H
#define FONT_ENGINE_BITMAP_GLYPH_METRICS_H

#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_bitmap_glyph_metrics(const FontEngineFont *font,
                                                         const FontEngineReaderAbi *reader,
                                                         uint32_t glyph_id, double scale,
                                                         FontEngineGlyphMetrics *out_metrics);

#endif
