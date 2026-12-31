#include "fontengine/reader/SfntTrueTypeHintDelta.h"

#include "fontengine/reader/SfntTrueTypeHintPoint.h"

#include <math.h>

static int hint_delta_pop(int32_t *stack, uint32_t *stack_count, int32_t *value);

int fe_sfnt_truetype_hint_shpix_compatibility(const SfntOutlinePointList *points,
                                               const SfntTrueTypeHintVectors *vectors, int zp2,
                                               unsigned program_stage)
{
    return program_stage == 3u && points != 0 && vectors != 0 && zp2 != 0 && points->hint_compatibility &&
           !points->hint_native_cleartype &&
           (points->hint_render_flags &
            (FONT_ENGINE_RENDER_CLEARTYPE | FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING)) != 0u &&
           (points->hint_render_flags & FONT_ENGINE_RENDER_LCD_VERTICAL) == 0u &&
           fabs(vectors->projection[1]) < 1e-12 && fabs(vectors->freedom[1]) < 1e-12 &&
           fabs(fabs(vectors->projection[0]) - 1.0) < 1e-12 && fabs(fabs(vectors->freedom[0]) - 1.0) < 1e-12;
}

FontEngineStatus fe_sfnt_truetype_hint_shpix(SfntOutlinePointList *points,
                                                 SfntOutlinePointList *twilight,
                                                 const SfntTrueTypeHintVectors *vectors, int zp2,
                                                 double ppem, double units_per_em, int32_t *stack,
                                                 uint32_t *stack_count, uint32_t *loop,
                                                 unsigned char *touched, unsigned char *twilight_touched,
                                                 int apply_compat_horizontal_x)
{
    SfntOutlinePointList *zone = zp2 == 0 ? twilight : points;
    unsigned char *tags = zp2 == 0 ? twilight_touched : touched;
    int32_t distance, point;
    uint32_t i, limit;
    double shift;
    if (points == 0 || zone == 0 || vectors == 0 || stack == 0 || stack_count == 0 || loop == 0 ||
        !(ppem > 0.0) || !(units_per_em > 0.0) || !hint_delta_pop(stack, stack_count, &distance))
        return FONT_ENGINE_INVALID_FONT;
    limit = zone->count + (zp2 == 0 ? 0u : 4u);
    shift = (double)distance * units_per_em / (ppem * 64.0);
    if (!isfinite(shift))
        return FONT_ENGINE_INVALID_FONT;
    for (i = 0u; i < *loop; ++i) {
        int mode;
        double direction[2];
        if (!hint_delta_pop(stack, stack_count, &point))
            return FONT_ENGINE_INVALID_FONT;
        if (point < 0 || (uint32_t)point >= limit)
            continue;
        mode = apply_compat_horizontal_x
                   ? 1
                   : fe_sfnt_truetype_hint_delta_mode(points, zone, point, tags, vectors->freedom, zp2 == 0);
        if (mode == 0)
            continue;
        direction[0] = mode == 2 ? 0.0 : vectors->freedom[0];
        direction[1] = vectors->freedom[1];
        if (!fe_sfnt_truetype_hint_shift_vector(zone, point, direction, shift, tags))
            return FONT_ENGINE_INVALID_FONT;
    }
    *loop = 1u;
    return FONT_ENGINE_OK;
}

static int hint_delta_pop(int32_t *stack, uint32_t *stack_count, int32_t *value)
{
    if (*stack_count == 0u)
        return 0;
    *value = stack[--*stack_count];
    return 1;
}

static int hint_delta_round_ppem(double ppem, uint32_t *rounded)
{
    double value = floor(ppem + 0.5);
    if (!isfinite(value) || value < 0.0 || value > 65535.0)
        return 0;
    *rounded = (uint32_t)value;
    return 1;
}

static int hint_delta_amount(int32_t encoded, int32_t delta_shift, int32_t *amount)
{
    int32_t steps = encoded & 0x0f;
    if (steps < 8)
        steps -= 8;
    else
        steps -= 7;
    *amount = steps * (1 << (6 - delta_shift));
    return 1;
}

