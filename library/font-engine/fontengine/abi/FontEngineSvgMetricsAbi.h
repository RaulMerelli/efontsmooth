#ifndef FONT_ENGINE_SVG_METRICS_ABI_H
#define FONT_ENGINE_SVG_METRICS_ABI_H

#include "fontengine/abi/FontEngineSvgFontReaderAbi.h"
#include "fontengine/abi/FontEngineExport.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FONT_ENGINE_SVG_METRICS_ABI_VERSION 7u

typedef struct FontEngineSvgMetricsAbi {
    uint32_t struct_size;
    uint32_t version;
    /* glyph_index is UINT32_MAX for missing-glyph. Values use font coordinates. */
    FontEngineStatus (*metrics)(const FontEngineSvgFontView *view, uint32_t glyph_index,
                                   double *horizontal_x, double *horizontal_y, double *vertical_advance,
                                   double *vertical_x, double *vertical_y);
    /* Select the first matching glyph in document order for the requested orientation. */
    FontEngineStatus (*find_oriented)(const FontEngineSvgFontView *view, const unsigned char *utf8,
                                         uint32_t length, int vertical, const char *language,
                                         uint32_t language_length, uint32_t arabic_form, uint32_t *out_index);
    /* Bits enumerate normal/italic/oblique, weights 100..900, and the nine CSS widths. */
    FontEngineStatus (*descriptors)(const FontEngineSvgFontView *view, uint32_t *styles,
                                       uint32_t *weights, uint32_t *widths);
    /* Font units; positions use the public metric convention (below/above baseline). */
    FontEngineStatus (*face_metrics)(const FontEngineSvgFontView *view,
                                        FontEngineMetrics *out_metrics);
    /* Bit 0 is normal and bit 1 is small-caps. Available in version 6. */
    FontEngineStatus (*variants)(const FontEngineSvgFontView *view, uint32_t *variants);
    /* Absolute CSS pixel sizes. A zero count means all sizes. The array lives until close. */
    FontEngineStatus (*sizes)(const FontEngineSvgFontView *view, const double **sizes, uint32_t *count);
} FontEngineSvgMetricsAbi;

FE_FONTENGINE_API const FontEngineSvgMetricsAbi *font_engine_svg_metrics_get_abi(uint32_t version);

#ifdef __cplusplus
}
#endif
#endif
