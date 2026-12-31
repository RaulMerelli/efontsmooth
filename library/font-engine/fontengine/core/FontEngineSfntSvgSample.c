#include "fontengine/core/FontEngineSfntSvg.h"

#include <math.h>

static unsigned char linear_to_srgb(double c)
{
    double v = c <= 0.0031308 ? 12.92 * c : 1.055 * pow(c, 1.0 / 2.4) - 0.055;
    return (unsigned char)(fmax(0.0, fmin(1.0, v)) * 255.0 + 0.5);
}

void fe_ot_svg_paint_sample(const OtSvgPaint *p, double x, double y, unsigned char rgba[4])
{
    uint32_t a, b, k;
    double t = 0.0, u, v;
    if (!p->gradient || p->stop_count == 0u) {
        rgba[0] = (unsigned char)(p->color >> 24);
        rgba[1] = (unsigned char)(p->color >> 16);
        rgba[2] = (unsigned char)(p->color >> 8);
        rgba[3] = (unsigned char)p->color;
        return;
    }
    u = p->inverse[0] * x + p->inverse[2] * y + p->inverse[4];
    v = p->inverse[1] * x + p->inverse[3] * y + p->inverse[5];
    if (p->gradient == 1) {
        double dx = p->x2 - p->x1, dy = p->y2 - p->y1, d = dx * dx + dy * dy;
        if (d > 0.0)
            t = ((u - p->x1) * dx + (v - p->y1) * dy) / d;
        else
            t = 1.0;
    } else {
        double dx = p->x1 - p->fx, dy = p->y1 - p->fy, px = u - p->fx, py = v - p->fy;
        double aa = dx * dx + dy * dy - p->radius * p->radius;
        double bb = -2.0 * (px * dx + py * dy), cc = px * px + py * py;
        double disc = bb * bb - 4.0 * aa * cc;
        if (fabs(aa) < 1.0e-15)
            t = bb != 0.0 ? -cc / bb : 1.0;
        else if (disc >= 0.0) {
            double r1 = (-bb - sqrt(disc)) / (2.0 * aa), r2 = (-bb + sqrt(disc)) / (2.0 * aa);
            t = fmax(r1, r2);
        } else
            t = 1.0;
    }
    if (p->spread == 1)
        t -= floor(t);
    else if (p->spread == 2) {
        t = fmod(t, 2.0);
        if (t < 0.0)
            t += 2.0;
        if (t > 1.0)
            t = 2.0 - t;
    }
    if (t < p->stops[0].offset) {
        a = b = 0u;
        u = 0.0;
    } else {
        a = 0u;
        while (a + 1u < p->stop_count && t >= p->stops[a + 1u].offset)
            ++a;
        b = a + 1u < p->stop_count ? a + 1u : a;
        u = b == a || p->stops[b].offset == p->stops[a].offset
                ? 0.0
                : (t - p->stops[a].offset) / (p->stops[b].offset - p->stops[a].offset);
    }
    for (k = 0u; k < 4u; ++k) {
        unsigned int ca = (p->stops[a].color >> (24u - 8u * k)) & 255u,
                     cb = (p->stops[b].color >> (24u - 8u * k)) & 255u;
        if (p->linear_rgb && k < 3u && a != b)
            rgba[k] =
                linear_to_srgb(p->stops[a].linear[k] + (p->stops[b].linear[k] - p->stops[a].linear[k]) * u);
        else
            rgba[k] = (unsigned char)((double)ca + ((double)cb - (double)ca) * u + 0.5);
    }
}
