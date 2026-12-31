#include "fontengine/core/FontEngineShpCosmeticRaster.h"

#include <stdlib.h>

static int cosmetic_segments_connect(const ShpRasterSegment *previous, const ShpRasterSegment *next)
{
    return next->joins_previous && previous->x2 == next->x1 && previous->y2 == next->y1;
}

static int fixed_divide_16_16(int numerator, int denominator)
{
    return (int)(((int64_t)numerator * 65536) / denominator);
}

static int fixed_floor_shift(int value, unsigned int shift)
{
    int divisor = 1 << shift;
    if (value >= 0)
        return value / divisor;
    return -((-value + divisor - 1) / divisor);
}

static int fixed_fraction(int value)
{
    int fraction = value % 64;
    return fraction < 0 ? fraction + 64 : fraction;
}

static void add_coverage(unsigned char *coverage, int width, int height, int stride, int x, int y, int value,
                         unsigned int opacity)
{
    unsigned int previous, amount;
    if (x < 0 || x >= width || y < 0 || y >= height || value <= 0)
        return;
    if (value > 255)
        value = 255;
    value = (value * (int)opacity) >> 8;
    if (value == 0)
        return;
    previous = coverage[(size_t)y * (size_t)stride + (size_t)x];
    amount = (unsigned int)value;
    coverage[(size_t)y * (size_t)stride + (size_t)x] =
        (unsigned char)(previous + ((255u - previous) * amount + 127u) / 255u);
}

