#include "fontengine/core/FontEngineRasterArea.h"
#include "fontengine/core/FontEngineInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define FE_EXACT_MAX_BREAKS 65536u
#define FE_EXACT_MAX_PAIRS 8000000u
#define FE_EXACT_LOCAL_BREAKS 64u
#define FE_EXACT_MAX_GROUPS 65u

typedef struct ExactCrossing {
    const FontRasterEdge *edge;
    double x;
} ExactCrossing;

static int compare_number(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

static int compare_crossing(const void *a, const void *b)
{
    double x = ((const ExactCrossing *)a)->x, y = ((const ExactCrossing *)b)->x;
    return x < y ? -1 : x > y ? 1 : 0;
}

static double edge_x(const FontRasterEdge *edge, double y)
{
    return edge->start_x + (y - edge->start_y) * (edge->end_x - edge->start_x) /
                               (edge->end_y - edge->start_y);
}

static double clamp_unit(double x)
{
    return x < 0.0 ? 0.0 : x > 1.0 ? 1.0 : x;
}

static double minimum(double a, double b) { return a < b ? a : b; }
static double maximum(double a, double b) { return a > b ? a : b; }

static int add_break(double **values, double *local, uint32_t *capacity, uint32_t *count, double value)
{
    if (*count == *capacity) {
        uint32_t next;
        double *p;
        if (*capacity == FE_EXACT_MAX_BREAKS) return 0;
        next = *capacity * 2u;
        if (next > FE_EXACT_MAX_BREAKS) next = FE_EXACT_MAX_BREAKS;
        if (*values == local) {
            p = (double *)malloc((size_t)next * sizeof(*p));
            if (p != 0) memcpy(p, local, (size_t)*count * sizeof(*p));
        } else p = (double *)realloc(*values, (size_t)next * sizeof(*p));
        if (p == 0) return -1;
        *values = p;
        *capacity = next;
    }
    (*values)[(*count)++] = value;
    return 1;
}

/* Mean of clamp(x, 0, 1) along a straight segment. */
static double mean_clamped(double a, double b)
{
    double low, high, width, left, right, result = 0.0;
    if (a == b)
        return clamp_unit(a);
    low = a < b ? a : b;
    high = a < b ? b : a;
    width = high - low;
    left = low > 0.0 ? low : 0.0;
    right = high < 1.0 ? high : 1.0;
    if (right > left)
        result += (right - left) * (right + left) * 0.5;
    if (high > 1.0)
        result += high - (low > 1.0 ? low : 1.0);
    return result / width;
}

static void add_interval(double *row, int width, double l0, double l1, double r0, double r1, double dy)
{
    double lo = l0 < l1 ? l0 : l1, hi = r0 > r1 ? r0 : r1;
    int x, first, last;
    if (hi <= 0.0 || lo >= width || hi <= lo)
        return;
    first = lo <= 0.0 ? 0 : (int)lo;
    last = hi >= width ? width - 1 : (int)hi;
    for (x = first; x <= last; ++x) {
        double area = mean_clamped(r0 - x, r1 - x) - mean_clamped(l0 - x, l1 - x);
        if (area > 0.0)
            row[x] += area * dy;
    }
}

/* Split each pixel row at vertices and intersections. Within each slab the
 * crossing order is fixed, so filled intervals can be integrated exactly. */
static FontEngineStatus exact_fill(
    const FontRasterEdge *edges, uint32_t edge_count, unsigned char *coverage,
    int width, int height, int stride, uint32_t option_flags,
    const uint32_t *ends, const uint32_t *rules, uint32_t groups)
{
    const FontRasterEdge **active = 0;
    ExactCrossing *crossings = 0;
    double local_breaks[FE_EXACT_LOCAL_BREAKS], *breaks = local_breaks, *row = 0;
    uint32_t break_capacity = FE_EXACT_LOCAL_BREAKS;
    size_t pairs = 0u;
    int y, x, even_odd = (option_flags & FONT_ENGINE_INTERNAL_FILL_EVEN_ODD) != 0u;
    FontEngineStatus status = FONT_ENGINE_OK;
    if (width <= 0 || height <= 0 || edge_count == 0u)
        return FONT_ENGINE_OK;
    if ((size_t)edge_count > (size_t)-1 / sizeof(*active) ||
        (size_t)edge_count > (size_t)-1 / sizeof(*crossings) ||
        (size_t)width > (size_t)-1 / sizeof(*row))
        return FONT_ENGINE_OUT_OF_MEMORY;
    active = (const FontRasterEdge **)malloc((size_t)edge_count * sizeof(*active));
    crossings = (ExactCrossing *)malloc((size_t)edge_count * sizeof(*crossings));
    row = (double *)malloc((size_t)width * sizeof(*row));
    if (active == 0 || crossings == 0 || breaks == 0 || row == 0) {
        status = FONT_ENGINE_OUT_OF_MEMORY;
        goto cleanup;
    }
    for (y = 0; y < height; ++y) {
        uint32_t n = 0u, count = 2u, i, j, slab;
        double bottom = (double)y, top = (double)y + 1.0;
        breaks[0] = bottom;
        breaks[1] = top;
        memset(row, 0, (size_t)width * sizeof(*row));
        for (i = 0u; i < edge_count; ++i) {
            const FontRasterEdge *e = &edges[i];
            double lo = e->start_y < e->end_y ? e->start_y : e->end_y;
            double hi = e->start_y > e->end_y ? e->start_y : e->end_y;
            if (hi <= bottom || lo >= top || hi == lo)
                continue;
            active[n++] = e;
            if (lo > bottom) {
                int result = add_break(&breaks, local_breaks, &break_capacity, &count, lo);
                if (result < 0) goto memory;
                if (result == 0) goto complexity;
            }
            if (hi < top) {
                int result = add_break(&breaks, local_breaks, &break_capacity, &count, hi);
                if (result < 0) goto memory;
                if (result == 0) goto complexity;
            }
        }
        for (i = 0u; i < n; ++i) for (j = i + 1u; j < n; ++j) {
            const FontRasterEdge *a = active[i], *b = active[j];
            double lo, hi, d0, d1, cross;
            if (++pairs > FE_EXACT_MAX_PAIRS) goto complexity;
            lo = maximum(bottom, maximum(minimum(a->start_y, a->end_y), minimum(b->start_y, b->end_y)));
            hi = minimum(top, minimum(maximum(a->start_y, a->end_y), maximum(b->start_y, b->end_y)));
            if (hi <= lo) continue;
            d0 = edge_x(a, lo) - edge_x(b, lo);
            d1 = edge_x(a, hi) - edge_x(b, hi);
            if (!((d0 < 0.0 && d1 > 0.0) || (d0 > 0.0 && d1 < 0.0))) continue;
            cross = lo + (hi - lo) * d0 / (d0 - d1);
            if (cross > lo && cross < hi) {
                int result = add_break(&breaks, local_breaks, &break_capacity, &count, cross);
                if (result < 0) goto memory;
                if (result == 0) goto complexity;
            }
        }
        qsort(breaks, count, sizeof(*breaks), compare_number);
        for (slab = 1u; slab < count; ++slab) {
            double lo = breaks[slab - 1u], hi = breaks[slab], mid = (lo + hi) * 0.5;
            uint32_t m = 0u;
            int winding = 0;
            const FontRasterEdge *left = 0;
            int group_winding[FE_EXACT_MAX_GROUPS] = {0};
            uint32_t inside_groups = 0u;
            if (hi <= lo) continue;
            for (i = 0u; i < n; ++i) {
                const FontRasterEdge *e = active[i];
                if (mid >= minimum(e->start_y, e->end_y) && mid < maximum(e->start_y, e->end_y)) {
                    crossings[m].edge = e;
                    crossings[m++].x = edge_x(e, mid);
                }
            }
            qsort(crossings, m, sizeof(*crossings), compare_crossing);
            for (i = 0u; i < m; ++i) {
                int was = groups != 0u ? inside_groups == groups :
                          (even_odd ? (winding % 2 != 0) : (winding != 0));
                int inside;
                const FontRasterEdge *e = crossings[i].edge;
                if (groups != 0u) {
                    uint32_t group = 0u, edge_index = (uint32_t)(e - edges);
                    int before, after;
                    while (group + 1u < groups && edge_index >= ends[group]) ++group;
                    before = rules[group] ? (group_winding[group] % 2 != 0) : (group_winding[group] != 0);
                    group_winding[group] += e->winding;
                    after = rules[group] ? (group_winding[group] % 2 != 0) : (group_winding[group] != 0);
                    if (before && !after) --inside_groups;
                    else if (!before && after) ++inside_groups;
                    inside = inside_groups == groups;
                } else {
                    winding += e->winding;
                    inside = even_odd ? (winding % 2 != 0) : (winding != 0);
                }
                if (!was && inside) left = e;
                else if (was && !inside && left != 0) {
                    add_interval(row, width, edge_x(left, lo), edge_x(left, hi),
                                 edge_x(e, lo), edge_x(e, hi), hi - lo);
                    left = 0;
                }
            }
        }
        for (x = 0; x < width; ++x) {
            unsigned int value = row[x] >= 1.0 ? 255u : (unsigned int)(row[x] * 256.0);
            if ((option_flags & (FONT_ENGINE_RENDER_MONOCHROME | FONT_ENGINE_RENDER_NO_ANTIALIAS)) != 0u)
                value = value >= 128u ? 255u : 0u;
            coverage[(size_t)y * (size_t)stride + (size_t)x] = (unsigned char)(value > 255u ? 255u : value);
        }
    }
    goto cleanup;
complexity:
    status = FONT_ENGINE_INVALID_FONT;
    goto cleanup;
memory:
    status = FONT_ENGINE_OUT_OF_MEMORY;
cleanup:
    free(active);
    free(crossings);
    if (breaks != local_breaks) free(breaks);
    free(row);
    return status;
}

FontEngineStatus font_engine_rasterize_exact_fill(
    const FontRasterEdge *edges, uint32_t edge_count, unsigned char *coverage,
    int width, int height, int stride, uint32_t option_flags)
{
    return exact_fill(edges, edge_count, coverage, width, height, stride, option_flags, 0, 0, 0u);
}

FontEngineStatus font_engine_rasterize_exact_intersection(
    const FontRasterEdge *edges, uint32_t edge_count, const uint32_t *ends,
    const uint32_t *rules, uint32_t groups, unsigned char *coverage,
    int width, int height, int stride, uint32_t flags)
{
    uint32_t i;
    if (ends == 0 || rules == 0 || groups == 0u || groups > FE_EXACT_MAX_GROUPS ||
        ends[groups - 1u] != edge_count) return FONT_ENGINE_INVALID_ARGUMENT;
    for (i = 0u; i < groups; ++i) {
        if (ends[i] > edge_count || (i != 0u && ends[i] < ends[i - 1u]))
            return FONT_ENGINE_INVALID_ARGUMENT;
        if (ends[i] == (i == 0u ? 0u : ends[i - 1u])) return FONT_ENGINE_OK;
    }
    return exact_fill(edges, edge_count, coverage, width, height, stride, flags, ends, rules, groups);
}
