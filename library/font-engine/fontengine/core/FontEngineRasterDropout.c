#include "fontengine/core/FontEngineRasterArea.h"
#include "fontengine/core/FontEngineInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct FontEngineScanCrossing {
    double position;
    int direction;
} FontEngineScanCrossing;

static int compare_scan_crossing(const void *left, const void *right)
{
    const FontEngineScanCrossing *a = (const FontEngineScanCrossing *)left;
    const FontEngineScanCrossing *b = (const FontEngineScanCrossing *)right;
    if (a->position < b->position)
        return -1;
    if (a->position > b->position)
        return 1;
    return 0;
}

static int scan_inside(int winding, int even_odd)
{
    return even_odd ? (winding % 2) != 0 : winding != 0;
}

static uint32_t scan_crossings(const FontRasterEdge *edges, uint32_t edge_count, int vertical,
                               double scan, FontEngineScanCrossing *crossings)
{
    uint32_t edge_index;
    uint32_t count = 0u;
    for (edge_index = 0u; edge_index < edge_count; ++edge_index) {
        const FontRasterEdge *edge = &edges[edge_index];
        double a = vertical ? edge->start_x : edge->start_y;
        double b = vertical ? edge->end_x : edge->end_y;
        double p = vertical ? edge->start_y : edge->start_x;
        double q = vertical ? edge->end_y : edge->end_x;
        double t;
        if (!((a <= scan && scan < b) || (b <= scan && scan < a)))
            continue;
        t = (scan - a) / (b - a);
        crossings[count].position = p + (q - p) * t;
        crossings[count].direction = b > a ? 1 : -1;
        ++count;
    }
    qsort(crossings, count, sizeof(*crossings), compare_scan_crossing);
    return count;
}

static int scan_interval_has_fill(const FontEngineScanCrossing *crossings, uint32_t count,
                                  double start, double end, int even_odd, double *out_fill_midpoint)
{
    uint32_t index = 0u;
    int winding = 0;
    int inside;
    int found = 0;
    double segment_start = start;
    double fill_midpoint = 0.0;
    const double epsilon = 1.0e-9;
    while (index < count && crossings[index].position <= start + epsilon) {
        double position = crossings[index].position;
        int delta = 0;
        while (index < count && fabs(crossings[index].position - position) <= epsilon) {
            delta += crossings[index].direction;
            ++index;
        }
        winding += delta;
    }
    inside = scan_inside(winding, even_odd);
    while (index < count && crossings[index].position < end - epsilon) {
        double position = crossings[index].position;
        int delta = 0;
        if (inside && position > segment_start + epsilon && !found) {
            fill_midpoint = (segment_start + position) * 0.5;
            found = 1;
        }
        while (index < count && fabs(crossings[index].position - position) <= epsilon) {
            delta += crossings[index].direction;
            ++index;
        }
        winding += delta;
        inside = scan_inside(winding, even_odd);
        segment_start = position;
    }
    if (inside && end > segment_start + epsilon && !found) {
        fill_midpoint = (segment_start + end) * 0.5;
        found = 1;
    }
    if (found && out_fill_midpoint != 0)
        *out_fill_midpoint = fill_midpoint;
    return found;
}

static uint32_t scan_interval_crossing_count(const FontEngineScanCrossing *crossings, uint32_t count,
                                             double start, double end)
{
    uint32_t index = 0u;
    uint32_t found = 0u;
    const double epsilon = 1.0e-9;
    while (index < count) {
        double position = crossings[index].position;
        while (index < count && fabs(crossings[index].position - position) <= epsilon)
            ++index;
        if (position > start + epsilon && position < end - epsilon)
            ++found;
    }
    return found;
}

static int scan_control_enabled(uint16_t scan_control, double ppem)
{
    unsigned int threshold = scan_control & 0xffu;
    int size_condition = threshold == 0xffu || ppem <= (double)threshold;
    int enable_by_size = (scan_control & 0x0100u) != 0u && size_condition;
    int enable_by_rotation = 0;
    int enable_by_stretch = 0;
    if (!enable_by_size && !enable_by_rotation && !enable_by_stretch)
        return 0;
    if ((scan_control & 0x0800u) != 0u && !size_condition)
        return 0;
    if ((scan_control & 0x1000u) != 0u)
        return 0;
    if ((scan_control & 0x2000u) != 0u)
        return 0;
    return 1;
}

static int scanline_persists(const FontRasterEdge *edges, uint32_t edge_count, int vertical,
                             double scan, double start, double end, int even_odd,
                             FontEngineScanCrossing *crossings)
{
    uint32_t count = scan_crossings(edges, edge_count, vertical, scan, crossings);
    return scan_interval_crossing_count(crossings, count, start, end) >= 2u &&
           scan_interval_has_fill(crossings, count, start, end, even_odd, 0);
}

