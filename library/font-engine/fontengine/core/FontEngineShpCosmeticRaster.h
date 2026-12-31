#ifndef FONT_ENGINE_SHP_COSMETIC_RASTER_H
#define FONT_ENGINE_SHP_COSMETIC_RASTER_H

#include "fontengine/core/FontEngineShpStrokeRaster.h"

FontEngineStatus font_engine_shp_rasterize_cosmetic(const ShpRasterSegment *segments,
                                                           uint32_t segment_count, unsigned int opacity,
                                                           int origin_x, int origin_y,
                                                           unsigned char *coverage, int width, int height,
                                                           int stride);

#endif
