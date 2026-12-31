#include "fontengine/reader/SfntTrueTypeHintRelative.h"

#include "fontengine/reader/SfntTrueTypeHintPoint.h"
#include "fontengine/reader/SfntTrueTypeHintRound.h"

#include <math.h>

static int relative_pop(int32_t *stack, uint32_t *stack_count, int32_t *value)
{
    if (stack_count == 0 || *stack_count == 0u)
        return 0;
    *value = stack[--*stack_count];
    return 1;
}

static int relative_point_limit(const SfntOutlinePointList *zone, int twilight_zone,
                                uint32_t *limit)
{
    if (zone == 0 || limit == 0)
        return 0;
    *limit = zone->count + (twilight_zone ? 0u : 4u);
    return *limit >= zone->count;
}

FontEngineStatus fe_sfnt_truetype_hint_relative_opcode(
    SfntOutlinePointList *points, SfntOutlinePointList *twilight,
    const SfntTrueTypeHintVectors *vectors, int zp0, int zp1, unsigned char opcode,
    double ppem, double units_per_em, int round_mode, int custom_round,
    double period, double phase, double threshold, int32_t *stack, uint32_t *stack_count,
    int32_t *cvt, uint32_t cvt_count, int32_t *rp0, int32_t *rp1, int32_t *rp2,
    const double *original_points, double *original_twilight, int32_t minimum_distance,
    int32_t single_width_value, int32_t single_width_cut_in, int32_t control_value_cut_in,
    int auto_flip, unsigned char *touched, unsigned char *twilight_touched)
{
    SfntOutlinePointList *reference_zone;
    SfntOutlinePointList *target_zone;
    const double *reference_original;
    const double *target_original;
    unsigned char *target_touched;
    uint32_t reference_limit, target_limit;
    int32_t point_index, cvt_index = 0;
    double reference, original_point, original_reference, distance, magnitude, position, cvt_distance;
    int is_mirp, cleartype_x;
    if (points == 0 || twilight == 0 || vectors == 0 || stack == 0 || stack_count == 0 ||
        rp0 == 0 || rp1 == 0 || rp2 == 0 || (zp0 != 0 && zp0 != 1) || (zp1 != 0 && zp1 != 1) ||
        (opcode < 0xc0u) || !(ppem > 0.0) || !(units_per_em > 0.0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    is_mirp = opcode >= 0xe0u;
    cleartype_x = fe_sfnt_truetype_hint_native_x(points, vectors);
    if (is_mirp && (!relative_pop(stack, stack_count, &cvt_index) ||
                    !relative_pop(stack, stack_count, &point_index)))
        return FONT_ENGINE_INVALID_FONT;
    if (!is_mirp && !relative_pop(stack, stack_count, &point_index))
        return FONT_ENGINE_INVALID_FONT;
    reference_zone = zp0 == 0 ? twilight : points;
    target_zone = zp1 == 0 ? twilight : points;
    reference_original = zp0 == 0 ? original_twilight : original_points;
    target_original = zp1 == 0 ? original_twilight : original_points;
    target_touched = zp1 == 0 ? twilight_touched : touched;
    if (!relative_point_limit(reference_zone, zp0 == 0, &reference_limit) ||
        !relative_point_limit(target_zone, zp1 == 0, &target_limit))
        return FONT_ENGINE_INVALID_FONT;
    if (point_index < 0 || *rp0 < 0 || (uint32_t)*rp0 >= reference_limit ||
        (uint32_t)point_index >= target_limit ||
        (is_mirp && (cvt_index < -1 ||
         (cvt_index >= 0 && ((uint32_t)cvt_index >= cvt_count || cvt == 0))))) {
        *rp1 = *rp0;
        *rp2 = point_index;
        if ((opcode & 0x10u) != 0u)
            *rp0 = point_index;
        return FONT_ENGINE_OK;
    }
    cvt_distance = is_mirp && cvt_index >= 0 ? (double)cvt[cvt_index] : 0.0;
    if (is_mirp && zp1 == 0) {
        double cvt_units = cvt_distance * units_per_em / (ppem * 64.0);
        if (!fe_sfnt_truetype_hint_init_twilight(target_zone, original_twilight, point_index,
                reference_zone, reference_original, *rp0, vectors->freedom, cvt_units))
            return FONT_ENGINE_INVALID_FONT;
    }
    if (target_original == 0 || reference_original == 0 ||
        !fe_sfnt_truetype_hint_vector_coordinate(reference_zone, *rp0, vectors->projection,
                                                  0, 0, &reference) ||
        !fe_sfnt_truetype_hint_vector_coordinate(target_zone, point_index, vectors->dual_projection,
                                                  target_original, 1, &original_point) ||
        !fe_sfnt_truetype_hint_vector_coordinate(reference_zone, *rp0, vectors->dual_projection,
                                                  reference_original, 1, &original_reference))
        return FONT_ENGINE_INVALID_FONT;
    distance = (original_point - original_reference) * ppem * 64.0 / units_per_em;
    if (!isfinite(distance))
        return FONT_ENGINE_INVALID_FONT;
    if (is_mirp) {
        magnitude = fabs(cvt_distance - (double)single_width_value);
        if (single_width_cut_in > 0 && magnitude < (double)single_width_cut_in)
            cvt_distance = cvt_distance < 0.0 ? -(double)single_width_value
                                               : (double)single_width_value;
        if (auto_flip && ((cvt_distance < 0.0) != (distance < 0.0)))
            cvt_distance = -cvt_distance;
        if ((opcode & 0x04u) != 0u && zp0 == zp1 &&
            fabs(cvt_distance - distance) > (cleartype_x ? (double)control_value_cut_in / 16.0
                                                         : (double)control_value_cut_in))
            cvt_distance = distance;
        if ((opcode & 0x04u) != 0u && !cleartype_x)
            cvt_distance = fe_sfnt_truetype_hint_round(cvt_distance, round_mode, custom_round, period, phase, threshold);
        if ((opcode & 0x08u) != 0u) {
            double minimum = minimum_distance * (cleartype_x ? 0.5 : 1.0);
            if (distance >= 0.0 && cvt_distance < minimum)
                cvt_distance = minimum;
            else if (distance < 0.0 && cvt_distance > -minimum)
                cvt_distance = -minimum;
        }
        distance = cvt_distance;
    } else {
        if (single_width_cut_in > 0 && fabs(distance - (double)single_width_value) < single_width_cut_in)
            distance = distance < 0.0 ? -(double)single_width_value : (double)single_width_value;
        if ((opcode & 0x04u) != 0u && !cleartype_x)
            distance = fe_sfnt_truetype_hint_round(distance, round_mode, custom_round, period, phase, threshold);
        if ((opcode & 0x08u) != 0u) {
            double minimum = minimum_distance * (cleartype_x ? 0.5 : 1.0);
            if (original_point >= original_reference && distance < minimum)
                distance = minimum;
            else if (original_point < original_reference && distance > -minimum)
                distance = -minimum;
        }
    }
    position = reference + distance * units_per_em / (ppem * 64.0);
    if (!fe_sfnt_truetype_hint_set_projected_coordinate(target_zone, point_index, vectors->projection,
                                                         vectors->freedom, position, target_touched))
        return FONT_ENGINE_INVALID_FONT;
    *rp1 = *rp0;
    *rp2 = point_index;
    if ((opcode & 0x10u) != 0u)
        *rp0 = point_index;
    return FONT_ENGINE_OK;
}
