#include "fontengine/core/FontEngineShpRasterPath.h"

#include <math.h>

typedef struct Point {
    double x, y;
} Point;

static Point midpoint(Point a, Point b)
{
    Point p;
    p.x = (a.x + b.x) * 0.5;
    p.y = (a.y + b.y) * 0.5;
    return p;
}

static double distance_squared(Point a, Point d, Point p)
{
    double dx = d.x - a.x, dy = d.y - a.y;
    double length = dx * dx + dy * dy, t = 0.0;
    if (length > 0.0)
        t = fmax(0.0, fmin(1.0, ((p.x - a.x) * dx + (p.y - a.y) * dy) / length));
    dx = p.x - (a.x + t * dx);
    dy = p.y - (a.y + t * dy);
    return dx * dx + dy * dy;
}

static FontEngineStatus flatten(ShpRasterPath *path, Point a, Point b, Point c, Point d,
                                   double tolerance, uint32_t depth)
{
    Point ab, bc, cd, abc, bcd, middle;
    FontEngineStatus status;
    if (depth >= 16u || (distance_squared(a, d, b) <= tolerance && distance_squared(a, d, c) <= tolerance)) {
        status = fe_shp_raster_append_segment(path, a.x, a.y, d.x, d.y, path->continuous);
        path->continuous = 1;
        return status;
    }
    ab = midpoint(a, b);
    bc = midpoint(b, c);
    cd = midpoint(c, d);
    abc = midpoint(ab, bc);
    bcd = midpoint(bc, cd);
    middle = midpoint(abc, bcd);
    status = flatten(path, a, ab, abc, middle, tolerance, depth + 1u);
    return status == FONT_ENGINE_OK ? flatten(path, middle, bcd, cd, d, tolerance, depth + 1u) : status;
}

FontEngineStatus fe_shp_raster_cubic(ShpRasterPath *path, double x, double y, double x1, double y1,
                                         double x2, double y2, double x3, double y3, double flatness,
                                         uint32_t depth)
{
    Point a, b, c, d;
    a.x = x;
    a.y = y;
    b.x = x1;
    b.y = y1;
    c.x = x2;
    c.y = y2;
    d.x = x3;
    d.y = y3;
    return flatten(path, a, b, c, d, flatness * flatness, depth);
}
