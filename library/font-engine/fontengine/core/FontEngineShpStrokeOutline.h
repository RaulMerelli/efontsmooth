#ifndef FONT_ENGINE_SHP_STROKE_OUTLINE_H
#define FONT_ENGINE_SHP_STROKE_OUTLINE_H

#include "fontengine/core/FontEngineShpStrokeRaster.h"

typedef struct ShpStrokePoint {
    double x;
    double y;
} ShpStrokePoint;

int build_side(const ShpRasterSegment *segments, uint32_t first, uint32_t count, int closed, double side,
               double radius, double stroke_width, ShpStrokePoint *points, uint32_t capacity,
               uint32_t *out_count, int line_join, double miter_limit);
int append_contour(FontEngineOutlineCommand *commands, uint32_t capacity, uint32_t *command_count,
                   const ShpStrokePoint *points, uint32_t point_count, int reverse);
int append_open_outline(FontEngineOutlineCommand *commands, uint32_t capacity, uint32_t *command_count,
                        const ShpStrokePoint *left_points, uint32_t left_count,
                        const ShpStrokePoint *right_points, uint32_t right_count,
                        const ShpRasterSegment *first, const ShpRasterSegment *last, double radius,
                        uint32_t cap);
int segments_connect(const ShpRasterSegment *previous, const ShpRasterSegment *next);
int stroke_point(double x, double y, double radius, FontEngineOutlineCommand *commands, uint32_t capacity,
                 uint32_t *count);

#endif
