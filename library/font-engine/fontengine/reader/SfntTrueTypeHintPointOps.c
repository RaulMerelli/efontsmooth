#include "fontengine/reader/SfntTrueTypeHintPointOps.h"

#include "fontengine/reader/SfntTrueTypeHintPoint.h"
#include "fontengine/reader/SfntTrueTypeHintMath.h"
#include "fontengine/reader/SfntTrueTypeHintIup.h"
#include "fontengine/reader/SfntTrueTypeHintIntersect.h"
#include "fontengine/reader/SfntTrueTypeHintRelative.h"
#include "fontengine/reader/SfntTrueTypeHintRound.h"
#include "fontengine/reader/SfntTrueTypeHintDelta.h"

#include <math.h>

int fe_sfnt_truetype_hint_is_point_opcode(unsigned char opcode)
{
    return opcode == 0x0fu || opcode == 0x17u || opcode == 0x27u || opcode == 0x29u || opcode == 0x2eu ||
           opcode == 0x2fu || (opcode >= 0x46u && opcode <= 0x4au) || (opcode >= 0x30u && opcode <= 0x35u) ||
           opcode == 0x38u || opcode == 0x39u || opcode == 0x3cu || opcode == 0x3au || opcode == 0x3bu ||
           opcode == 0x3eu || opcode == 0x3fu || (opcode >= 0x80u && opcode <= 0x82u) || opcode == 0x36u ||
           opcode == 0x37u || opcode >= 0xc0u;
}

static int hint_point_pop(int32_t *stack, uint32_t *count, int32_t *value)
{
    if (*count == 0u)
        return 0;
    *value = stack[--*count];
    return 1;
}

static int hint_point_reference_shift(SfntOutlinePointList *points, int32_t reference_index,
                                      const SfntTrueTypeHintVectors *vectors,
                                      const double *original_points, double *shift)
{
    double current, original;
    int32_t current_fixed, original_fixed;
    if (vectors == 0 || shift == 0 ||
        !fe_sfnt_truetype_hint_vector_coordinate(points, reference_index, vectors->projection, 0, 0,
                                                  &current) ||
        !fe_sfnt_truetype_hint_vector_coordinate(points, reference_index, vectors->projection,
                                                  original_points, 1, &original) ||
        !fe_sfnt_truetype_hint_scale_design_units(current, points->ppem, points->units_per_em,
                                                   &current_fixed) ||
        !fe_sfnt_truetype_hint_scale_design_units(original, points->ppem, points->units_per_em,
                                                   &original_fixed))
        return 0;
    *shift = ((double)current_fixed - (double)original_fixed) * points->units_per_em / (points->ppem * 64.0);
    return isfinite(*shift);
}

static int hint_point_f26_value(double coordinate, double ppem, double units_per_em, int32_t *value)
{
    double scaled = coordinate * ppem * 64.0 / units_per_em;
    if (value == 0 || !isfinite(scaled) || scaled < -2147483648.0 || scaled > 2147483647.0)
        return 0;
    scaled = scaled >= 0.0 ? floor(scaled + 0.5) : ceil(scaled - 0.5);
    if (scaled < -2147483648.0 || scaled > 2147483647.0)
        return 0;
    *value = (int32_t)scaled;
    return 1;
}

