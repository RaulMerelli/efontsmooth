#include "fontengine/reader/SfntTrueTypeHintVectors.h"

#include "fontengine/reader/SfntTrueTypeHintPoint.h"

#include <math.h>

static int hint_vectors_normalize(double x, double y, double *out_x, double *out_y)
{
    double length = sqrt(x * x + y * y);
    if (!(length > 0.0) || !isfinite(length))
        return 0;
    *out_x = x / length;
    *out_y = y / length;
    return 1;
}

static int hint_vectors_point(const SfntOutlinePointList *points, const double *original_points,
                              int twilight_zone, int32_t index, int original, double *x, double *y)
{
    uint32_t point_limit = points == 0 ? 0u : points->count + (twilight_zone ? 0u : 4u);
    if (points == 0 || index < 0 || (uint32_t)index >= point_limit)
        return 0;
    if (original) {
        if (original_points == 0)
            return 0;
        *x = original_points[(size_t)index * 2u];
        *y = original_points[(size_t)index * 2u + 1u];
        return isfinite(*x) && isfinite(*y);
    }
    return fe_sfnt_truetype_hint_get_point(points, index, 0, x) &&
           fe_sfnt_truetype_hint_get_point(points, index, 1, y);
}

static int hint_vectors_line(const SfntOutlinePointList *first_zone, const double *first_original,
                             int first_is_twilight, int32_t first, const SfntOutlinePointList *second_zone,
                             const double *second_original, int second_is_twilight, int32_t second,
                             int rotate, int original, double *x, double *y)
{
    double first_x, first_y, second_x, second_y;
    if (!hint_vectors_point(first_zone, first_original, first_is_twilight, first, original, &first_x, &first_y) ||
        !hint_vectors_point(second_zone, second_original, second_is_twilight, second, original, &second_x,
                            &second_y))
        return 0;
    *x = second_x - first_x;
    *y = second_y - first_y;
    if (*x == 0.0 && *y == 0.0) {
        *x = 1.0;
        *y = 0.0;
        return 1;
    }
    if (rotate) {
        double temporary = *x;
        *x = -*y;
        *y = temporary;
    }
    return hint_vectors_normalize(*x, *y, x, y);
}

static int32_t hint_vectors_to_f2dot14(double value)
{
    double scaled = value * 16384.0;
    return (int32_t)(scaled < 0.0 ? ceil(scaled - 0.5) : floor(scaled + 0.5));
}

void fe_sfnt_truetype_hint_vectors_init(SfntTrueTypeHintVectors *vectors)
{
    if (vectors == 0)
        return;
    vectors->projection[0] = vectors->freedom[0] = vectors->dual_projection[0] = 1.0;
    vectors->projection[1] = vectors->freedom[1] = vectors->dual_projection[1] = 0.0;
}

