#include "fontengine/reader/Os2ArcGeometry.h"
#include <math.h>

static Os2ArcPoint transform(const Os2ArcParameters *p, double cx, double cy, double scale,
                                  double x, double y)
{
    Os2ArcPoint point;
    point.x = cx + scale * (p->p * x + p->r * y);
    point.y = cy + scale * (p->s * x + p->q * y);
    return point;
}

unsigned int fe_os2_arc_segments(const Os2ArcParameters *p, double cx, double cy,
                                   double multiplier, double start_degrees, double sweep_degrees,
                                   Os2ArcPoint *start, Os2ArcSegment segments[4])
{
    const double radians = 0.01745329251994329577;
    unsigned int count, index;
    double angle, step, k;
    if (sweep_degrees < 0.0 || sweep_degrees > 360.0)
        return 0u;
    angle = fmod(start_degrees, 360.0) * radians;
    *start = transform(p, cx, cy, multiplier, cos(angle), sin(angle));
    if (sweep_degrees == 0.0)
        return 0u;
    count = (unsigned int)ceil(sweep_degrees / 90.0);
    step = sweep_degrees * radians / (double)count;
    k = (4.0 / 3.0) * tan(step / 4.0);
    for (index = 0u; index < count; ++index) {
        double end = angle + step;
        double x0 = cos(angle), y0 = sin(angle), x1 = cos(end), y1 = sin(end);
        segments[index].control1 = transform(p, cx, cy, multiplier, x0 - k * y0, y0 + k * x0);
        segments[index].control2 = transform(p, cx, cy, multiplier, x1 + k * y1, y1 - k * x1);
        segments[index].end = transform(p, cx, cy, multiplier, x1, y1);
        angle = end;
    }
    return count;
}

static uint16_t arc_read_le16(const unsigned char *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t arc_read_le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int emit_segments(Os2OutlineSink *sink, const Os2ArcSegment *segments,
                         unsigned int count, int32_t ascent)
{
    unsigned int index;
    for (index = 0u; index < count; ++index) {
        const Os2ArcSegment *s = &segments[index];
        if (!fe_os2_outline_cubic(sink, s->control1.x, (double)ascent - s->control1.y,
                                  s->control2.x, (double)ascent - s->control2.y,
                                  s->end.x, (double)ascent - s->end.y))
            return 0;
    }
    return 1;
}

int fe_os2_outline_arc(const unsigned char *bytes, uint32_t start, uint32_t end, int32_t ascent,
                    int given, int full, const Os2ArcParameters *parameters,
                    double *x, double *y, int *has_current, Os2OutlineSink *sink)
{
    uint32_t length = end - start, pos = start;
    double cx = *x, cy = *y, multiplier, angle = 0.0, sweep = 360.0;
    Os2ArcPoint first;
    Os2ArcSegment segments[4];
    unsigned int count;
    if (length != (uint32_t)((given ? 4 : 0) + (full ? 2 : 14)) || (!given && !*has_current))
        return 0;
    if (given && !full) {
        if (!fe_os2_outline_close(sink))
            return 0;
        *x = (double)(int16_t)arc_read_le16(bytes + pos);
        *y = (double)(int16_t)arc_read_le16(bytes + pos + 2u);
        pos += 4u;
    }
    if (given || !full) {
        cx = (double)(int16_t)arc_read_le16(bytes + pos);
        cy = (double)(int16_t)arc_read_le16(bytes + pos + 2u);
        pos += 4u;
    }
    multiplier = (double)arc_read_le16(bytes + pos) / 256.0;
    if (!full) {
        uint32_t a = arc_read_le32(bytes + pos + 2u), b = arc_read_le32(bytes + pos + 6u);
        if (a > 0x7fffffffu || b > 0x7fffffffu)
            return 0;
        angle = fmod((double)a / 65536.0, 360.0);
        sweep = (double)b / 65536.0;
    }
    /* GpiPartialArc draws a full arc followed by the remainder when the
       sweep exceeds 360 degrees. Keep the start point and contour continuous. */
    count = fe_os2_arc_segments(parameters, cx, cy, multiplier, angle,
                                 sweep >= 360.0 ? 360.0 : sweep, &first, segments);
    if (full && !fe_os2_outline_close(sink))
        return 0;
    if (!full && !fe_os2_outline_point(sink, *x, (double)ascent - *y))
        return 0;
    if (!fe_os2_outline_point(sink, first.x, (double)ascent - first.y))
        return 0;
    if (!emit_segments(sink, segments, count, ascent))
        return 0;
    if (sweep > 360.0) {
        Os2ArcPoint unused;
        count = fe_os2_arc_segments(parameters, cx, cy, multiplier, angle,
                                     fmod(sweep, 360.0), &unused, segments);
        if (!emit_segments(sink, segments, count, ascent))
            return 0;
        if (count == 0u) {
            *x = first.x;
            *y = first.y;
        }
    }
    if (full) {
        if (!fe_os2_outline_close(sink))
            return 0;
        *x = cx;
        *y = cy;
    } else if (count != 0u) {
        *x = segments[count - 1u].end.x;
        *y = segments[count - 1u].end.y;
    } else {
        *x = first.x;
        *y = first.y;
    }
    *has_current = 1;
    return 1;
}

