#ifndef FE_SFNT_VERTICAL_METRICS_H
#define FE_SFNT_VERTICAL_METRICS_H

#include "fontengine/reader/FontEngineSfntViewInternal.h"

FontEngineStatus fe_sfnt_vertical_advance(const FontEngineSfntView *view, uint32_t glyph_id,
                                              double *out_advance);
FontEngineStatus fe_sfnt_vertical_origin_y(const FontEngineSfntView *view, uint32_t glyph_id,
                                               double *out_origin_y);

#endif
