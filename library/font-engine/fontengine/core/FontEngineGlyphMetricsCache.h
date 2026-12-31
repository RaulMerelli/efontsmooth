#ifndef FONT_ENGINE_GLYPH_METRICS_CACHE_H
#define FONT_ENGINE_GLYPH_METRICS_CACHE_H

#include "fontengine/abi/FontEngineTypes.h"

#define FONT_ENGINE_GLYPH_METRICS_CACHE_ENTRIES 64u
#define FONT_ENGINE_GLYPH_METRICS_CACHE_INITIAL 8u

typedef struct FontEngineGlyphMetricsCacheEntry {
    uint32_t glyph_id;
    FontEngineGlyphMetrics metrics;
    int valid;
} FontEngineGlyphMetricsCacheEntry;

typedef struct FontEngineGlyphMetricsCache {
    FontEngineGlyphMetricsCacheEntry *entries;
    uint32_t size;
    uint32_t capacity;
} FontEngineGlyphMetricsCache;

#endif
