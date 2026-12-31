#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <string.h>

static int push(PsExecution *s, double n)
{
    PsValue *value;
    if (s->stack_count >= 256u || !isfinite(n))
        return 0;
    value = &s->stack[s->stack_count++];
    memset(value, 0, sizeof(*value));
    value->kind = FE_PS_NUMBER;
    value->number = n;
    return 1;
}

int fe_type3_tangent_arc(const unsigned char *op, uint32_t length, PsExecution *s)
{
    double v[5], x0, y0, ax, ay, bx, by, al, bl, cross, dot, turn, distance;
    double x1, y1, x2, y2;
    int returns = length == 5u && memcmp(op, "arcto", 5u) == 0;
    FontEngineVectorCommand c;
    if (!returns && !(length == 4u && memcmp(op, "arct", 4u) == 0))
        return -1;
    if (!fe_type3_pop_numbers(s, 5u, v) || !fe_type3_current_point(s, &x0, &y0) || v[4] < 0.0)
        return 0;
    ax = v[0] - x0;
    ay = v[1] - y0;
    bx = v[2] - v[0];
    by = v[3] - v[1];
    al = sqrt(ax * ax + ay * ay);
    bl = sqrt(bx * bx + by * by);
    cross = ax * by - ay * bx;
    memset(&c, 0, sizeof(c));
    c.opcode = FONT_ENGINE_VECTOR_LINE;
    if (al == 0.0 || bl == 0.0 || cross == 0.0 || v[4] == 0.0) {
        x1 = x2 = v[0];
        y1 = y2 = v[1];
        c.x1 = x1;
        c.y1 = y1;
        if (!fe_type3_append_mapped(s, c))
            return 0;
    } else {
        ax /= al;
        ay /= al;
        bx /= bl;
        by /= bl;
        cross = ax * by - ay * bx;
        dot = ax * bx + ay * by;
        turn = atan2(cross, dot);
        distance = v[4] * tan(fabs(turn) * 0.5);
        if (!isfinite(distance))
            return 0;
        x1 = v[0] - ax * distance;
        y1 = v[1] - ay * distance;
        x2 = v[0] + bx * distance;
        y2 = v[1] + by * distance;
        if (x1 != x0 || y1 != y0) {
            c.x1 = x1;
            c.y1 = y1;
            if (!fe_type3_append_mapped(s, c))
                return 0;
        }
        {
            double sign = turn > 0.0 ? 1.0 : -1.0;
            double cx = x1 - sign * ay * v[4], cy = y1 + sign * ax * v[4];
            double rx = x1 - cx, ry = y1 - cy;
            unsigned int i, count = (unsigned int)ceil(fabs(turn) / (3.14159265358979323846 * 0.5));
            double step, k, cs, sn;
            if (count == 0)
                return 0;
            step = turn / count;
            k = (4.0 / 3.0) * tan(step * 0.25);
            cs = cos(step);
            sn = sin(step);
            for (i = 0u; i < count; ++i) {
                double nx = rx * cs - ry * sn, ny = rx * sn + ry * cs;
                memset(&c, 0, sizeof(c));
                c.opcode = FONT_ENGINE_VECTOR_CUBIC;
                c.x1 = cx + rx - k * ry;
                c.y1 = cy + ry + k * rx;
                c.x2 = cx + nx + k * ny;
                c.y2 = cy + ny - k * nx;
                c.x3 = i + 1u == count ? x2 : cx + nx;
                c.y3 = i + 1u == count ? y2 : cy + ny;
                if (!fe_type3_append_mapped(s, c))
                    return 0;
                rx = nx;
                ry = ny;
            }
        }
    }
    s->current_x = x2;
    s->current_y = y2;
    return !returns || (push(s, x1) && push(s, y1) && push(s, x2) && push(s, y2));
}