static void scanline_sample_points(const FontEngineScanCrossing *crossings, uint32_t count,
                                   unsigned char *coverage, int width, int height, int stride,
                                   int vertical, int outer, int even_odd)
{
    int inner_limit = vertical ? height : width;
    const double epsilon = 1.0e-9;
    /* These crossings belong only to the caller's current row or column.
       Reusing them on every scanline turns the union into a filled box. */
    {
        uint32_t index = 0u;
        int winding = 0;
        int inner;
        for (inner = 0; inner < inner_limit; ++inner) {
            double center = (double)inner + 0.5;
            int on_boundary = 0;
            while (index < count && crossings[index].position <= center + epsilon) {
                double position = crossings[index].position;
                int delta = 0;
                if (fabs(position - center) <= epsilon)
                    on_boundary = 1;
                while (index < count && fabs(crossings[index].position - position) <= epsilon) {
                    delta += crossings[index].direction;
                    ++index;
                }
                winding += delta;
            }
            if (on_boundary || scan_inside(winding, even_odd)) {
                size_t pixel = vertical ? (size_t)inner * (size_t)stride + (size_t)outer
                                        : (size_t)outer * (size_t)stride + (size_t)inner;
                coverage[pixel] = 255u;
            }
        }
    }
}

static void apply_scanline_dropouts(const FontRasterEdge *edges, uint32_t edge_count,
                                    unsigned char *coverage, int width, int height, int stride,
                                    int vertical, int smart, int exclude_stubs, int even_odd,
                                    FontEngineScanCrossing *crossings,
                                    FontEngineScanCrossing *neighbor_crossings)
{
    int outer_limit = vertical ? width : height;
    int inner_limit = vertical ? height : width;
    int outer;
    for (outer = 0; outer < outer_limit; ++outer) {
        double scan = (double)outer + 0.5;
        uint32_t count = scan_crossings(edges, edge_count, vertical, scan, crossings);
        uint32_t crossing_index = 0u;
        int winding = 0;
        int inner;
        for (inner = 0; inner + 1 < inner_limit; ++inner) {
            double left = (double)inner + 0.5;
            double right = left + 1.0;
            double midpoint;
            int left_boundary = 0;
            int right_boundary = 0;
            int left_inside;
            int right_inside;
            int fill_exists;
            size_t left_pixel;
            size_t right_pixel;
            if (!vertical) {
                left_pixel = (size_t)outer * (size_t)stride + (size_t)inner;
                right_pixel = left_pixel + 1u;
            } else {
                left_pixel = (size_t)inner * (size_t)stride + (size_t)outer;
                right_pixel = left_pixel + (size_t)stride;
            }
            while (crossing_index < count && crossings[crossing_index].position <= left + 1.0e-9) {
                double position = crossings[crossing_index].position;
                int delta = 0;
                if (fabs(position - left) <= 1.0e-9)
                    left_boundary = 1;
                while (crossing_index < count &&
                       fabs(crossings[crossing_index].position - position) <= 1.0e-9) {
                    delta += crossings[crossing_index].direction;
                    ++crossing_index;
                }
                winding += delta;
            }
            left_inside = scan_inside(winding, even_odd);
            if (left_inside || left_boundary || coverage[left_pixel] != 0u)
                continue;
            {
                uint32_t probe = crossing_index;
                int gap_winding = winding;
                double segment_start = left;
                fill_exists = 0;
                midpoint = 0.0;
                while (probe < count && crossings[probe].position < right - 1.0e-9) {
                    double position = crossings[probe].position;
                    int delta = 0;
                    if (scan_inside(gap_winding, even_odd) && position > segment_start + 1.0e-9) {
                        fill_exists = 1;
                        midpoint = (segment_start + position) * 0.5;
                        break;
                    }
                    while (probe < count && fabs(crossings[probe].position - position) <= 1.0e-9) {
                        delta += crossings[probe].direction;
                        ++probe;
                    }
                    gap_winding += delta;
                    segment_start = position;
                }
                if (!fill_exists && scan_inside(gap_winding, even_odd) &&
                    right > segment_start + 1.0e-9) {
                    fill_exists = 1;
                    midpoint = (segment_start + right) * 0.5;
                }
                while (crossing_index < count && crossings[crossing_index].position < right - 1.0e-9) {
                    double position = crossings[crossing_index].position;
                    int delta = 0;
                    while (crossing_index < count &&
                           fabs(crossings[crossing_index].position - position) <= 1.0e-9) {
                        delta += crossings[crossing_index].direction;
                        ++crossing_index;
                    }
                    winding += delta;
                }
            }
            if (!fill_exists)
                continue;
            right_inside = scan_inside(winding, even_odd);
            if (crossing_index < count && fabs(crossings[crossing_index].position - right) <= 1.0e-9)
                right_boundary = 1;
            if (right_inside || right_boundary || coverage[right_pixel] != 0u)
                continue;
            if (exclude_stubs) {
                double previous_scan = scan - 1.0;
                double next_scan = scan + 1.0;
                if (!scanline_persists(edges, edge_count, vertical, previous_scan, left, right,
                                       even_odd, neighbor_crossings) ||
                    !scanline_persists(edges, edge_count, vertical, next_scan, left, right,
                                       even_odd, neighbor_crossings))
                    continue;
            }
            if (!smart)
                coverage[vertical ? right_pixel : left_pixel] = 255u;
            else if (midpoint <= (left + right) * 0.5)
                coverage[left_pixel] = 255u;
            else
                coverage[right_pixel] = 255u;
        }
    }
}

