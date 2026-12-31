#include "fontengine/reader/Type3FontInternal.h"
#include "fontengine/abi/FontEngineType3Paint.h"

#include <math.h>
#include <string.h>

/* A sweep interval is the convex hull of its endpoint disks minus their
   intersection. Painting intervals in increasing parameter order implements
   the PostScript rule for overlapping circles. */
#define RADIAL_PI 3.14159265358979323846
#define RADIAL_PATH_CAPACITY 192u
#define RADIAL_STEPS 256u

typedef struct RadialPoint {
    double x, y;
} RadialPoint;

typedef struct RadialCircle {
    double x, y, r;
} RadialCircle;

typedef struct RadialPath {
    FontEngineVectorCommand commands[RADIAL_PATH_CAPACITY];
    uint32_t count;
} RadialPath;

static int radial_command(RadialPath *path, uint32_t opcode, double x, double y, double x2, double y2,
                          double x3, double y3)
{
    FontEngineVectorCommand *c;
    if (path->count >= RADIAL_PATH_CAPACITY)
        return 0;
    c = &path->commands[path->count++];
    memset(c, 0, sizeof(*c));
    c->opcode = (FontEngineVectorCommandOpcode)opcode;
    c->x1 = x;
    c->y1 = y;
    c->x2 = x2;
    c->y2 = y2;
    c->x3 = x3;
    c->y3 = y3;
    return 1;
}

static int radial_point(RadialPath *path, uint32_t op, double x, double y)
{
    return radial_command(path, op, x, y, 0, 0, 0, 0);
}

/* Cubic arcs of at most 45 degrees have radial error below 4.3e-6 r. */
static int radial_arc(RadialPath *path, RadialCircle c, double start, double sweep)
{
    uint32_t i, n;
    double step, a, b, k;
    if (c.r == 0.0 || sweep == 0.0)
        return 1;
    n = (uint32_t)ceil(fabs(sweep) / (RADIAL_PI / 4.0));
    if (n == 0u || n > 16u)
        return 0;
    step = sweep / n;
    for (i = 0u; i < n; ++i) {
        a = start + step * i;
        b = a + step;
        k = (4.0 / 3.0) * tan(step / 4.0);
        if (!radial_command(path, FONT_ENGINE_VECTOR_CUBIC, c.x + c.r * (cos(a) - k * sin(a)),
                            c.y + c.r * (sin(a) + k * cos(a)), c.x + c.r * (cos(b) + k * sin(b)),
                            c.y + c.r * (sin(b) - k * cos(b)), c.x + c.r * cos(b), c.y + c.r * sin(b)))
            return 0;
    }
    return 1;
}

static int radial_disk(RadialPath *path, RadialCircle c, int reverse)
{
    if (c.r <= 0.0)
        return 1;
    return radial_point(path, FONT_ENGINE_VECTOR_MOVE, c.x + c.r, c.y) &&
           radial_arc(path, c, 0.0, reverse ? -2.0 * RADIAL_PI : 2.0 * RADIAL_PI) &&
           radial_point(path, FONT_ENGINE_VECTOR_CLOSE, 0, 0);
}

static double radial_ccw(double a, double b)
{
    double delta = b - a;
    if (delta < 0.0)
        delta += 2.0 * RADIAL_PI;
    return delta;
}