static void rasterize_one_pixel_line(const ShpRasterSegment *segment, int origin_x, int origin_y,
                                     unsigned int opacity, unsigned char *coverage, int width, int height,
                                     int stride)
{
    int x1 = (int)((segment->x1 * 64.0) + 0.0);
    int y1 = (int)((-segment->y1 * 64.0) + 0.0);
    int x2 = (int)((segment->x2 * 64.0) + 0.0);
    int y2 = (int)((-segment->y2 * 64.0) + 0.0);
    int dx, dy;
    x1 -= origin_x * 64;
    x2 -= origin_x * 64;
    y1 -= origin_y * 64;
    y2 -= origin_y * 64;
    dx = x2 - x1;
    dy = y2 - y1;
    if (abs(dx) < abs(dy)) {
        int x_increment;
        int x, y, last_y, alpha_start, alpha_end, alpha;
        if (dy == 0)
            return;
        x_increment = fixed_divide_16_16(dx, dy);
        if (y1 > y2) {
            int temporary = y1;
            y1 = y2;
            y2 = temporary;
            temporary = x1;
            x1 = x2;
            x2 = temporary;
        }
        x = (x1 - 32) * 1024;
        x -= fixed_floor_shift((fixed_fraction(y1) - 32) * x_increment, 6u);
        y = fixed_floor_shift(y1, 6u);
        last_y = fixed_floor_shift(y2, 6u);
        if (y == last_y) {
            alpha_start = y2 - y1;
            alpha_end = 0;
        } else {
            alpha_start = 64 - fixed_fraction(y1);
            alpha_end = fixed_fraction(y2);
        }
        alpha = (unsigned char)fixed_floor_shift(x, 8u);
        add_coverage(coverage, width, height, stride, fixed_floor_shift(x, 16u), y,
                     fixed_floor_shift((255 - alpha) * alpha_start, 6u), opacity);
        add_coverage(coverage, width, height, stride, fixed_floor_shift(x, 16u) + 1, y,
                     fixed_floor_shift(alpha * alpha_start, 6u), opacity);
        x += x_increment;
        ++y;
        while (y < last_y) {
            alpha = (unsigned char)fixed_floor_shift(x, 8u);
            add_coverage(coverage, width, height, stride, fixed_floor_shift(x, 16u), y, 255 - alpha, opacity);
            add_coverage(coverage, width, height, stride, fixed_floor_shift(x, 16u) + 1, y, alpha, opacity);
            x += x_increment;
            ++y;
        }
        if (alpha_end != 0) {
            alpha = (unsigned char)fixed_floor_shift(x, 8u);
            add_coverage(coverage, width, height, stride, fixed_floor_shift(x, 16u), y,
                         fixed_floor_shift((255 - alpha) * alpha_end, 6u), opacity);
            add_coverage(coverage, width, height, stride, fixed_floor_shift(x, 16u) + 1, y,
                         fixed_floor_shift(alpha * alpha_end, 6u), opacity);
        }
    } else {
        int y_increment;
        int x, last_x, y, alpha_start, alpha_end, alpha;
        if (dx == 0)
            return;
        y_increment = fixed_divide_16_16(dy, dx);
        if (x1 > x2) {
            int temporary = x1;
            x1 = x2;
            x2 = temporary;
            temporary = y1;
            y1 = y2;
            y2 = temporary;
        }
        y = (y1 - 32) * 1024;
        y -= fixed_floor_shift((fixed_fraction(x1) - 32) * y_increment, 6u);
        x = fixed_floor_shift(x1, 6u);
        last_x = fixed_floor_shift(x2, 6u);
        if (x == last_x) {
            alpha_start = x2 - x1;
            alpha_end = 0;
        } else {
            alpha_start = 64 - fixed_fraction(x1);
            alpha_end = fixed_fraction(x2);
        }
        alpha = (unsigned char)fixed_floor_shift(y, 8u);
        add_coverage(coverage, width, height, stride, x, fixed_floor_shift(y, 16u),
                     fixed_floor_shift((255 - alpha) * alpha_start, 6u), opacity);
        add_coverage(coverage, width, height, stride, x, fixed_floor_shift(y, 16u) + 1,
                     fixed_floor_shift(alpha * alpha_start, 6u), opacity);
        y += y_increment;
        ++x;
        while (x < last_x) {
            alpha = (unsigned char)fixed_floor_shift(y, 8u);
            add_coverage(coverage, width, height, stride, x, fixed_floor_shift(y, 16u), 255 - alpha, opacity);
            add_coverage(coverage, width, height, stride, x, fixed_floor_shift(y, 16u) + 1, alpha, opacity);
            y += y_increment;
            ++x;
        }
        if (alpha_end != 0) {
            alpha = (unsigned char)fixed_floor_shift(y, 8u);
            add_coverage(coverage, width, height, stride, x, fixed_floor_shift(y, 16u),
                         fixed_floor_shift((255 - alpha) * alpha_end, 6u), opacity);
            add_coverage(coverage, width, height, stride, x, fixed_floor_shift(y, 16u) + 1,
                         fixed_floor_shift(alpha * alpha_end, 6u), opacity);
        }
    }
}

FontEngineStatus font_engine_shp_rasterize_cosmetic(const ShpRasterSegment *segments,
                                                           uint32_t segment_count, unsigned int opacity,
                                                           int origin_x, int origin_y,
                                                           unsigned char *coverage, int width, int height,
                                                           int stride)
{
    uint32_t first = 0u;
    uint32_t index;
    for (index = 0u; index < segment_count; ++index) {
        double coordinates[4];
        uint32_t coordinate_index;
        coordinates[0] = segments[index].x1 - (double)origin_x;
        coordinates[1] = -segments[index].y1 - (double)origin_y;
        coordinates[2] = segments[index].x2 - (double)origin_x;
        coordinates[3] = -segments[index].y2 - (double)origin_y;
        for (coordinate_index = 0u; coordinate_index < 4u; ++coordinate_index)
            if (coordinates[coordinate_index] < -32768.0 || coordinates[coordinate_index] > 32767.0)
                return FONT_ENGINE_UNSUPPORTED;
    }
    while (first < segment_count) {
        uint32_t last = first;
        while (last + 1u < segment_count && cosmetic_segments_connect(&segments[last], &segments[last + 1u]))
            ++last;
        while (first <= last) {
            rasterize_one_pixel_line(&segments[first], origin_x, origin_y, opacity, coverage, width, height,
                                     stride);
            ++first;
        }
        first = last + 1u;
    }
    return FONT_ENGINE_OK;
}