FontEngineStatus fe_sfnt_truetype_hint_vectors_opcode(SfntTrueTypeHintVectors *vectors,
                                                          SfntOutlinePointList *points,
                                                          SfntOutlinePointList *twilight,
                                                          const double *original_points,
                                                          const double *original_twilight,
                                                          int zp1, int zp2,
                                                          unsigned char opcode, int32_t *stack,
    uint32_t *stack_count, uint32_t stack_capacity, int *axis)
{
    int32_t first, second;
    double x, y;
    if (vectors == 0 || stack == 0 || stack_count == 0 || axis == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (opcode <= 0x01u) {
        x = opcode == 0x01u ? 1.0 : 0.0;
        y = opcode == 0x01u ? 0.0 : 1.0;
        vectors->projection[0] = vectors->freedom[0] = vectors->dual_projection[0] = x;
        vectors->projection[1] = vectors->freedom[1] = vectors->dual_projection[1] = y;
        *axis = opcode == 0x00u ? 1 : 0;
    } else if (opcode <= 0x03u) {
        vectors->projection[0] = vectors->dual_projection[0] = opcode == 0x03u ? 1.0 : 0.0;
        vectors->projection[1] = vectors->dual_projection[1] = opcode == 0x03u ? 0.0 : 1.0;
    } else if (opcode <= 0x05u) {
        vectors->freedom[0] = opcode == 0x05u ? 1.0 : 0.0;
        vectors->freedom[1] = opcode == 0x05u ? 0.0 : 1.0;
    } else if (opcode <= 0x09u || opcode == 0x86u || opcode == 0x87u) {
        SfntOutlinePointList *first_zone = zp2 == 0 ? twilight : points;
        SfntOutlinePointList *second_zone = zp1 == 0 ? twilight : points;
        const double *first_original = zp2 == 0 ? original_twilight : original_points;
        const double *second_original = zp1 == 0 ? original_twilight : original_points;
        if (first_zone == 0 || second_zone == 0 || *stack_count < 2u ||
            (zp1 != 0 && zp1 != 1) || (zp2 != 0 && zp2 != 1)) {
            return FONT_ENGINE_INVALID_FONT;
        }
        /* The first popped point is in zp2; the second is in zp1. */
        first = stack[--*stack_count];
        second = stack[--*stack_count];
        if ((opcode == 0x86u || opcode == 0x87u) &&
            (first < 0 || second < 0 || (uint32_t)first >= first_zone->count + (zp2 == 0 ? 0u : 4u) ||
             (uint32_t)second >= second_zone->count + (zp1 == 0 ? 0u : 4u)))
            return FONT_ENGINE_OK;
        if (opcode == 0x86u || opcode == 0x87u) {
            double first_x, first_y, second_x, second_y;
            double original_first_x, original_first_y, original_second_x, original_second_y;
            double dual_x, dual_y, projection_x, projection_y;
            int rotate = opcode & 1u;
            if (!hint_vectors_point(first_zone, first_original, zp2 == 0, first, 0,
                                    &first_x, &first_y) ||
                !hint_vectors_point(second_zone, second_original, zp1 == 0, second, 0,
                                    &second_x, &second_y) ||
                !hint_vectors_point(first_zone, first_original, zp2 == 0, first, 1,
                                    &original_first_x, &original_first_y) ||
                !hint_vectors_point(second_zone, second_original, zp1 == 0, second, 1,
                                    &original_second_x, &original_second_y))
                return FONT_ENGINE_INVALID_FONT;
            dual_x = original_second_x - original_first_x;
            dual_y = original_second_y - original_first_y;
            if (dual_x == 0.0 && dual_y == 0.0) {
                dual_x = 1.0;
                dual_y = 0.0;
            } else if (rotate) {
                double temporary = dual_x;
                dual_x = -dual_y;
                dual_y = temporary;
            }
            if (!hint_vectors_normalize(dual_x, dual_y, &dual_x, &dual_y))
                return FONT_ENGINE_INVALID_FONT;
            projection_x = second_x - first_x;
            projection_y = second_y - first_y;
            if (projection_x == 0.0 && projection_y == 0.0) {
                projection_x = 1.0;
                projection_y = 0.0;
                rotate = 0;
            } else if (rotate) {
                double temporary = projection_x;
                projection_x = -projection_y;
                projection_y = temporary;
            }
            if (!hint_vectors_normalize(projection_x, projection_y, &projection_x, &projection_y))
                return FONT_ENGINE_INVALID_FONT;
            vectors->dual_projection[0] = dual_x;
            vectors->dual_projection[1] = dual_y;
            vectors->projection[0] = projection_x;
            vectors->projection[1] = projection_y;
            return FONT_ENGINE_OK;
        }
        if (!hint_vectors_line(first_zone, first_original, zp2 == 0, first,
                               second_zone, second_original, zp1 == 0, second,
                               (opcode & 1u) != 0u, 0, &x, &y)) {
            if (opcode <= 0x09u)
                return FONT_ENGINE_OK;
            return FONT_ENGINE_INVALID_FONT;
        }
        if (opcode <= 0x07u) {
            vectors->projection[0] = x;
            vectors->projection[1] = y;
            vectors->dual_projection[0] = x;
            vectors->dual_projection[1] = y;
        } else {
            vectors->freedom[0] = x;
            vectors->freedom[1] = y;
        }
    } else if (opcode == 0x0au || opcode == 0x0bu) {
        if (*stack_count < 2u)
            return FONT_ENGINE_INVALID_FONT;
        {
            uint32_t raw_y = (uint32_t)stack[--*stack_count] & 0xffffu;
            uint32_t raw_x = (uint32_t)stack[--*stack_count] & 0xffffu;
            x = (double)(raw_x >= 0x8000u ? (int32_t)raw_x - 65536 : (int32_t)raw_x);
            y = (double)(raw_y >= 0x8000u ? (int32_t)raw_y - 65536 : (int32_t)raw_y);
            if (!hint_vectors_normalize(x, y, &x, &y)) {
                x = 1.0;
                y = 0.0;
            }
        }
        if (opcode == 0x0au) {
            vectors->projection[0] = vectors->dual_projection[0] = x;
            vectors->projection[1] = vectors->dual_projection[1] = y;
        } else {
            vectors->freedom[0] = x;
            vectors->freedom[1] = y;
        }
    } else if (opcode == 0x0cu || opcode == 0x0du) {
        const double *vector = opcode == 0x0cu ? vectors->projection : vectors->freedom;
        if (*stack_count > stack_capacity || stack_capacity - *stack_count < 2u)
            return FONT_ENGINE_INVALID_FONT;
        stack[(*stack_count)++] = hint_vectors_to_f2dot14(vector[0]);
        stack[(*stack_count)++] = hint_vectors_to_f2dot14(vector[1]);
    } else if (opcode == 0x0eu) {
        vectors->freedom[0] = vectors->projection[0];
        vectors->freedom[1] = vectors->projection[1];
    } else
        return FONT_ENGINE_UNSUPPORTED;
    return FONT_ENGINE_OK;
}
