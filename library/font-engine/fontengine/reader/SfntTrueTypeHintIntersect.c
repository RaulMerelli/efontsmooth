#include "fontengine/reader/SfntTrueTypeHintIntersect.h"

#include "fontengine/reader/SfntTrueTypeHintPoint.h"

#include <math.h>

static int hint_intersect_pop(int32_t *stack, uint32_t *count, int32_t *value)
{
    if (stack == 0 || count == 0 || value == 0 || *count == 0u)
        return 0;
    *value = stack[--*count];
    return 1;
}

static int hint_intersect_points(SfntOutlinePointList *target,
                                 SfntOutlinePointList *zone_a,
                                 SfntOutlinePointList *zone_b,
                                 int32_t point_index, int32_t a0, int32_t a1,
                                 int32_t b0, int32_t b1, unsigned char *touched)
{
    double ax0, ay0, ax1, ay1, bx0, by0, bx1, by1;
    double adx, ady, bdx, bdy, denominator, dot_product, parameter, x, y;
    if (!fe_sfnt_truetype_hint_get_point(zone_a, a0, 0, &ax0) ||
        !fe_sfnt_truetype_hint_get_point(zone_a, a0, 1, &ay0) ||
        !fe_sfnt_truetype_hint_get_point(zone_a, a1, 0, &ax1) ||
        !fe_sfnt_truetype_hint_get_point(zone_a, a1, 1, &ay1) ||
        !fe_sfnt_truetype_hint_get_point(zone_b, b0, 0, &bx0) ||
        !fe_sfnt_truetype_hint_get_point(zone_b, b0, 1, &by0) ||
        !fe_sfnt_truetype_hint_get_point(zone_b, b1, 0, &bx1) ||
        !fe_sfnt_truetype_hint_get_point(zone_b, b1, 1, &by1))
        return 0;
    adx = ax1 - ax0;
    ady = ay1 - ay0;
    bdx = bx1 - bx0;
    bdy = by1 - by0;
    denominator = adx * bdy - ady * bdx;
    dot_product = adx * bdx + ady * bdy;
    if (!isfinite(denominator) || !isfinite(dot_product))
        return 0;
    /* ISECT uses the midpoint for lines separated by about three degrees or less. */
    if (19.0 * fabs(denominator) <= fabs(dot_product)) {
        x = (ax0 + ax1 + bx0 + bx1) * 0.25;
        y = (ay0 + ay1 + by0 + by1) * 0.25;
    } else {
        parameter = ((bx0 - ax0) * bdy - (by0 - ay0) * bdx) / denominator;
        x = ax0 + parameter * adx;
        y = ay0 + parameter * ady;
    }
    if (!isfinite(x) || !isfinite(y) ||
        !fe_sfnt_truetype_hint_set_point(target, point_index, 0, x) ||
        !fe_sfnt_truetype_hint_set_point(target, point_index, 1, y))
        return 0;
    if (touched != 0) {
        size_t stride = (size_t)target->count + 4u;
        touched[(uint32_t)point_index] = 1u;
        touched[stride + (uint32_t)point_index] = 1u;
    }
    return 1;
}

FontEngineStatus fe_sfnt_truetype_hint_intersect_opcode(
    SfntOutlinePointList *points, SfntOutlinePointList *twilight,
    int zp0, int zp1, int zp2, int32_t *stack, uint32_t *stack_count,
    unsigned char *touched, unsigned char *twilight_touched)
{
    int32_t a0, a1, b0, b1, point_index;
    SfntOutlinePointList *target, *zone_a, *zone_b;
    unsigned char *target_touched;
    uint32_t target_limit, zone_a_limit, zone_b_limit;
    if (points == 0 || twilight == 0 || (zp0 != 0 && zp0 != 1) ||
        (zp1 != 0 && zp1 != 1) || (zp2 != 0 && zp2 != 1))
        return FONT_ENGINE_INVALID_FONT;
    target = zp2 == 0 ? twilight : points;
    zone_a = zp1 == 0 ? twilight : points;
    zone_b = zp0 == 0 ? twilight : points;
    target_touched = zp2 == 0 ? twilight_touched : touched;
    target_limit = target->count + (zp2 == 0 ? 0u : 4u);
    zone_a_limit = zone_a->count + (zp1 == 0 ? 0u : 4u);
    zone_b_limit = zone_b->count + (zp0 == 0 ? 0u : 4u);
    if (!hint_intersect_pop(stack, stack_count, &b1) ||
        !hint_intersect_pop(stack, stack_count, &b0) ||
        !hint_intersect_pop(stack, stack_count, &a1) ||
        !hint_intersect_pop(stack, stack_count, &a0) ||
        !hint_intersect_pop(stack, stack_count, &point_index) || target_touched == 0)
        return FONT_ENGINE_INVALID_FONT;
    if (point_index < 0 || a0 < 0 || a1 < 0 || b0 < 0 || b1 < 0 ||
        (uint32_t)point_index >= target_limit || (uint32_t)a0 >= zone_a_limit ||
        (uint32_t)a1 >= zone_a_limit || (uint32_t)b0 >= zone_b_limit ||
        (uint32_t)b1 >= zone_b_limit)
        return FONT_ENGINE_OK;
    if (!hint_intersect_points(target, zone_a, zone_b, point_index, a0, a1, b0, b1,
                               target_touched))
        return FONT_ENGINE_INVALID_FONT;
    return FONT_ENGINE_OK;
}