FontEngineStatus fe_sfnt_truetype_hint_point_opcode(
    SfntOutlinePointList *points, SfntOutlinePointList *twilight,
    const SfntTrueTypeHintVectors *vectors, int zp0, int zp1, int zp2, unsigned char opcode,
    unsigned program_stage, int axis, double ppem, double units_per_em, int round_mode, int custom_round,
    double period, double phase, double threshold, int32_t *stack, uint32_t *stack_count,
    uint32_t stack_capacity, int32_t *cvt, uint32_t cvt_count, int32_t *rp0, int32_t *rp1, int32_t *rp2,
    uint32_t *loop, const double *original_points, int32_t minimum_distance, int32_t single_width_value,
    int32_t single_width_cut_in, int32_t control_value_cut_in, int auto_flip, unsigned char *touched,
    double *original_twilight, unsigned char *twilight_touched, const uint16_t *contour_ends,
    uint32_t contour_count)
{
    int32_t point_index, cvt_index, count, low_point, high_point;
    SfntOutlinePointList *operation_points, *reference_zone;
    const double *operation_original;
    unsigned char *operation_touched;
    uint32_t operation_limit;
    double position, reference, shift;
    uint32_t index;
    if (opcode == 0x0fu) {
        return fe_sfnt_truetype_hint_intersect_opcode(points, twilight, zp0, zp1, zp2, stack, stack_count,
                                                       touched, twilight_touched);
    } else if (opcode == 0x17u) {
        if (!hint_point_pop(stack, stack_count, &count) || count < 0)
            return FONT_ENGINE_INVALID_FONT;
        *loop = (uint32_t)count;
    } else if (opcode == 0x27u) {
        int32_t first_point, second_point;
        double first_position, second_position, midpoint;
        SfntOutlinePointList *first_zone = zp1 == 0 ? twilight : points;
        SfntOutlinePointList *second_zone = zp0 == 0 ? twilight : points;
        unsigned char *first_touched = zp1 == 0 ? twilight_touched : touched;
        unsigned char *second_touched = zp0 == 0 ? twilight_touched : touched;
        uint32_t first_limit = first_zone->count + (zp1 == 0 ? 0u : 4u);
        uint32_t second_limit = second_zone->count + (zp0 == 0 ? 0u : 4u);
        if (vectors == 0 || !hint_point_pop(stack, stack_count, &first_point) ||
            !hint_point_pop(stack, stack_count, &second_point) || first_point < 0 || second_point < 0 ||
            (uint32_t)first_point >= first_limit || (uint32_t)second_point >= second_limit ||
            !fe_sfnt_truetype_hint_vector_coordinate(first_zone, first_point, vectors->projection, 0, 0,
                                                      &first_position) ||
            !fe_sfnt_truetype_hint_vector_coordinate(second_zone, second_point, vectors->projection, 0, 0,
                                                      &second_position))
            return FONT_ENGINE_INVALID_FONT;
        midpoint = (first_position + second_position) * 0.5;
        if (!fe_sfnt_truetype_hint_set_projected_coordinate(first_zone, first_point, vectors->projection,
                                                             vectors->freedom, midpoint, first_touched) ||
            !fe_sfnt_truetype_hint_set_projected_coordinate(second_zone, second_point, vectors->projection,
                                                             vectors->freedom, midpoint, second_touched))
            return FONT_ENGINE_INVALID_FONT;
    } else if (opcode == 0x46u || opcode == 0x47u) {
        int32_t value;
        operation_points = zp2 == 0 ? twilight : points;
        operation_original = zp2 == 0 ? original_twilight : original_points;
        operation_limit = operation_points->count + (zp2 == 0 ? 0u : 4u);
        if (!hint_point_pop(stack, stack_count, &point_index) || *stack_count >= stack_capacity)
            return FONT_ENGINE_INVALID_FONT;
        if (point_index < 0 || (uint32_t)point_index >= operation_limit)
            value = 0;
        else if (vectors == 0 ||
                 !fe_sfnt_truetype_hint_vector_coordinate(operation_points, point_index,
                                                           opcode == 0x47u ? vectors->dual_projection
                                                                           : vectors->projection,
                                                           operation_original, opcode == 0x47u, &position) ||
                 !hint_point_f26_value(position, ppem, units_per_em, &value))
            return FONT_ENGINE_INVALID_FONT;
        stack[(*stack_count)++] = value;
    } else if (opcode == 0x48u) {
        operation_points = zp2 == 0 ? twilight : points;
        operation_touched = zp2 == 0 ? twilight_touched : touched;
        operation_limit = operation_points->count + (zp2 == 0 ? 0u : 4u);
        if (!hint_point_pop(stack, stack_count, &count) || !hint_point_pop(stack, stack_count, &point_index))
            return FONT_ENGINE_INVALID_FONT;
        if (point_index < 0 || (uint32_t)point_index >= operation_limit)
            return FONT_ENGINE_OK;
        if (vectors == 0)
            return FONT_ENGINE_INVALID_FONT;
        position = (double)count * units_per_em / (ppem * 64.0);
        /* SCFS explicitly sets the projected point coordinate; LCD IUP compatibility must not discard it. */
        if (!fe_sfnt_truetype_hint_set_projected_coordinate_explicit(operation_points, point_index,
                                                                      vectors->projection, vectors->freedom,
                                                                      position, operation_touched))
            return FONT_ENGINE_INVALID_FONT;
        if (zp2 == 0) {
            if (original_twilight == 0)
                return FONT_ENGINE_INVALID_FONT;
            original_twilight[(size_t)point_index * 2u] = operation_points->points[point_index].x;
            original_twilight[(size_t)point_index * 2u + 1u] = operation_points->points[point_index].y;
        }
    } else if (opcode == 0x49u || opcode == 0x4au) {
        int32_t first_point, second_point, value;
        double first_position, second_position;
        SfntOutlinePointList *first_zone = zp1 == 0 ? twilight : points;
        SfntOutlinePointList *second_zone = zp0 == 0 ? twilight : points;
        const double *first_original = zp1 == 0 ? original_twilight : original_points;
        const double *second_original = zp0 == 0 ? original_twilight : original_points;
        uint32_t first_limit = first_zone->count + (zp1 == 0 ? 0u : 4u);
        uint32_t second_limit = second_zone->count + (zp0 == 0 ? 0u : 4u);
        if (!hint_point_pop(stack, stack_count, &first_point) ||
            !hint_point_pop(stack, stack_count, &second_point) || *stack_count >= stack_capacity)
            return FONT_ENGINE_INVALID_FONT;
        if (first_point < 0 || second_point < 0 || (uint32_t)first_point >= first_limit ||
            (uint32_t)second_point >= second_limit)
            value = 0;
        else if (vectors == 0 ||
                 !fe_sfnt_truetype_hint_vector_coordinate(
                     first_zone, first_point,
                     opcode == 0x4au ? vectors->dual_projection : vectors->projection, first_original,
                     opcode == 0x4au, &first_position) ||
                 !fe_sfnt_truetype_hint_vector_coordinate(
                     second_zone, second_point,
                     opcode == 0x4au ? vectors->dual_projection : vectors->projection, second_original,
                     opcode == 0x4au, &second_position) ||
                 !hint_point_f26_value(second_position - first_position, ppem, units_per_em, &value))
            return FONT_ENGINE_INVALID_FONT;
        stack[(*stack_count)++] = value;
    } else if (opcode == 0x29u) {
        operation_points = zp0 == 0 ? twilight : points;
        operation_touched = zp0 == 0 ? twilight_touched : touched;
        operation_limit = operation_points->count + (zp0 == 0 ? 0u : 4u);
        if (!hint_point_pop(stack, stack_count, &point_index) || point_index < 0 ||
            (uint32_t)point_index >= operation_limit || operation_touched == 0)
            return FONT_ENGINE_INVALID_FONT;
        if (vectors == 0)
            return FONT_ENGINE_INVALID_FONT;
        if (fabs(vectors->freedom[0]) > 1e-12)
            operation_touched[(uint32_t)point_index] = 0u;
        if (fabs(vectors->freedom[1]) > 1e-12)
            operation_touched[(size_t)operation_points->count + 4u + (uint32_t)point_index] = 0u;
    } else if (opcode == 0x2eu || opcode == 0x2fu) {
        operation_points = zp0 == 0 ? twilight : points;
        operation_original = zp0 == 0 ? original_twilight : original_points;
        operation_touched = zp0 == 0 ? twilight_touched : touched;
        operation_limit = operation_points->count + (zp0 == 0 ? 0u : 4u);
        if (!hint_point_pop(stack, stack_count, &point_index))
            return FONT_ENGINE_INVALID_FONT;
        if (point_index < 0 || (uint32_t)point_index >= operation_limit) {
            *rp0 = *rp1 = point_index;
            return FONT_ENGINE_OK;
        }
        if (vectors == 0)
            return FONT_ENGINE_INVALID_FONT;
        if (opcode == 0x2fu) {
            if (!fe_sfnt_truetype_hint_vector_coordinate(operation_points, point_index, vectors->projection,
                                                          0, 0, &position) ||
                !hint_point_f26_value(position, ppem, units_per_em, &count))
                return FONT_ENGINE_INVALID_FONT;
            position =
                fe_sfnt_truetype_hint_native_x(points, vectors)
                    ? (double)count
                    : fe_sfnt_truetype_hint_round(count, round_mode, custom_round, period, phase, threshold);
            position *= units_per_em / (ppem * 64.0);
            if (!fe_sfnt_truetype_hint_set_projected_coordinate(operation_points, point_index,
                                                                 vectors->projection, vectors->freedom,
                                                                 position, operation_touched))
                return FONT_ENGINE_INVALID_FONT;
        } else if (!fe_sfnt_truetype_hint_touch_vector(operation_points, point_index, vectors->freedom,
                                                        operation_touched))
            return FONT_ENGINE_INVALID_FONT;
        *rp0 = *rp1 = point_index;
    } else if (opcode == 0x3eu || opcode == 0x3fu) {
        operation_points = zp0 == 0 ? twilight : points;
        operation_original = zp0 == 0 ? original_twilight : original_points;
        operation_touched = zp0 == 0 ? twilight_touched : touched;
        operation_limit = operation_points->count + (zp0 == 0 ? 0u : 4u);
        if (!hint_point_pop(stack, stack_count, &cvt_index) ||
            !hint_point_pop(stack, stack_count, &point_index))
            return FONT_ENGINE_INVALID_FONT;
        if (point_index < 0 || cvt_index < 0 || (uint32_t)point_index >= operation_limit ||
            (uint32_t)cvt_index >= cvt_count) {
            *rp0 = *rp1 = point_index;
            return FONT_ENGINE_OK;
        }
        if (vectors == 0 || !(ppem > 0.0) || !(units_per_em > 0.0))
            return FONT_ENGINE_INVALID_FONT;
        position = (double)cvt[cvt_index];
        if (zp0 == 0) {
            if (!fe_sfnt_truetype_hint_init_twilight(operation_points, original_twilight, point_index, 0, 0,
                                                      0, vectors->freedom,
                                                      position * units_per_em / (ppem * 64.0)))
                return FONT_ENGINE_INVALID_FONT;
        }
        if (opcode == 0x3fu) {
            double original_position;
            if (!fe_sfnt_truetype_hint_vector_coordinate(operation_points, point_index, vectors->projection,
                                                          0, 0, &original_position))
                return FONT_ENGINE_INVALID_FONT;
            original_position *= ppem * 64.0 / units_per_em;
            if (zp0 != 0 &&
                fabs(position - original_position) > (fe_sfnt_truetype_hint_native_x(points, vectors)
                                                          ? (double)control_value_cut_in / 16.0
                                                          : (double)control_value_cut_in))
                position = original_position;
            if (round_mode != 5 && !fe_sfnt_truetype_hint_native_x(points, vectors))
                position = fe_sfnt_truetype_hint_round(position, round_mode, custom_round, period, phase,
                                                        threshold);
        }
        position *= units_per_em / (ppem * 64.0);
        if (!fe_sfnt_truetype_hint_set_projected_coordinate(operation_points, point_index,
                                                             vectors->projection, vectors->freedom, position,
                                                             operation_touched))
            return FONT_ENGINE_INVALID_FONT;
        *rp0 = *rp1 = point_index;
    } else if (opcode == 0x80u) {
        operation_points = zp0 == 0 ? twilight : points;
        for (index = 0u; index < *loop; ++index) {
            if (!hint_point_pop(stack, stack_count, &point_index))
                return FONT_ENGINE_INVALID_FONT;
            if (point_index < 0 || (uint32_t)point_index >= operation_points->count)
                continue;
            operation_points->points[point_index].on_curve =
                (unsigned char)!operation_points->points[point_index].on_curve;
        }
        *loop = 1u;
    } else if (opcode == 0x81u || opcode == 0x82u) {
        operation_points = zp0 == 0 ? twilight : points;
        if (!hint_point_pop(stack, stack_count, &high_point) ||
            !hint_point_pop(stack, stack_count, &low_point))
            return FONT_ENGINE_INVALID_FONT;
        if (low_point < 0 || high_point < low_point || (uint32_t)high_point >= operation_points->count)
            return FONT_ENGINE_OK;
        for (index = (uint32_t)low_point; index <= (uint32_t)high_point; ++index)
            operation_points->points[index].on_curve = (unsigned char)(opcode == 0x81u);
    } else if (opcode == 0x38u) {
        return fe_sfnt_truetype_hint_shpix(
            points, twilight, vectors, zp2, ppem, units_per_em, stack, stack_count, loop, touched,
            twilight_touched,
            fe_sfnt_truetype_hint_shpix_compatibility(points, vectors, zp2, program_stage));
    } else if (opcode == 0x3au || opcode == 0x3bu) {
        SfntOutlinePointList *reference_points = zp0 == 0 ? twilight : points;
        operation_points = zp1 == 0 ? twilight : points;
        operation_touched = zp1 == 0 ? twilight_touched : touched;
        operation_limit = operation_points->count + (zp1 == 0 ? 0u : 4u);
        if (!hint_point_pop(stack, stack_count, &count) || !hint_point_pop(stack, stack_count, &point_index))
            return FONT_ENGINE_INVALID_FONT;
        if (point_index < 0 || (uint32_t)point_index >= operation_limit || *rp0 < 0 ||
            (uint32_t)*rp0 >= reference_points->count + (zp0 == 0 ? 0u : 4u))
            return FONT_ENGINE_OK;
        if (vectors == 0 || !fe_sfnt_truetype_hint_vector_coordinate(reference_points, *rp0,
                                                                      vectors->projection, 0, 0, &reference))
            return FONT_ENGINE_INVALID_FONT;
        if (zp1 == 0 && !fe_sfnt_truetype_hint_init_twilight(
                            operation_points, original_twilight, point_index, reference_points,
                            zp0 == 0 ? original_twilight : original_points, *rp0, vectors->freedom,
                            (double)count * units_per_em / (ppem * 64.0)))
            return FONT_ENGINE_INVALID_FONT;
        position = reference + (double)count * units_per_em / (ppem * 64.0);
        if (!fe_sfnt_truetype_hint_set_projected_coordinate(operation_points, point_index,
                                                             vectors->projection, vectors->freedom, position,
                                                             operation_touched))
            return FONT_ENGINE_INVALID_FONT;
        *rp1 = *rp0;
        *rp2 = point_index;
        if (opcode == 0x3bu)
            *rp0 = point_index;
    } else if (opcode >= 0xc0u) {
        return fe_sfnt_truetype_hint_relative_opcode(
            points, twilight, vectors, zp0, zp1, opcode, ppem, units_per_em, round_mode, custom_round, period,
            phase, threshold, stack, stack_count, cvt, cvt_count, rp0, rp1, rp2, original_points,
            original_twilight, minimum_distance, single_width_value, single_width_cut_in,
            control_value_cut_in, auto_flip, touched, twilight_touched);
    } else if (opcode == 0x30u || opcode == 0x31u) {
        int iup_axis = opcode == 0x30u ? 1 : 0;
        SfntOutlinePointList *iup_zone = zp2 == 0 ? twilight : points;
        if (points->hint_compatibility && points->hint_iup_mask == 3u)
            return FONT_ENGINE_OK;
        if (zp2 == 0)
            return FONT_ENGINE_OK;
        points->hint_iup_mask |= (unsigned char)(1u << iup_axis);
        if (!fe_sfnt_truetype_hint_iup(iup_zone, iup_axis, original_points, touched, contour_ends,
                                        contour_count))
            return FONT_ENGINE_INVALID_FONT;
    } else if (opcode == 0x39u) {
        SfntOutlinePointList *first_zone = zp0 == 0 ? twilight : points;
        SfntOutlinePointList *second_zone = zp1 == 0 ? twilight : points;
        SfntOutlinePointList *target_zone = zp2 == 0 ? twilight : points;
        const double *first_original = zp0 == 0 ? original_twilight : original_points;
        const double *second_original = zp1 == 0 ? original_twilight : original_points;
        const double *target_original = zp2 == 0 ? original_twilight : original_points;
        unsigned char *target_touched = zp2 == 0 ? twilight_touched : touched;
        uint32_t first_limit = first_zone->count + (zp0 == 0 ? 0u : 4u);
        uint32_t second_limit = second_zone->count + (zp1 == 0 ? 0u : 4u);
        uint32_t target_limit = target_zone->count + (zp2 == 0 ? 0u : 4u);
        int second_reference_valid = *rp2 >= 0 && (uint32_t)*rp2 < second_limit;
        if (vectors == 0 || (*loop != 0u && target_touched == 0))
            return FONT_ENGINE_INVALID_FONT;
        if (*rp1 < 0 || (uint32_t)*rp1 >= first_limit) {
            for (index = 0u; index < *loop; ++index)
                if (!hint_point_pop(stack, stack_count, &point_index))
                    return FONT_ENGINE_INVALID_FONT;
            *loop = 1u;
            return FONT_ENGINE_OK;
        }
        for (index = 0u; index < *loop; ++index) {
            int interpolated;
            if (!hint_point_pop(stack, stack_count, &point_index))
                return FONT_ENGINE_INVALID_FONT;
            if (point_index < 0 || (uint32_t)point_index >= target_limit)
                continue;
            if (second_reference_valid)
                interpolated = fe_sfnt_truetype_hint_interpolate_coordinate(
                    first_zone, first_original, *rp1, second_zone, second_original, *rp2, target_zone,
                    target_original, point_index, vectors, &position);
            else
                interpolated = fe_sfnt_truetype_hint_interpolate_coordinate(
                    first_zone, first_original, *rp1, first_zone, first_original, *rp1, target_zone,
                    target_original, point_index, vectors, &position);
            if (!interpolated || !fe_sfnt_truetype_hint_set_projected_coordinate(
                                     target_zone, point_index, vectors->projection, vectors->freedom,
                                     position, target_touched))
                return FONT_ENGINE_INVALID_FONT;
        }
        *loop = 1u;
    } else if (opcode == 0x32u || opcode == 0x33u) {
        int32_t reference_index = opcode == 0x32u ? *rp2 : *rp1;
        int reference_zone = opcode == 0x32u ? zp1 : zp0;
        SfntOutlinePointList *reference_points = reference_zone == 0 ? twilight : points;
        const double *reference_original = reference_zone == 0 ? original_twilight : original_points;
        SfntOutlinePointList *target = zp2 == 0 ? twilight : points;
        unsigned char *target_touched = zp2 == 0 ? twilight_touched : touched;
        uint32_t target_limit = target->count + (zp2 == 0 ? 0u : 4u);
        uint32_t reference_limit = reference_points->count + (reference_zone == 0 ? 0u : 4u);
        double reference_shift;
        if (reference_index < 0 || (uint32_t)reference_index >= reference_limit) {
            for (index = 0u; index < *loop; ++index)
                if (!hint_point_pop(stack, stack_count, &point_index))
                    return FONT_ENGINE_INVALID_FONT;
            *loop = 1u;
            return FONT_ENGINE_OK;
        }
        if ((target_limit != 0u && target_touched == 0) ||
            !hint_point_reference_shift(reference_points, reference_index, vectors, reference_original,
                                        &reference_shift))
            return FONT_ENGINE_INVALID_FONT;
        for (index = 0u; index < *loop; ++index) {
            if (!hint_point_pop(stack, stack_count, &point_index))
                return FONT_ENGINE_INVALID_FONT;
            if (point_index < 0 || (uint32_t)point_index >= target_limit ||
                (reference_zone == zp2 && point_index == reference_index))
                continue;
            if (!fe_sfnt_truetype_hint_vector_coordinate(target, point_index, vectors->projection, 0, 0,
                                                          &position) ||
                !fe_sfnt_truetype_hint_set_projected_coordinate(target, point_index, vectors->projection,
                                                                 vectors->freedom, position + reference_shift,
                                                                 target_touched))
                return FONT_ENGINE_INVALID_FONT;
        }
        *loop = 1u;
    } else if (opcode == 0x34u || opcode == 0x35u) {
        uint32_t first = 0u, last, contour;
        int32_t reference_index = opcode == 0x34u ? *rp2 : *rp1;
        int reference_zone = opcode == 0x34u ? zp1 : zp0;
        SfntOutlinePointList *reference_points = reference_zone == 0 ? twilight : points;
        SfntOutlinePointList *target = zp2 == 0 ? twilight : points;
        const double *reference_original = reference_zone == 0 ? original_twilight : original_points;
        unsigned char *target_touched = zp2 == 0 ? twilight_touched : touched;
        double reference_shift;
        if (!hint_point_pop(stack, stack_count, &count) || count < 0 ||
            (zp2 == 0 ? count != 0 : (uint32_t)count >= contour_count) || (zp2 != 0 && contour_ends == 0) ||
            !hint_point_reference_shift(reference_points, reference_index, vectors, reference_original,
                                        &reference_shift))
            return FONT_ENGINE_INVALID_FONT;
        if (zp2 == 0) {
            last = target->count;
        } else {
            for (contour = 0u; contour < (uint32_t)count; ++contour) {
                if (contour_ends[contour] < first || contour_ends[contour] >= target->count)
                    return FONT_ENGINE_INVALID_FONT;
                first = (uint32_t)contour_ends[contour] + 1u;
            }
            if (contour_ends[count] < first || contour_ends[count] >= target->count)
                return FONT_ENGINE_INVALID_FONT;
            last = (uint32_t)contour_ends[count] + 1u;
        }
        for (index = first; index < last; ++index) {
            if (target == reference_points && (int32_t)index == reference_index)
                continue;
            if (!fe_sfnt_truetype_hint_vector_coordinate(target, (int32_t)index, vectors->projection, 0, 0,
                                                          &position) ||
                !fe_sfnt_truetype_hint_set_projected_coordinate(target, (int32_t)index, vectors->projection,
                                                                 vectors->freedom, position + reference_shift,
                                                                 target_touched))
                return FONT_ENGINE_INVALID_FONT;
        }
    } else if (opcode == 0x36u || opcode == 0x37u) {
        int32_t zone;
        int reference_zone = opcode == 0x36u ? zp1 : zp0;
        int32_t reference_index = opcode == 0x36u ? *rp2 : *rp1;
        SfntOutlinePointList *reference_points = reference_zone == 0 ? twilight : points;
        const double *reference_original = reference_zone == 0 ? original_twilight : original_points;
        SfntOutlinePointList *target;
        double reference_shift;
        if (!hint_point_pop(stack, stack_count, &zone) || (zone != 0 && zone != 1) ||
            !hint_point_reference_shift(reference_points, reference_index, vectors, reference_original,
                                        &reference_shift))
            return FONT_ENGINE_INVALID_FONT;
        target = zone == 0 ? twilight : points;
        /* SHZ excludes phantom points and does not mark points as touched. */
        for (index = 0u; index < target->count; ++index) {
            if (target == reference_points && (int32_t)index == reference_index)
                continue;
            if (!fe_sfnt_truetype_hint_vector_coordinate(target, (int32_t)index, vectors->projection, 0, 0,
                                                          &position) ||
                !fe_sfnt_truetype_hint_set_projected_coordinate(target, (int32_t)index, vectors->projection,
                                                                 vectors->freedom, position + reference_shift,
                                                                 0))
                return FONT_ENGINE_INVALID_FONT;
        }
    } else if (opcode == 0x3cu) {
        operation_points = zp1 == 0 ? twilight : points;
        operation_touched = zp1 == 0 ? twilight_touched : touched;
        operation_limit = operation_points->count + (zp1 == 0 ? 0u : 4u);
        reference_zone = zp0 == 0 ? twilight : points;
        if (vectors == 0)
            return FONT_ENGINE_INVALID_FONT;
        if (*rp0 < 0 || (uint32_t)*rp0 >= reference_zone->count + (zp0 == 0 ? 0u : 4u)) {
            for (index = 0u; index < *loop; ++index)
                if (!hint_point_pop(stack, stack_count, &point_index))
                    return FONT_ENGINE_INVALID_FONT;
            *loop = 1u;
            return FONT_ENGINE_OK;
        }
        if (!fe_sfnt_truetype_hint_vector_coordinate(reference_zone, *rp0, vectors->projection, 0, 0,
                                                      &reference))
            return FONT_ENGINE_INVALID_FONT;
        for (index = 0u; index < *loop; ++index) {
            if (!hint_point_pop(stack, stack_count, &point_index))
                return FONT_ENGINE_INVALID_FONT;
            if (point_index < 0 || (uint32_t)point_index >= operation_limit)
                continue;
            if (!fe_sfnt_truetype_hint_set_projected_coordinate(operation_points, point_index,
                                                                 vectors->projection, vectors->freedom,
                                                                 reference, operation_touched))
                return FONT_ENGINE_INVALID_FONT;
        }
        *loop = 1u;
    } else
        return FONT_ENGINE_UNSUPPORTED;
    return FONT_ENGINE_OK;
}
