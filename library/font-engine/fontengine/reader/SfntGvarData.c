#include "fontengine/reader/SfntGvarInternal.h"

#include <stdlib.h>

static uint16_t read_u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int16_t read_i16(const unsigned char *bytes)
{
    const uint16_t value = read_u16(bytes);
    return value < 0x8000u ? (int16_t)value : (int16_t)((int32_t)value - 0x10000);
}
int fe_gvar_decode_points(const unsigned char *bytes, uint32_t length, uint32_t *position,
                           uint32_t total_points, uint32_t **out_points, uint32_t *out_count, int *out_all)
{
    uint32_t count;
    uint32_t *points;
    uint32_t read_count = 0u;
    uint32_t point = 0u;
    if (*position >= length)
        return 0;
    count = bytes[(*position)++];
    if ((count & 0x80u) != 0u) {
        if (*position >= length)
            return 0;
        count = ((count & 0x7fu) << 8) | bytes[(*position)++];
    }
    if (count == 0u) {
        *out_points = 0;
        *out_count = total_points;
        *out_all = 1;
        return 1;
    }
    /* Packed point numbers may repeat; the count can exceed the number of points. */
    if (count > FE_GVAR_POINT_LIMIT)
        return 0;
    points = (uint32_t *)malloc(count * sizeof(*points));
    if (points == 0)
        return -1;
    while (read_count < count) {
        unsigned char control;
        uint32_t run;
        int words;
        uint32_t i;
        if (*position >= length) {
            free(points);
            return 0;
        }
        control = bytes[(*position)++];
        words = (control & 0x80u) != 0u;
        run = (uint32_t)(control & 0x7fu) + 1u;
        if (run > count - read_count || (words && run > (length - *position) / 2u) ||
            (!words && run > length - *position)) {
            free(points);
            return 0;
        }
        for (i = 0u; i < run; ++i) {
            uint32_t delta;
            if (words) {
                delta = read_u16(bytes + *position);
                *position += 2u;
            } else
                delta = bytes[(*position)++];
            if (delta > UINT32_MAX - point) {
                free(points);
                return 0;
            }
            point += delta;
            if (point >= total_points) {
                free(points);
                return 0;
            }
            points[read_count++] = point;
        }
    }
    *out_points = points;
    *out_count = count;
    *out_all = 0;
    return 1;
}

int fe_gvar_decode_deltas(const unsigned char *bytes, uint32_t length, uint32_t *position, uint32_t count,
                           double *out_deltas)
{
    uint32_t output = 0u;
    while (output < count) {
        unsigned char control;
        uint32_t run;
        uint32_t i;
        if (*position >= length)
            return 0;
        control = bytes[(*position)++];
        run = (uint32_t)(control & 0x3fu) + 1u;
        if (run > count - output)
            return 0;
        if ((control & 0x80u) != 0u) {
            for (i = 0u; i < run; ++i)
                out_deltas[output++] = 0.0;
        } else if ((control & 0x40u) != 0u) {
            if (run > (length - *position) / 2u)
                return 0;
            for (i = 0u; i < run; ++i) {
                out_deltas[output++] = read_i16(bytes + *position);
                *position += 2u;
            }
        } else {
            if (run > length - *position)
                return 0;
            for (i = 0u; i < run; ++i)
                out_deltas[output++] = (int8_t)bytes[(*position)++];
        }
    }
    return 1;
}

static double infer_delta(double coordinate, double first_coordinate, double second_coordinate,
                          double first_delta, double second_delta)
{
    double proportion;
    if (first_coordinate == second_coordinate)
        return first_delta == second_delta ? first_delta : 0.0;
    if (coordinate <= (first_coordinate < second_coordinate ? first_coordinate : second_coordinate))
        return first_coordinate < second_coordinate ? first_delta : second_delta;
    if (coordinate >= (first_coordinate > second_coordinate ? first_coordinate : second_coordinate))
        return first_coordinate > second_coordinate ? first_delta : second_delta;
    proportion = (coordinate - first_coordinate) / (second_coordinate - first_coordinate);
    return first_delta + proportion * (second_delta - first_delta);
}

static void interpolate_axis(uint32_t first, uint32_t last, const double *coordinates,
                             const unsigned char *touched, double *deltas)
{
    uint32_t explicit_count = 0u;
    uint32_t index;
    for (index = first; index <= last; ++index)
        explicit_count += touched[index] != 0u;
    if (explicit_count == 0u)
        return;
    if (explicit_count == 1u) {
        double delta = 0.0;
        for (index = first; index <= last; ++index) {
            if (touched[index]) {
                delta = deltas[index];
                break;
            }
        }
        for (index = first; index <= last; ++index) {
            if (!touched[index])
                deltas[index] = delta;
        }
        return;
    }
    for (index = first; index <= last; ++index) {
        uint32_t previous;
        uint32_t next;
        if (touched[index])
            continue;
        previous = index;
        do {
            previous = previous == first ? last : previous - 1u;
        } while (!touched[previous]);
        next = index;
        do {
            next = next == last ? first : next + 1u;
        } while (!touched[next]);
        deltas[index] = infer_delta(coordinates[index], coordinates[previous], coordinates[next],
                                    deltas[previous], deltas[next]);
    }
}

void fe_gvar_interpolate_contours(const uint16_t *contour_ends, uint32_t contour_count,
                                   const double *coordinates, const unsigned char *touched, double *deltas)
{
    uint32_t first = 0u;
    uint32_t contour;
    for (contour = 0u; contour < contour_count; ++contour) {
        const uint32_t last = contour_ends[contour];
        if (last >= first)
            interpolate_axis(first, last, coordinates, touched, deltas);
        first = last + 1u;
    }
}