FontEngineStatus font_engine_rasterize_area_edges_with_tt_scan(
    const FontRasterEdge *edges, uint32_t edge_count, unsigned char *coverage, int width, int height,
    int stride, uint32_t option_flags, uint16_t scan_control, uint16_t scan_type, double ppem)
{
    FontEngineScanCrossing *crossings;
    FontEngineScanCrossing *neighbor_crossings;
    int mode;
    FontEngineStatus status;
    if (!(ppem > 0.0) || ppem > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if ((option_flags & FONT_ENGINE_INTERNAL_EXACT_FILL) != 0u)
        status = font_engine_rasterize_exact_fill(edges, edge_count, coverage, width, height, stride,
                                                      option_flags);
    else
        status = font_engine_rasterize_area_edges(edges, edge_count, coverage, width, height, stride,
                                                     option_flags);
    if (status != FONT_ENGINE_OK)
        return status;
    if ((option_flags & (FONT_ENGINE_RENDER_MONOCHROME | FONT_ENGINE_RENDER_NO_ANTIALIAS)) == 0u)
        return status;
    crossings = (FontEngineScanCrossing *)malloc((size_t)(edge_count ? edge_count : 1u) *
                                                     sizeof(*crossings));
    if (crossings == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (mode = 0; mode < height; ++mode)
        memset(coverage + (size_t)mode * (size_t)stride, 0, (size_t)width);
    for (mode = 0; mode < height; ++mode) {
        uint32_t count = scan_crossings(edges, edge_count, 0, (double)mode + 0.5, crossings);
        scanline_sample_points(crossings, count, coverage, width, height, stride, 0,
                               mode, (option_flags & FONT_ENGINE_INTERNAL_FILL_EVEN_ODD) != 0u);
    }
    for (mode = 0; mode < width; ++mode) {
        uint32_t count = scan_crossings(edges, edge_count, 1, (double)mode + 0.5, crossings);
        scanline_sample_points(crossings, count, coverage, width, height, stride, 1,
                               mode, (option_flags & FONT_ENGINE_INTERNAL_FILL_EVEN_ODD) != 0u);
    }
    free(crossings);
    if (!scan_control_enabled(scan_control, ppem))
        return status;
    mode = scan_type <= 5u ? (int)scan_type : 2;
    if (mode == 2 || mode == 3 || mode == 6 || mode == 7)
        return status;
    crossings = (FontEngineScanCrossing *)malloc((size_t)(edge_count ? edge_count : 1u) *
                                                     sizeof(*crossings));
    neighbor_crossings = (FontEngineScanCrossing *)malloc((size_t)(edge_count ? edge_count : 1u) *
                                                              sizeof(*neighbor_crossings));
    if (crossings == 0 || neighbor_crossings == 0) {
        free(crossings);
        free(neighbor_crossings);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    apply_scanline_dropouts(edges, edge_count, coverage, width, height, stride, 0, mode == 4 || mode == 5,
                            mode == 1 || mode == 5,
                            (option_flags & FONT_ENGINE_INTERNAL_FILL_EVEN_ODD) != 0u,
                            crossings, neighbor_crossings);
    apply_scanline_dropouts(edges, edge_count, coverage, width, height, stride, 1, mode == 4 || mode == 5,
                            mode == 1 || mode == 5,
                            (option_flags & FONT_ENGINE_INTERNAL_FILL_EVEN_ODD) != 0u,
                            crossings, neighbor_crossings);
    free(crossings);
    free(neighbor_crossings);
    return FONT_ENGINE_OK;
}

