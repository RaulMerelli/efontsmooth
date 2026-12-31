#include "fontengine/core/FontEngineShpRasterPath.h"

#include <math.h>
#include <stdlib.h>

void fe_shp_raster_include_paint_point(ShpRasterPath *path, double x, double y)
{
    if (!path->has_point) {
        path->left = path->right = x;
        path->top = path->bottom = y;
        path->has_point = 1;
        return;
    }
    if (x < path->left)
        path->left = x;
    if (x > path->right)
        path->right = x;
    if (y > path->top)
        path->top = y;
    if (y < path->bottom)
        path->bottom = y;
}

static void set_clip(double x1, double y1, double x2, double y2, double reference_x, double reference_y,
                     double *clip_x1, double *clip_y1, double *clip_x2, double *clip_y2, int *keep_positive)
{
    double reference_side = (x2 - x1) * (reference_y - y1) - (y2 - y1) * (reference_x - x1);
    *clip_x1 = x1;
    *clip_y1 = y1;
    *clip_x2 = x2;
    *clip_y2 = y2;
    *keep_positive = reference_side >= 0.0;
}

FontEngineStatus fe_shp_raster_build_joins(ShpRasterPath *path)
{
    uint32_t index;
    double radius = path->stroke_width * 0.5;
    if (path->count < 2u || radius <= 0.0)
        return FONT_ENGINE_OK;
    path->joins = (ShpRasterJoin *)calloc((size_t)(path->count - 1u), sizeof(*path->joins));
    if (path->joins == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (index = 1u; index < path->count; ++index) {
        ShpRasterSegment *previous = &path->segments[index - 1u];
        ShpRasterSegment *next = &path->segments[index];
        double first_x, first_y, second_x, second_y, first_length, second_length;
        double cross, normal1_x, normal1_y, normal2_x, normal2_y;
        double offset1_x, offset1_y, offset2_x, offset2_y, inner1_x, inner1_y, inner2_x, inner2_y;
        double miter_x, miter_y, distance;
        ShpRasterJoin *join;
        if (!next->joins_previous || previous->x2 != next->x1 || previous->y2 != next->y1)
            continue;
        first_x = previous->x2 - previous->x1;
        first_y = previous->y2 - previous->y1;
        second_x = next->x2 - next->x1;
        second_y = next->y2 - next->y1;
        first_length = sqrt(first_x * first_x + first_y * first_y);
        second_length = sqrt(second_x * second_x + second_y * second_y);
        if (first_length == 0.0 || second_length == 0.0)
            continue;
        first_x /= first_length;
        first_y /= first_length;
        second_x /= second_length;
        second_y /= second_length;
        cross = first_x * second_y - first_y * second_x;
        if (fabs(cross) < 1.0e-12)
            continue;
        if (cross > 0.0) {
            normal1_x = first_y;
            normal1_y = -first_x;
            normal2_x = second_y;
            normal2_y = -second_x;
        } else {
            normal1_x = -first_y;
            normal1_y = first_x;
            normal2_x = -second_y;
            normal2_y = second_x;
        }
        offset1_x = previous->x2 + normal1_x * radius;
        offset1_y = previous->y2 + normal1_y * radius;
        offset2_x = next->x1 + normal2_x * radius;
        offset2_y = next->y1 + normal2_y * radius;
        inner1_x = previous->x2 - normal1_x * radius;
        inner1_y = previous->y2 - normal1_y * radius;
        inner2_x = next->x1 - normal2_x * radius;
        inner2_y = next->y1 - normal2_y * radius;
        miter_x =
            offset1_x +
            first_x * (((offset2_x - offset1_x) * second_y - (offset2_y - offset1_y) * second_x) / cross);
        miter_y =
            offset1_y +
            first_y * (((offset2_x - offset1_x) * second_y - (offset2_y - offset1_y) * second_x) / cross);
        distance = sqrt((miter_x - previous->x2) * (miter_x - previous->x2) +
                        (miter_y - previous->y2) * (miter_y - previous->y2));
        join = &path->joins[path->join_count++];
        join->x1 = offset1_x;
        join->y1 = offset1_y;
        join->x2 = distance <= path->stroke_width * 2.0 ? miter_x : previous->x2;
        join->y2 = distance <= path->stroke_width * 2.0 ? miter_y : previous->y2;
        join->x3 = offset2_x;
        join->y3 = offset2_y;
        join->inner_x1 = inner1_x;
        join->inner_y1 = inner1_y;
        join->inner_x2 = previous->x2;
        join->inner_y2 = previous->y2;
        join->inner_x3 = inner2_x;
        join->inner_y3 = inner2_y;
        join->has_inner = 1;
        set_clip(inner1_x, inner1_y, previous->x2, previous->y2, next->x2, next->y2, &next->start_clip_x1,
                 &next->start_clip_y1, &next->start_clip_x2, &next->start_clip_y2,
                 &next->start_clip_positive);
        next->has_start_clip = 1;
        set_clip(previous->x2, previous->y2, inner2_x, inner2_y, previous->x1, previous->y1,
                 &previous->end_clip_x1, &previous->end_clip_y1, &previous->end_clip_x2,
                 &previous->end_clip_y2, &previous->end_clip_positive);
        previous->has_end_clip = 1;
        fe_shp_raster_include_paint_point(path, join->x2, join->y2);
    }
    return FONT_ENGINE_OK;
}
