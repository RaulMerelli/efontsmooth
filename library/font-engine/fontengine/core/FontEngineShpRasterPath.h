#ifndef FONT_ENGINE_SHP_RASTER_PATH_H
#define FONT_ENGINE_SHP_RASTER_PATH_H

#include "fontengine/core/FontEngineShpStrokeRaster.h"

typedef struct ShpRasterPath {
    ShpRasterSegment *segments;
    ShpRasterJoin *joins;
    uint32_t count;
    uint32_t join_count;
    uint32_t capacity;
    double left, top, right, bottom;
    double center_left, center_top, center_right, center_bottom;
    double image_left, image_top, image_right, image_bottom;
    double stroke_width;
    int has_point;
    int has_center_point;
    int continuous;
} ShpRasterPath;

FontEngineStatus fe_shp_raster_build_path(const FontEngineVectorCommand *commands, uint32_t count,
                                              double device_scale, double subpixel_x, double subpixel_y,
                                              double flatness, ShpRasterPath *path);
void fe_shp_raster_include_paint_point(ShpRasterPath *path, double x, double y);
FontEngineStatus fe_shp_raster_build_joins(ShpRasterPath *path);
FontEngineStatus fe_shp_raster_append_segment(ShpRasterPath *path, double x1, double y1, double x2,
                                                  double y2, int joins_previous);
FontEngineStatus fe_shp_raster_cubic(ShpRasterPath *path, double x, double y, double x1, double y1,
                                         double x2, double y2, double x3, double y3, double flatness,
                                         uint32_t depth);

#endif
