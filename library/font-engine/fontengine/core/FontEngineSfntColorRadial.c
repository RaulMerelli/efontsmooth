#include "fontengine/core/FontEngineSfntColorRadial.h"

#include <float.h>
#include <math.h>

/* Two-component arithmetic is used only near cancellation. MSVC's long double
 * has the same precision as double. The split product preserves the low bits
 * needed to distinguish a tangent from a point outside the cone. */
typedef struct RadialPair {
    double hi;
    double lo;
} RadialPair;

static RadialPair radial_sum(double a, double b)
{
    RadialPair p;
    double v;
    p.hi = a + b;
    v = p.hi - a;
    p.lo = (a - (p.hi - v)) + (b - v);
    return p;
}

static RadialPair radial_product(double a, double b)
{
    RadialPair p;
    double ca = 134217729.0 * a;
    double cb = 134217729.0 * b;
    double ah = ca - (ca - a);
    double bh = cb - (cb - b);
    double al = a - ah;
    double bl = b - bh;
    p.hi = a * b;
    p.lo = ((ah * bh - p.hi) + ah * bl + al * bh) + al * bl;
    return p;
}

static RadialPair radial_add(RadialPair a, RadialPair b)
{
    RadialPair p = radial_sum(a.hi, b.hi);
    p.lo += a.lo + b.lo;
    return radial_sum(p.hi, p.lo);
}

static RadialPair radial_subtract(RadialPair a, RadialPair b)
{
    b.hi = -b.hi;
    b.lo = -b.lo;
    return radial_add(a, b);
}

static RadialPair radial_multiply(RadialPair a, RadialPair b)
{
    RadialPair p = radial_product(a.hi, b.hi);
    p.lo += a.hi * b.lo + a.lo * b.hi;
    return radial_sum(p.hi, p.lo);
}

static void radial_precise(double vx, double vy, double dr, double px, double py, double r0, double *a,
                           double *dot, double *c, double *disc)
{
    RadialPair aa =
        radial_subtract(radial_add(radial_product(vx, vx), radial_product(vy, vy)), radial_product(dr, dr));
    RadialPair bb =
        radial_add(radial_add(radial_product(px, vx), radial_product(py, vy)), radial_product(r0, dr));
    RadialPair cc =
        radial_subtract(radial_add(radial_product(px, px), radial_product(py, py)), radial_product(r0, r0));
    RadialPair dd = radial_subtract(radial_multiply(bb, bb), radial_multiply(aa, cc));
    *a = aa.hi + aa.lo;
    *dot = bb.hi + bb.lo;
    *c = cc.hi + cc.lo;
    *disc = dd.hi + dd.lo;
}

/* At the cone tip both coordinates coincide with the zero-radius circle.
 * Testing the products avoids accepting a rounded positive radius. */
static int radial_at_tip(double px, double py, double vx, double vy, double r0, double dr)
{
    RadialPair x = radial_add(radial_product(px, dr), radial_product(r0, vx));
    RadialPair y = radial_add(radial_product(py, dr), radial_product(r0, vy));
    return x.hi == 0.0 && x.lo == 0.0 && y.hi == 0.0 && y.lo == 0.0;
}

int font_engine_colr_radial_offset(double x0, double y0, double r0, double x1, double y1, double r1,
                                       double x, double y, double *offset)
{
    double vx = x1 - x0;
    double vy = y1 - y0;
    double dr = r1 - r0;
    double px = x - x0;
    double py = y - y0;
    double a = vx * vx + vy * vy - dr * dr;
    double dot = px * vx + py * vy + r0 * dr;
    double c = px * px + py * py - r0 * r0;
    double disc = dot * dot - a * c;
    double a_scale = vx * vx + vy * vy + dr * dr;
    double d_scale = dot * dot + fabs(a * c);
    double q;
    double t0;
    double t1;
    double t;
    if (vx == 0.0 && vy == 0.0 && dr == 0.0)
        return 0;
    if (fabs(a) <= 32.0 * DBL_EPSILON * a_scale || fabs(disc) <= 32.0 * DBL_EPSILON * d_scale)
        radial_precise(vx, vy, dr, px, py, r0, &a, &dot, &c, &disc);
    if (a != 0.0 && dr != 0.0 && radial_at_tip(px, py, vx, vy, r0, dr))
        return 0;
    if (a == 0.0) {
        if (dot == 0.0)
            return 0;
        t = c / (2.0 * dot);
    } else {
        if (disc < 0.0)
            return 0;
        /* The product of the roots is c/a. This avoids subtracting two
         * nearly equal values when one root is much smaller than the other. */
        q = dot + (dot < 0.0 ? -sqrt(disc) : sqrt(disc));
        if (q == 0.0) {
            t = 0.0;
        } else {
            t0 = q / a;
            t1 = c / q;
            t = t0 > t1 ? t0 : t1;
            if (r0 + t * dr <= 0.0)
                t = t0 < t1 ? t0 : t1;
        }
    }
    if (r0 + t * dr <= 0.0)
        return 0;
    *offset = t;
    return 1;
}