static int radial_band(RadialPath *path, RadialCircle a, RadialCircle b)
{
    double dx = b.x - a.x, dy = b.y - a.y, d = hypot(dx, dy);
    double ux, uy, h, v, nx, ny, mx, my, na, nb;
    if (d <= fabs(a.r - b.r)) {
        RadialCircle outer = a.r >= b.r ? a : b;
        RadialCircle inner = a.r >= b.r ? b : a;
        if (d == 0.0 && a.r == b.r)
            return 1;
        return radial_disk(path, outer, 0) && radial_disk(path, inner, 1);
    }
    ux = dx / d;
    uy = dy / d;
    h = (a.r - b.r) / d;
    v = sqrt(fmax(0.0, 1.0 - h * h));
    nx = h * ux - v * -uy;
    ny = h * uy - v * ux;
    mx = h * ux + v * -uy;
    my = h * uy + v * ux;
    na = atan2(ny, nx);
    nb = atan2(my, mx);
    if (!radial_point(path, FONT_ENGINE_VECTOR_MOVE, a.x + a.r * nx, a.y + a.r * ny) ||
        !radial_point(path, FONT_ENGINE_VECTOR_LINE, b.x + b.r * nx, b.y + b.r * ny) ||
        !radial_arc(path, b, na, radial_ccw(na, nb)) ||
        !radial_point(path, FONT_ENGINE_VECTOR_LINE, a.x + a.r * mx, a.y + a.r * my) ||
        !radial_arc(path, a, nb, radial_ccw(nb, na)) ||
        !radial_point(path, FONT_ENGINE_VECTOR_CLOSE, 0, 0))
        return 0;
    if (d < a.r + b.r && a.r > 0.0 && b.r > 0.0) {
        double along = (a.r * a.r - b.r * b.r + d * d) / (2.0 * d);
        double height = sqrt(fmax(0.0, a.r * a.r - along * along));
        double px = a.x + along * ux - height * uy, py = a.y + along * uy + height * ux;
        double qx = a.x + along * ux + height * uy, qy = a.y + along * uy - height * ux;
        double ap = atan2(py - a.y, px - a.x), aq = atan2(qy - a.y, qx - a.x);
        double bp = atan2(py - b.y, px - b.x), bq = atan2(qy - b.y, qx - b.x);
        /* P is the upper intersection. A traverses P to Q clockwise,
           B traverses Q to P clockwise, reversing the hull winding. */
        if (!radial_point(path, FONT_ENGINE_VECTOR_MOVE, px, py) ||
            !radial_arc(path, a, ap, -radial_ccw(aq, ap)) || !radial_arc(path, b, bq, -radial_ccw(bp, bq)) ||
            !radial_point(path, FONT_ENGINE_VECTOR_CLOSE, 0, 0))
            return 0;
    }
    return 1;
}

static RadialCircle radial_circle(const double c[6], double s)
{
    RadialCircle result;
    result.x = c[0] + s * (c[3] - c[0]);
    result.y = c[1] + s * (c[4] - c[1]);
    result.r = fmax(0.0, c[2] + s * (c[5] - c[2]));
    return result;
}

static int radial_paint(PsExecution *s, RadialPath *path, const double rgb[3], double partition)
{
    FontEngineVectorCommand *old_path = s->current_path;
    uint32_t old_count = s->current_path_count, old_capacity = s->current_path_capacity, i;
    uint32_t first = s->glyph->command_count;
    double old_color[3];
    int explicit_color = s->state.explicit_color, no_paint = s->state.no_paint, ok;
    if (path->count == 0u)
        return 1;
    for (i = 0u; i < path->count; ++i) {
        FontEngineVectorCommand *v = &path->commands[i];
        if ((v->opcode == FONT_ENGINE_VECTOR_MOVE || v->opcode == FONT_ENGINE_VECTOR_LINE ||
             v->opcode == FONT_ENGINE_VECTOR_CUBIC) &&
            !fe_type3_transform_point(&s->state, &v->x1, &v->y1))
            return 0;
        if (v->opcode == FONT_ENGINE_VECTOR_CUBIC &&
            (!fe_type3_transform_point(&s->state, &v->x2, &v->y2) ||
             !fe_type3_transform_point(&s->state, &v->x3, &v->y3)))
            return 0;
    }
    memcpy(old_color, s->state.color, sizeof(old_color));
    s->current_path = path->commands;
    s->current_path_count = path->count;
    s->current_path_capacity = RADIAL_PATH_CAPACITY;
    memcpy(s->state.color, rgb, sizeof(old_color));
    s->state.explicit_color = 1;
    s->state.no_paint = 0;
    s->glyph->has_color = 1;
    ok = fe_type3_flush_path(s, FONT_ENGINE_VECTOR_FILL);
    if (ok && partition != 0.0) {
        for (i = first; i < s->glyph->command_count; ++i)
            if (s->glyph->commands[i].opcode == FONT_ENGINE_VECTOR_COLOR) {
                s->glyph->commands[i].stroke_width = partition;
                break;
            }
    }
    s->current_path = old_path;
    s->current_path_count = old_count;
    s->current_path_capacity = old_capacity;
    memcpy(s->state.color, old_color, sizeof(old_color));
    s->state.explicit_color = explicit_color;
    s->state.no_paint = no_paint;
    return ok;
}

/* At internal tangency an infinite growing family fills a half-plane
   outside the last finite disk. Clip that half-plane to the finite bounds. */
