#include "fontengine/reader/SfntTrueTypeHintIup.h"

#include "fontengine/reader/SfntTrueTypeHintPoint.h"

static int hint_iup_move(SfntOutlinePointList *points, int32_t index, int axis, double coordinate)
{
    return fe_sfnt_truetype_hint_set_point(points, index, axis, coordinate);
}

static double hint_iup_interpolate(double coordinate, double first, double second, double first_delta,
                                   double second_delta)
{
    double ratio;
    if (first > second) {
        double swap = first;
        first = second;
        second = swap;
        swap = first_delta;
        first_delta = second_delta;
        second_delta = swap;
    }
    /* Coincident references still select the first delta at the shared coordinate. */
    if (coordinate <= first)
        return first_delta;
    if (coordinate >= second)
        return second_delta;
    ratio = (coordinate - first) / (second - first);
    return first_delta + ratio * (second_delta - first_delta);
}

int fe_sfnt_truetype_hint_iup(SfntOutlinePointList *points, int axis, const double *original_points,
                               unsigned char *touched, const uint16_t *contour_ends,
                               uint32_t contour_count)
{
    uint32_t first = 0u;
    uint32_t contour;
    unsigned char *axis_touched;
    if (points == 0 || axis < 0 || axis > 1 || original_points == 0 || touched == 0 ||
        (contour_ends == 0 && contour_count != 0u))
        return 0;
    axis_touched = touched + (size_t)axis * ((size_t)points->count + 4u);
    for (contour = 0u; contour < contour_count; ++contour) {
        uint32_t last = contour_ends[contour];
        uint32_t point;
        uint32_t touched_count = 0u;
        if (last < first || last >= points->count)
            return 0;
        for (point = first; point <= last; ++point)
            touched_count += axis_touched[point] != 0u;
        if (touched_count == 1u) {
            double delta = 0.0;
            for (point = first; point <= last; ++point)
                if (axis_touched[point]) {
                    delta = (axis == 0 ? points->points[point].x : points->points[point].y) -
                            original_points[(size_t)point * 2u + (uint32_t)axis];
                    break;
                }
            for (point = first; point <= last; ++point) {
                double original;
                if (axis_touched[point])
                    continue;
                original = original_points[(size_t)point * 2u + (uint32_t)axis];
                if (!hint_iup_move(points, (int32_t)point, axis, original + delta))
                    return 0;
            }
        } else if (touched_count > 1u) {
            for (point = first; point <= last; ++point) {
                uint32_t previous, next;
                double original, previous_original, next_original;
                double previous_position, next_position, delta;
                if (axis_touched[point])
                    continue;
                previous = point;
                do {
                    previous = previous == first ? last : previous - 1u;
                } while (!axis_touched[previous]);
                next = point;
                do {
                    next = next == last ? first : next + 1u;
                } while (!axis_touched[next]);
                original = original_points[(size_t)point * 2u + (uint32_t)axis];
                previous_original = original_points[(size_t)previous * 2u + (uint32_t)axis];
                next_original = original_points[(size_t)next * 2u + (uint32_t)axis];
                previous_position = axis == 0 ? points->points[previous].x : points->points[previous].y;
                next_position = axis == 0 ? points->points[next].x : points->points[next].y;
                delta = hint_iup_interpolate(original, previous_original, next_original,
                                             previous_position - previous_original,
                                             next_position - next_original);
                if (!hint_iup_move(points, (int32_t)point, axis, original + delta))
                    return 0;
            }
        }
        first = last + 1u;
    }
    return first == points->count;
}