static int hint_delta_expected_ppem(unsigned char opcode, int32_t encoded, int32_t delta_base,
                                    uint32_t *expected)
{
    int32_t range = opcode == 0x71u || opcode == 0x74u ? 16 : opcode == 0x72u || opcode == 0x75u ? 32 : 0;
    int32_t result = delta_base + range + ((encoded >> 4) & 0x0f);
    if (result < 0 || result > 65535)
        return 0;
    *expected = (uint32_t)result;
    return 1;
}

FontEngineStatus
fe_sfnt_truetype_hint_delta_opcode(SfntOutlinePointList *points, SfntOutlinePointList *twilight,
                                    int zp0, unsigned char opcode, const SfntTrueTypeHintVectors *vectors,
                                    double ppem, double units_per_em, int32_t delta_base, int32_t delta_shift,
                                    int32_t *stack, uint32_t *stack_count, int32_t *cvt, uint32_t cvt_count,
                                    unsigned char *touched, unsigned char *twilight_touched)
{
    int is_point_delta = opcode == 0x5du || opcode == 0x71u || opcode == 0x72u;
    SfntOutlinePointList *operation_points = is_point_delta && zp0 == 0 ? twilight : points;
    unsigned char *operation_touched = is_point_delta && zp0 == 0 ? twilight_touched : touched;
    int32_t pair_count;
    uint32_t current_ppem, pair_index;
    if (points == 0 || (is_point_delta && (operation_points == 0 || (zp0 != 0 && zp0 != 1))) ||
        vectors == 0 || !(ppem > 0.0) || !(units_per_em > 0.0) || delta_base < 0 || delta_base > 255 ||
        delta_shift < 0 || delta_shift > 6 || stack == 0 || stack_count == 0 ||
        !hint_delta_round_ppem(ppem, &current_ppem) || (is_point_delta && operation_touched == 0) ||
        (!is_point_delta && cvt == 0 && cvt_count != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!hint_delta_pop(stack, stack_count, &pair_count) || pair_count < 0 ||
        (uint32_t)pair_count > *stack_count / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (pair_index = 0u; pair_index < (uint32_t)pair_count; ++pair_index) {
        int32_t index, encoded, amount;
        uint32_t expected;
        if (!hint_delta_pop(stack, stack_count, &index) || !hint_delta_pop(stack, stack_count, &encoded) ||
            !hint_delta_expected_ppem(opcode, encoded, delta_base, &expected) ||
            !hint_delta_amount(encoded, delta_shift, &amount))
            return FONT_ENGINE_INVALID_FONT;
        if (is_point_delta) {
            double direction[2];
            int mode;
            if (index < 0 || (uint32_t)index >= operation_points->count + (zp0 == 0 ? 0u : 4u))
                continue;
            if (current_ppem != expected)
                continue;
            mode = fe_sfnt_truetype_hint_delta_mode(points, operation_points, index, operation_touched,
                                                     vectors->freedom, zp0 == 0);
            if (mode == 0)
                continue;
            direction[0] = mode == 2 ? 0.0 : vectors->freedom[0];
            direction[1] = vectors->freedom[1];
            if (!fe_sfnt_truetype_hint_shift_vector(operation_points, index, direction,
                                                     (double)amount * units_per_em / (ppem * 64.0),
                                                     operation_touched))
                return FONT_ENGINE_INVALID_FONT;
        } else {
            int64_t adjusted;
            if (index < 0 || (uint32_t)index >= cvt_count)
                return FONT_ENGINE_INVALID_FONT;
            if (current_ppem != expected)
                continue;
            adjusted = (int64_t)cvt[index] + amount;
            if (adjusted < (-2147483647L - 1L) || adjusted > 2147483647L)
                return FONT_ENGINE_INVALID_FONT;
            cvt[index] = (int32_t)adjusted;
        }
    }
    return FONT_ENGINE_OK;
}