static int radial_infinite(RadialPath *path, RadialCircle disk, double ux, double uy, const double bounds[4])
{
    RadialPoint input[4], output[8];
    double ax = disk.x - disk.r * ux, ay = disk.y - disk.r * uy;
    uint32_t i, n = 0u;
    input[0].x = input[3].x = bounds[0];
    input[1].x = input[2].x = bounds[2];
    input[0].y = input[1].y = bounds[1];
    input[2].y = input[3].y = bounds[3];
    for (i = 0u; i < 4u; ++i) {
        RadialPoint a = input[(i + 3u) % 4u], b = input[i];
        double va = (a.x - ax) * ux + (a.y - ay) * uy;
        double vb = (b.x - ax) * ux + (b.y - ay) * uy;
        if ((va >= 0.0) != (vb >= 0.0)) {
            double t = va / (va - vb);
            output[n].x = a.x + t * (b.x - a.x);
            output[n++].y = a.y + t * (b.y - a.y);
        }
        if (vb >= 0.0)
            output[n++] = b;
    }
    if (n < 3u)
        return 1;
    for (i = 0u; i < n; ++i)
        if (!radial_point(path, i == 0u ? FONT_ENGINE_VECTOR_MOVE : FONT_ENGINE_VECTOR_LINE,
                          output[i].x, output[i].y))
            return 0;
    return radial_point(path, FONT_ENGINE_VECTOR_CLOSE, 0, 0) && radial_disk(path, disk, 1);
}

