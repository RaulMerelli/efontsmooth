#include "fontengine/core/FontEngineShpDash.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define DASH_SEGMENT_LIMIT 524288u

typedef struct DashOutput {
    ShpRasterSegment *segments;
    uint32_t count, capacity, steps;
} DashOutput;

static int append(DashOutput *out, double x1, double y1, double x2, double y2, int join, double tx, double ty)
{
    ShpRasterSegment *s;
    if (out->count >= DASH_SEGMENT_LIMIT)
        return 0;
    if (out->count == out->capacity) {
        uint32_t capacity = out->capacity ? out->capacity * 2u : 32u;
        ShpRasterSegment *grown;
        if (capacity > DASH_SEGMENT_LIMIT)
            capacity = DASH_SEGMENT_LIMIT;
        grown = (ShpRasterSegment *)realloc(out->segments, (size_t)capacity * sizeof(*grown));
        if (!grown)
            return 0;
        out->segments = grown;
        out->capacity = capacity;
    }
    s = &out->segments[out->count++];
    memset(s, 0, sizeof(*s));
    s->x1 = x1;
    s->y1 = y1;
    s->x2 = x2;
    s->y2 = y2;
    s->joins_previous = join;
    /* A zero length dash retains its tangent for square line caps. */
    if (x1 == x2 && y1 == y2) {
        s->has_point_tangent = 1;
        s->point_tangent_x = tx;
        s->point_tangent_y = ty;
    }
    return 1;
}

static double segment_length(const ShpRasterSegment *s)
{
    double x = s->x2 - s->x1, y = s->y2 - s->y1;
    return sqrt(x * x + y * y);
}

static int rotate_seam(DashOutput *out, uint32_t first, uint32_t last_run)
{
    uint32_t n = out->count - last_run;
    ShpRasterSegment *tmp;
    if (last_run == first) {
        out->segments[out->count - 1u].closes_subpath = 1;
        return 1;
    }
    tmp = (ShpRasterSegment *)malloc((size_t)n * sizeof(*tmp));
    if (!tmp)
        return 0;
    memcpy(tmp, out->segments + last_run, (size_t)n * sizeof(*tmp));
    memmove(out->segments + first + n, out->segments + first, (size_t)(last_run - first) * sizeof(*tmp));
    memcpy(out->segments + first, tmp, (size_t)n * sizeof(*tmp));
    out->segments[first].joins_previous = 0;
    out->segments[first + n].joins_previous = 1;
    free(tmp);
    return 1;
}

static int dash_subpath(DashOutput *out, const ShpRasterSegment *s, uint32_t count, const double *pattern,
                        uint32_t n, double offset, double sum)
{
    uint32_t index = 0u, i, first = out->count, last_run = first;
    double remaining, prefix = 0.0;
    int active = 0, starts_on = 0, ends_on = 0;
    offset = fmod(offset, sum);
    if (offset < 0.0)
        offset += sum;
    while (index + 1u < n && prefix + pattern[index] < offset) {
        prefix += pattern[index];
        ++index;
    }
    remaining = prefix + pattern[index] - offset;
    for (i = 0u; i < count; ++i) {
        double len = segment_length(&s[i]), pos = 0.0;
        double dx = s[i].x2 - s[i].x1, dy = s[i].y2 - s[i].y1;
        if (len == 0.0)
            continue;
        while (pos < len) {
            double take, end, x1, y1, x2, y2;
            if (++out->steps > DASH_SEGMENT_LIMIT * 4u)
                return 0;
            if (remaining <= 0.0) {
                if ((index & 1u) == 0u && pattern[index] == 0.0) {
                    x1 = s[i].x1 + dx * (pos / len);
                    y1 = s[i].y1 + dy * (pos / len);
                    if (!append(out, x1, y1, x1, y1, 0, dx / len, dy / len))
                        return 0;
                }
                index = (index + 1u) % n;
                remaining = pattern[index];
                active = 0;
                continue;
            }
            take = remaining < len - pos ? remaining : len - pos;
            end = pos + take;
            if (!(end > pos))
                return 0;
            if ((index & 1u) == 0u) {
                x1 = pos == 0.0 ? s[i].x1 : s[i].x1 + dx * (pos / len);
                y1 = pos == 0.0 ? s[i].y1 : s[i].y1 + dy * (pos / len);
                x2 = end == len ? s[i].x2 : s[i].x1 + dx * (end / len);
                y2 = end == len ? s[i].y2 : s[i].y1 + dy * (end / len);
                if (!active)
                    last_run = out->count;
                if (!append(out, x1, y1, x2, y2, active, dx / len, dy / len))
                    return 0;
                if (out->count == first + 1u && i == 0u && pos == 0.0)
                    starts_on = 1;
                active = 1;
                ends_on = 1;
            } else {
                active = 0;
                ends_on = 0;
            }
            pos = end;
            remaining -= take;
        }
    }
    if (s[count - 1u].closes_subpath && starts_on && ends_on && out->count > first)
        return rotate_seam(out, first, last_run);
    return 1;
}

FontEngineStatus fe_shp_dash_segments(const ShpRasterSegment *segments, uint32_t count,
                                          const double *pattern, uint32_t pattern_count, double offset,
                                          ShpRasterSegment **result, uint32_t *result_count)
{
    DashOutput out;
    double values[FE_SVG_DASH_LIMIT * 2u], sum = 0.0;
    uint32_t i, n, first;
    if (!result || !result_count || !pattern || !pattern_count || pattern_count > FE_SVG_DASH_LIMIT)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *result = 0;
    *result_count = 0u;
    memset(&out, 0, sizeof(out));
    n = (pattern_count & 1u) ? pattern_count * 2u : pattern_count;
    for (i = 0u; i < n; ++i) {
        values[i] = pattern[i % pattern_count];
        if (!(values[i] >= 0.0 && values[i] <= 1.0e30))
            return FONT_ENGINE_INVALID_ARGUMENT;
        sum += values[i];
    }
    if (!(sum > 0.0 && sum <= 1.0e32))
        return FONT_ENGINE_INVALID_ARGUMENT;
    first = 0u;
    while (first < count) {
        uint32_t last = first;
        while (last + 1u < count && !segments[last].closes_subpath && segments[last + 1u].joins_previous)
            ++last;
        if (!dash_subpath(&out, segments + first, last - first + 1u, values, n, offset, sum)) {
            free(out.segments);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        first = last + 1u;
    }
    *result = out.segments;
    *result_count = out.count;
    return FONT_ENGINE_OK;
}
