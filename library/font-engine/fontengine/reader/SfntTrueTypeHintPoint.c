#include "fontengine/reader/SfntTrueTypeHintPoint.h"
#include "fontengine/reader/SfntTrueTypeHintMath.h"
#include "fontengine/reader/SfntTrueTypeHintRound.h"

#include <math.h>
#include <stdlib.h>

int fe_sfnt_truetype_hint_scale_points(SfntOutlinePointList *points)
{
    uint32_t i;
    int32_t x, y;
    double inverse_scale;
    if (points == 0 || !(points->ppem > 0.0) || !(points->units_per_em > 0.0))
        return 0;
    inverse_scale = points->units_per_em / (points->ppem * 64.0);
    for (i = 0u; i < points->count; ++i) {
        if (!fe_sfnt_truetype_hint_scale_design_units(points->points[i].x, points->ppem,
                                                       points->units_per_em, &x) ||
            !fe_sfnt_truetype_hint_scale_design_units(points->points[i].y, points->ppem,
                                                       points->units_per_em, &y))
            return 0;
        points->points[i].x = (double)x * inverse_scale;
        points->points[i].y = (double)y * inverse_scale;
    }
    return 1;
}

int fe_sfnt_truetype_hint_round_phantoms(SfntOutlinePointList *points)
{
    double scale;
    unsigned int i;
    if (points == 0 || !(points->ppem > 0.0) || !(points->units_per_em > 0.0))
        return 0;
    scale = points->ppem / points->units_per_em;
    for (i = 0u; i < 4u; ++i) {
        unsigned int axis = i < 2u ? 0u : 1u;
        int32_t fixed;
        if (!fe_sfnt_truetype_hint_scale_design_units(points->phantom_points[i][axis], points->ppem,
                                                       points->units_per_em, &fixed))
            return 0;
        points->phantom_points[i][axis] = floor(((double)fixed + 32.0) / 64.0) / scale;
    }
    return 1;
}

int fe_sfnt_truetype_hint_native_x(const SfntOutlinePointList *context,
                                    const SfntTrueTypeHintVectors *vectors)
{
    return context != 0 && vectors != 0 &&
           (context->hint_render_flags &
            (FONT_ENGINE_RENDER_CLEARTYPE | FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING)) != 0u &&
           context->hint_native_cleartype && fabs(vectors->projection[1]) < 1e-12 &&
           fabs(vectors->freedom[1]) < 1e-12;
}

int fe_sfnt_truetype_hint_delta_mode(const SfntOutlinePointList *context,
                                      const SfntOutlinePointList *zone, int32_t point,
                                      const unsigned char *touched, const double freedom[2], int twilight)
{
    if (context == 0 ||
        (context->hint_render_flags &
         (FONT_ENGINE_RENDER_CLEARTYPE | FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING)) == 0u ||
        context->hint_native_cleartype)
        return 1;
    if (twilight)
        return 1;
    if (zone == 0 || touched == 0 || freedom == 0 || point < 0 || context->hint_iup_mask == 3u ||
        fabs(freedom[1]) < 1e-12)
        return 0;
    if (context->hint_composite || touched[(size_t)zone->count + 4u + (uint32_t)point] != 0u)
        return 2;
    return 0;
}

