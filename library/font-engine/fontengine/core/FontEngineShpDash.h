#ifndef FONT_ENGINE_SHP_DASH_H
#define FONT_ENGINE_SHP_DASH_H

#include "fontengine/core/FontEngineShpStrokeRaster.h"

#define FE_SVG_DASH_LIMIT 64u

FontEngineStatus fe_shp_dash_segments(const ShpRasterSegment *segments, uint32_t count,
                                          const double *pattern, uint32_t pattern_count, double offset,
                                          ShpRasterSegment **result, uint32_t *result_count);

#endif
