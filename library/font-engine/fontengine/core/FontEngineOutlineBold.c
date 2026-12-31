#include "fontengine/core/FontEngineGlyphImageTransform.h"

#include <math.h>
#include <stdlib.h>

typedef struct BoldPoint {
    double x, y;
    double *out_x, *out_y;
} BoldPoint;

static void add_point(BoldPoint *points, uint32_t *count, double *x, double *y)
{
    BoldPoint *point = &points[(*count)++];
    point->x = *x;
    point->y = *y;
    point->out_x = x;
    point->out_y = y;
}

static uint32_t contour_points(FontEngineOutlineCommand *commands, uint32_t first, uint32_t end,
                               BoldPoint *points)
{
    uint32_t i, n = 0u;
    for (i = first; i < end; ++i) {
        FontEngineOutlineCommand *c = &commands[i];
        if (c->opcode == FONT_ENGINE_OUTLINE_MOVE || c->opcode == FONT_ENGINE_OUTLINE_LINE ||
            c->opcode == FONT_ENGINE_OUTLINE_QUADRATIC || c->opcode == FONT_ENGINE_OUTLINE_CUBIC)
            add_point(points, &n, &c->x1, &c->y1);
        if (c->opcode == FONT_ENGINE_OUTLINE_QUADRATIC || c->opcode == FONT_ENGINE_OUTLINE_CUBIC)
            add_point(points, &n, &c->x2, &c->y2);
        if (c->opcode == FONT_ENGINE_OUTLINE_CUBIC)
            add_point(points, &n, &c->x3, &c->y3);
    }
    return n;
}

static void embolden_contour(BoldPoint *p, uint32_t n, double half, double orientation)
{
    uint32_t i, start, visited = 0u;
    if (n < 3u) return;
    /* Start at a distinct point so a repeated closing point joins the first group. */
    for (start = 0u; start < n; ++start) {
        uint32_t previous = (start + n - 1u) % n;
        if (p[start].x != p[previous].x || p[start].y != p[previous].y) break;
    }
    if (start == n) return;
    i = start;
    while (visited < n) {
        uint32_t a = (i + n - 1u) % n, b = (i + 1u) % n, group = 1u, k;
        double ix = 0.0, iy = 0.0, ox = 0.0, oy = 0.0, il = 0.0, ol = 0.0, dot, sx = 0.0, sy = 0.0;
        while (group < n && p[b].x == p[i].x && p[b].y == p[i].y) {
            ++group;
            b = (b + 1u) % n;
        }
        ix = p[i].x - p[a].x; iy = p[i].y - p[a].y;
        ox = p[b].x - p[i].x; oy = p[b].y - p[i].y;
        il = sqrt(ix * ix + iy * iy); ol = sqrt(ox * ox + oy * oy);
        if (il > 0.0 && ol > 0.0) {
            ix /= il; iy /= il; ox /= ol; oy /= ol;
            dot = ix * ox + iy * oy;
            if (dot > -0.9375) {
                sx = orientation * (iy + oy) * half / (1.0 + dot);
                sy = -orientation * (ix + ox) * half / (1.0 + dot);
            }
        }
        for (k = 0u; k < group; ++k) {
            uint32_t index = (i + k) % n;
            *p[index].out_x = p[index].x + half + sx;
            *p[index].out_y = p[index].y + half + sy;
        }
        visited += group;
        i = b;
    }
}

FontEngineStatus font_engine_outline_embolden(FontEngineOutlineCommand *commands, uint32_t count,
                                                      double strength)
{
    BoldPoint *points;
    uint32_t first, end, n, i;
    double area = 0.0;
    if (count == 0u || strength == 0.0) return FONT_ENGINE_OK;
    if (commands == 0 || count > ((size_t)-1) / (3u * sizeof(*points)))
        return FONT_ENGINE_OUT_OF_MEMORY;
    points = (BoldPoint *)malloc((size_t)count * 3u * sizeof(*points));
    if (points == 0) return FONT_ENGINE_OUT_OF_MEMORY;
    for (first = 0u; first < count; first = end) {
        end = first + 1u;
        while (end < count && commands[end].opcode != FONT_ENGINE_OUTLINE_MOVE &&
               commands[end - 1u].opcode != FONT_ENGINE_OUTLINE_CLOSE) ++end;
        n = contour_points(commands, first, end, points);
        for (i = 0u; i < n; ++i) {
            uint32_t j = (i + 1u) % n;
            area += points[i].x * points[j].y - points[j].x * points[i].y;
        }
    }
    if (area != 0.0) {
        for (first = 0u; first < count; first = end) {
            end = first + 1u;
            while (end < count && commands[end].opcode != FONT_ENGINE_OUTLINE_MOVE &&
                   commands[end - 1u].opcode != FONT_ENGINE_OUTLINE_CLOSE) ++end;
            n = contour_points(commands, first, end, points);
            embolden_contour(points, n, strength * 0.5, area > 0.0 ? 1.0 : -1.0);
        }
    }
    free(points);
    return FONT_ENGINE_OK;
}