FontEngineStatus fe_sfnt_truetype_hint_snapshot_points(const SfntOutlinePointList *points,
                                                           double **out_original_points)
{
    size_t point_count;
    uint32_t index;
    if (points == 0 || out_original_points == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_original_points = 0;
    point_count = (size_t)points->count + 4u;
    if (point_count > ((size_t)-1) / (2u * sizeof(double)))
        return FONT_ENGINE_INVALID_FONT;
    *out_original_points = (double *)malloc(point_count * 2u * sizeof(double));
    if (*out_original_points == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    return fe_sfnt_truetype_hint_snapshot_points_into(points, *out_original_points);
}

FontEngineStatus fe_sfnt_truetype_hint_snapshot_points_into(const SfntOutlinePointList *points,
                                                                double *out_original_points)
{
    size_t point_count;
    uint32_t index;
    if (points == 0 || out_original_points == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    point_count = (size_t)points->count + 4u;
    if (point_count > ((size_t)-1) / (2u * sizeof(double)))
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < (uint32_t)point_count; ++index) {
        if (index < points->count) {
            out_original_points[index * 2u] = points->points[index].x;
            out_original_points[index * 2u + 1u] = points->points[index].y;
        } else {
            uint32_t phantom = index - points->count;
            out_original_points[index * 2u] = points->phantom_points[phantom][0];
            out_original_points[index * 2u + 1u] = points->phantom_points[phantom][1];
        }
    }
    return FONT_ENGINE_OK;
}

int fe_sfnt_truetype_hint_set_point(SfntOutlinePointList *points, int32_t point_index, int axis,
                                     double coordinate)
{
    double *target;
    uint32_t index;
    if (points == 0 || point_index < 0 || axis < 0 || axis > 1 ||
        (uint32_t)point_index > points->count + 3u || !isfinite(coordinate))
        return 0;
    if ((uint32_t)point_index < points->count)
        target = axis == 0 ? &points->points[point_index].x : &points->points[point_index].y;
    else {
        index = (uint32_t)point_index - points->count;
        target = &points->phantom_points[index][axis];
    }
    *target = coordinate;
    return 1;
}

int fe_sfnt_truetype_hint_get_point(const SfntOutlinePointList *points, int32_t point_index, int axis,
                                     double *coordinate)
{
    if (points == 0 || coordinate == 0 || point_index < 0 || axis < 0 || axis > 1 ||
        (uint32_t)point_index > points->count + 3u)
        return 0;
    if ((uint32_t)point_index < points->count)
        *coordinate = axis == 0 ? points->points[point_index].x : points->points[point_index].y;
    else
        *coordinate = points->phantom_points[(uint32_t)point_index - points->count][axis];
    return 1;
}

int fe_sfnt_truetype_hint_touch_vector(const SfntOutlinePointList *points, int32_t point_index,
                                        const double vector[2], unsigned char *touched)
{
    size_t stride;
    if (points == 0 || vector == 0 || point_index < 0 || (uint32_t)point_index > points->count + 3u)
        return 0;
    if (touched == 0)
        return 1;
    stride = (size_t)points->count + 4u;
    if (fabs(vector[0]) > 1e-12)
        touched[(uint32_t)point_index] = 1u;
    if (fabs(vector[1]) > 1e-12)
        touched[stride + (uint32_t)point_index] = 1u;
    return 1;
}

int fe_sfnt_truetype_hint_vector_coordinate(const SfntOutlinePointList *points, int32_t point_index,
                                             const double vector[2], const double *original_points,
                                             int original, double *coordinate)
{
    double x, y;
    if (points == 0 || point_index < 0 || (uint32_t)point_index > points->count + 3u || vector == 0 ||
        coordinate == 0)
        return 0;
    if (original) {
        if (original_points == 0)
            return 0;
        x = original_points[(size_t)point_index * 2u];
        y = original_points[(size_t)point_index * 2u + 1u];
    } else if (!fe_sfnt_truetype_hint_get_point(points, point_index, 0, &x) ||
               !fe_sfnt_truetype_hint_get_point(points, point_index, 1, &y))
        return 0;
    *coordinate = x * vector[0] + y * vector[1];
    return isfinite(*coordinate);
}

static int hint_set_projected_coordinate(SfntOutlinePointList *points, int32_t point_index,
                                         const double projection[2], const double freedom[2],
                                         double target_projection, unsigned char *touched,
                                         int apply_lcd_compatibility,
                                         int explicit_vertical_coordinate)
{
    double x, y, projected, freedom_projection, delta;
    if (projection == 0 || freedom == 0 || !isfinite(target_projection) ||
        !fe_sfnt_truetype_hint_get_point(points, point_index, 0, &x) ||
        !fe_sfnt_truetype_hint_get_point(points, point_index, 1, &y))
        return 0;
    projected = x * projection[0] + y * projection[1];
    freedom_projection = freedom[0] * projection[0] + freedom[1] * projection[1];
    if (!isfinite(projected) || !isfinite(freedom_projection))
        return 0;
    if (fabs(freedom_projection) < 0.0625)
        freedom_projection = 1.0;
    delta = (target_projection - projected) / freedom_projection;
    /* Compatibility mode touches points even when it suppresses their movement. */
    if (!apply_lcd_compatibility || !points->hint_compatibility ||
        (fabs(projection[1]) < 1e-12 && fabs(freedom[1]) >= 1e-12))
        x += freedom[0] * delta;
    if (!apply_lcd_compatibility || !points->hint_compatibility || points->hint_iup_mask != 3u ||
        fabs(projection[1]) < 1e-12 || explicit_vertical_coordinate)
        y += freedom[1] * delta;
    if (!fe_sfnt_truetype_hint_set_point(points, point_index, 0, x) ||
        !fe_sfnt_truetype_hint_set_point(points, point_index, 1, y))
        return 0;
    return fe_sfnt_truetype_hint_touch_vector(points, point_index, freedom, touched);
}

int fe_sfnt_truetype_hint_set_projected_coordinate(SfntOutlinePointList *points, int32_t point_index,
                                                    const double projection[2], const double freedom[2],
                                                    double target_projection, unsigned char *touched)
{
    return hint_set_projected_coordinate(points, point_index, projection, freedom, target_projection, touched, 1,
                                         0);
}

int fe_sfnt_truetype_hint_set_projected_coordinate_explicit(SfntOutlinePointList *points, int32_t point_index,
                                                             const double projection[2], const double freedom[2],
                                                             double target_projection, unsigned char *touched)
{
    return hint_set_projected_coordinate(points, point_index, projection, freedom, target_projection, touched, 1,
                                         1);
}

int fe_sfnt_truetype_hint_shift_vector(SfntOutlinePointList *points, int32_t point_index,
                                        const double vector[2], double distance, unsigned char *touched)
{
    double x, y;
    if (points == 0 || vector == 0 || !isfinite(distance) ||
        !fe_sfnt_truetype_hint_get_point(points, point_index, 0, &x) ||
        !fe_sfnt_truetype_hint_get_point(points, point_index, 1, &y))
        return 0;
    x += vector[0] * distance;
    y += vector[1] * distance;
    if (!isfinite(x) || !isfinite(y) || !fe_sfnt_truetype_hint_set_point(points, point_index, 0, x) ||
        !fe_sfnt_truetype_hint_set_point(points, point_index, 1, y))
        return 0;
    return fe_sfnt_truetype_hint_touch_vector(points, point_index, vector, touched);
}

int fe_sfnt_truetype_hint_init_twilight(SfntOutlinePointList *zone, double *original, int32_t point,
                                         const SfntOutlinePointList *reference,
                                         const double *reference_original, int32_t reference_point,
                                         const double freedom[2], double distance)
{
    double x = 0.0, y = 0.0;
    if (zone == 0 || zone->points == 0 || original == 0 || freedom == 0 || point < 0 ||
        (uint32_t)point >= zone->count || !isfinite(distance))
        return 0;
    if (reference != 0) {
        if (reference_original == 0 || reference_point < 0 ||
            (uint32_t)reference_point > reference->count + 3u)
            return 0;
        x = reference_original[(size_t)reference_point * 2u];
        y = reference_original[(size_t)reference_point * 2u + 1u];
    }
    x += freedom[0] * distance;
    y += freedom[1] * distance;
    if (!isfinite(x) || !isfinite(y))
        return 0;
    original[(size_t)point * 2u] = zone->points[point].x = x;
    original[(size_t)point * 2u + 1u] = zone->points[point].y = y;
    return 1;
}

int fe_sfnt_truetype_hint_interpolate_coordinate(
    const SfntOutlinePointList *first_zone, const double *first_original, int32_t first_reference,
    const SfntOutlinePointList *second_zone, const double *second_original, int32_t second_reference,
    const SfntOutlinePointList *target_zone, const double *target_original, int32_t point_index,
    const SfntTrueTypeHintVectors *vectors, double *coordinate)
{
    double original_first, original_second, original_point;
    double current_first, current_second;
    double ratio;
    if (first_zone == 0 || second_zone == 0 || target_zone == 0 || vectors == 0 || first_original == 0 ||
        second_original == 0 || target_original == 0 || coordinate == 0 ||
        !fe_sfnt_truetype_hint_vector_coordinate(first_zone, first_reference, vectors->dual_projection,
                                                  first_original, 1, &original_first) ||
        !fe_sfnt_truetype_hint_vector_coordinate(second_zone, second_reference, vectors->dual_projection,
                                                  second_original, 1, &original_second) ||
        !fe_sfnt_truetype_hint_vector_coordinate(target_zone, point_index, vectors->dual_projection,
                                                  target_original, 1, &original_point) ||
        !fe_sfnt_truetype_hint_vector_coordinate(first_zone, first_reference, vectors->projection, 0, 0,
                                                  &current_first) ||
        !fe_sfnt_truetype_hint_vector_coordinate(second_zone, second_reference, vectors->projection, 0, 0,
                                                  &current_second) ||
        !isfinite(original_first) || !isfinite(original_second))
        return 0;
    if (original_first == original_second) {
        *coordinate = current_first + original_point - original_first;
        return isfinite(*coordinate);
    }
    ratio = (original_point - original_first) / (original_second - original_first);
    *coordinate = current_first + ratio * (current_second - current_first);
    return isfinite(*coordinate);
}

int fe_sfnt_truetype_hint_round_point(SfntOutlinePointList *points, int32_t point_index, int axis,
                                       double ppem, double units_per_em, int round_mode, int custom_round,
                                       double period, double phase, double threshold)
{
    double *coordinate;
    double scaled;
    if (points == 0 || point_index < 0 || axis < 0 || axis > 1 || !(ppem > 0.0) || !(units_per_em > 0.0) ||
        (uint32_t)point_index > points->count + 3u)
        return 0;
    if ((uint32_t)point_index < points->count)
        coordinate = axis == 0 ? &points->points[point_index].x : &points->points[point_index].y;
    else {
        uint32_t index = (uint32_t)point_index - points->count;
        coordinate = &points->phantom_points[index][axis];
    }
    scaled = *coordinate * ppem * 64.0 / units_per_em;
    scaled = fe_sfnt_truetype_hint_round(scaled, round_mode, custom_round, period, phase, threshold);
    return fe_sfnt_truetype_hint_set_point(points, point_index, axis, scaled * units_per_em / (ppem * 64.0));
}
