#include "fontengine/reader/Os2OutlineReader.h"

#include <math.h>

typedef struct FilletPoint {
    double x, y;
} FilletPoint;

typedef struct FilletCurve {
    FilletPoint start, control, end;
    double weight;
} FilletCurve;

/* GPI sharpness is the ratio at the midpoint of the rational quadratic. */
static FilletPoint evaluate(const FilletCurve *curve, double t, FilletPoint *derivative)
{
    double u = 1.0 - t, a = u*u, b = 2.0*curve->weight*t*u, c = t*t;
    double da = -2.0*u, db = 2.0*curve->weight*(1.0-2.0*t), dc = 2.0*t;
    double denominator = a+b+c, change = da+db+dc;
    FilletPoint p;
    p.x = (a*curve->start.x + b*curve->control.x + c*curve->end.x) / denominator;
    p.y = (a*curve->start.y + b*curve->control.y + c*curve->end.y) / denominator;
    if (derivative != 0) {
        derivative->x = (da*curve->start.x + db*curve->control.x + dc*curve->end.x - p.x*change) / denominator;
        derivative->y = (da*curve->start.y + db*curve->control.y + dc*curve->end.y - p.y*change) / denominator;
    }
    return p;
}

static int approximate(Os2OutlineSink *sink, const FilletCurve *curve, double lo, double hi,
                       double ascent, unsigned int depth)
{
    FilletPoint a, b, da, db, c, d;
    double span = (hi-lo) / 3.0;
    unsigned int i;
    int accurate = 1;
    a = evaluate(curve, lo, &da);
    b = evaluate(curve, hi, &db);
    c.x = a.x + span*da.x; c.y = a.y + span*da.y;
    d.x = b.x - span*db.x; d.y = b.y - span*db.y;
    for (i = 1u; i <= 3u; ++i) {
        double t = (double)i / 4.0, u = 1.0-t;
        FilletPoint exact = evaluate(curve, lo + (hi-lo)*t, 0);
        double x = u*u*u*a.x + 3.0*u*u*t*c.x + 3.0*u*t*t*d.x + t*t*t*b.x;
        double y = u*u*u*a.y + 3.0*u*u*t*c.y + 3.0*u*t*t*d.y + t*t*t*b.y;
        if (fabs(x-exact.x) > 0.01 || fabs(y-exact.y) > 0.01) accurate = 0;
    }
    if (!accurate && depth < 16u) {
        double middle = (lo+hi)*0.5;
        return approximate(sink, curve, lo, middle, ascent, depth+1u) &&
               approximate(sink, curve, middle, hi, ascent, depth+1u);
    }
    if (!accurate) return 0;
    return fe_os2_outline_cubic(sink, c.x, ascent-c.y, d.x, ascent-d.y, b.x, ascent-b.y);
}

int fe_os2_outline_fillet(Os2OutlineSink *sink, double x0, double y0, double cx, double cy,
                           double x1, double y1, double weight, double ascent)
{
    FilletCurve curve;
    if (weight < 0.0) return 0;
    if (weight == 0.0)
        return fe_os2_outline_point(sink, x1, ascent-y1);
    curve.start.x = x0; curve.start.y = y0;
    curve.control.x = cx; curve.control.y = cy;
    curve.end.x = x1; curve.end.y = y1;
    curve.weight = weight;
    return approximate(sink, &curve, 0.0, 1.0, ascent, 0u);
}