int fe_type3_radial_shading(PsExecution *s, const double c[6], const double domain[2],
                             const double bounds[4], const int extend[2], const PsValue *function,
                             uint32_t components)
{
    double dx = c[3] - c[0], dy = c[4] - c[1], dr = c[5] - c[2];
    double a = dx * dx + dy * dy - dr * dr;
    double px = fmax(fabs(bounds[0] - c[0]), fabs(bounds[2] - c[0]));
    double py = fmax(fabs(bounds[1] - c[1]), fabs(bounds[3] - c[1]));
    double bmax = 2.0 * (px * fabs(dx) + py * fabs(dy) + fabs(c[2] * dr));
    double cmax = px * px + py * py + c[2] * c[2];
    double low = 0.0, high = 1.0, limit, rgb[3];
    uint32_t i;
    int tangent;
    PsClip clip;
    FontEngineVectorCommand clip_commands[5];
    const PsClip *old_clip = s->state.clip;
    int ok = 0;
    if (c[2] < 0.0 || c[5] < 0.0 || !isfinite(a) || !isfinite(bmax) || !isfinite(cmax))
        return 0;
    if (c[2] == 0.0 && c[5] == 0.0)
        return 1;
    tangent = a == 0.0 && dr != 0.0;
    if (a != 0.0) {
        limit = (bmax + sqrt(bmax * bmax + 4.0 * fabs(a) * cmax)) / (2.0 * fabs(a)) + 1.0;
        if (!isfinite(limit) || limit > 1e12)
            return 0;
        if (extend[0])
            low = -limit;
        if (extend[1])
            high = limit;
    } else if (!tangent && (dx != 0.0 || dy != 0.0 || dr != 0.0)) {
        /* Equal centers and radii were handled above. */
        return 0;
    }
    /* Bound concentric extension circles by the finite clip. All points in
       the rectangle are at most the farthest corner distance from the center. */
    if (dx == 0.0 && dy == 0.0 && dr != 0.0) {
        double radius = hypot(px, py) + 1.0;
        double edge = (radius - c[2]) / dr;
        if (dr > 0.0)
            high = fmin(high, fmax(1.0, edge));
        else
            low = fmax(low, fmin(0.0, edge));
    }
    if (dr > 0.0)
        low = fmax(low, -c[2] / dr);
    else if (dr < 0.0)
        high = fmin(high, -c[2] / dr);
    memset(&clip, 0, sizeof(clip));
    memset(clip_commands, 0, sizeof(clip_commands));
    clip_commands[0].opcode = FONT_ENGINE_VECTOR_MOVE;
    clip_commands[0].x1 = bounds[0];
    clip_commands[0].y1 = bounds[1];
    clip_commands[1].opcode = clip_commands[2].opcode = clip_commands[3].opcode = FONT_ENGINE_VECTOR_LINE;
    clip_commands[1].x1 = bounds[2];
    clip_commands[1].y1 = bounds[1];
    clip_commands[2].x1 = bounds[2];
    clip_commands[2].y1 = bounds[3];
    clip_commands[3].x1 = bounds[0];
    clip_commands[3].y1 = bounds[3];
    clip_commands[4].opcode = FONT_ENGINE_VECTOR_CLOSE;
    for (i = 0u; i < 4u; ++i)
        if (!fe_type3_transform_point(&s->state, &clip_commands[i].x1, &clip_commands[i].y1))
            return 0;
    clip.previous = old_clip;
    clip.commands = clip_commands;
    clip.count = 5u;
    clip.opcode = FONT_ENGINE_VECTOR_CLIP;
    s->state.clip = &clip;
    if (dx == 0.0 && dy == 0.0 && dr == 0.0) {
        /* Ghostscript extends the starting circle inward for coincident circles.
           There is no nonzero sweep and no exterior extension. */
        RadialPath path;
        path.count = 0u;
        if (!extend[0] || (radial_disk(&path, radial_circle(c, 0.0), 0) &&
                           fe_type3_shading_color(s, function, domain[0], components, rgb) &&
                           radial_paint(s, &path, rgb, 0.0)))
            ok = 1;
        goto cleanup;
    }
    /* Establish the complete opaque painted region before the color bands.
       Adjacent antialiased vector fills otherwise leave translucent seams. */
    {
        RadialPath base;
        RadialCircle first, last;
        base.count = 0u;
        if (tangent && ((dr > 0.0 && extend[1]) || (dr < 0.0 && extend[0]))) {
            RadialCircle boundary =
                radial_circle(c, dr > 0.0 ? (extend[0] ? -c[2] / dr : 0.0) : (extend[1] ? -c[2] / dr : 1.0));
            if (!radial_infinite(&base, boundary, dx / dr, dy / dr, bounds))
                goto cleanup;
        } else {
            double begin = extend[0] ? low : 0.0;
            double end = extend[1] ? high : 1.0;
            if (tangent && dr > 0.0 && extend[0])
                begin = -c[2] / dr;
            if (tangent && dr < 0.0 && extend[1])
                end = -c[2] / dr;
            first = radial_circle(c, begin);
            last = radial_circle(c, end);
            if (!radial_band(&base, first, last))
                goto cleanup;
        }
        if (!fe_type3_shading_color(s, function, domain[0], components, rgb) ||
            !radial_paint(s, &base, rgb, FE_TYPE3_PAINT_PARTITION_BEGIN))
            goto cleanup;
    }
    /* Extensions are constant-colored. At internal tangency the growing
       extension has an unbounded parameter and uses the limiting half-plane. */
    for (i = 1u; i <= RADIAL_STEPS + 1u; ++i) {
        double lo, hi, t;
        RadialPath path;
        RadialCircle ca, cb;
        int infinite = 0;
        path.count = 0u;
        /* The base already supplies the starting extension color. */
        if (i == RADIAL_STEPS + 1u) {
            if (!extend[1])
                continue;
            lo = 1.0;
            hi = high;
            t = domain[1];
            infinite = tangent && dr > 0.0;
        } else {
            lo = (double)(i - 1u) / RADIAL_STEPS;
            /* Include the end extension in every cumulative set. */
            hi = extend[1] ? high : 1.0;
            if (tangent && dr < 0.0 && extend[1])
                hi = -c[2] / dr;
            t = domain[0] + (domain[1] - domain[0]) * ((double)i - 0.5) / RADIAL_STEPS;
        }
        if (i <= RADIAL_STEPS && tangent && dr > 0.0 && extend[1]) {
            if (!radial_infinite(&path, radial_circle(c, lo), dx / dr, dy / dr, bounds))
                goto cleanup;
        } else if (infinite) {
            RadialCircle disk = radial_circle(c, dr > 0.0 ? 1.0 : 0.0);
            if (!radial_infinite(&path, disk, dx / dr, dy / dr, bounds))
                goto cleanup;
        } else {
            if (tangent && i == RADIAL_STEPS + 1u && dr < 0.0)
                hi = -c[2] / dr;
            if (hi <= lo)
                continue;
            ca = radial_circle(c, lo);
            cb = radial_circle(c, hi);
            if (!radial_band(&path, ca, cb))
                goto cleanup;
        }
        if (!fe_type3_shading_color(s, function, t, components, rgb) ||
            !radial_paint(s, &path, rgb, FE_TYPE3_PAINT_PARTITION_NEXT))
            goto cleanup;
    }
    ok = 1;
cleanup:
    s->state.clip = old_clip;
    return ok;
}
