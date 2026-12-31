#include "fontengine/reader/SvgFontReaderInternal.h"

#include <math.h>
#include <stdlib.h>

#define SVG_PATH_COMMAND_LIMIT 1000000u

typedef struct SvgPoint {
    double x;
    double y;
} SvgPoint;

static SvgPoint zero_point(void)
{
    SvgPoint point;
    point.x = 0.0;
    point.y = 0.0;
    return point;
}

static int append(FontEngineSvgPathCommand **commands, uint32_t *count, uint32_t *capacity, uint32_t type,
                  SvgPoint end, SvgPoint first, SvgPoint second, uint32_t maximum_total)
{
    FontEngineSvgPathCommand value;
    value.type = type;
    value.end_x = end.x;
    value.end_y = end.y;
    value.control1_x = first.x;
    value.control1_y = first.y;
    value.control2_x = second.x;
    value.control2_y = second.y;
    if (*count >= maximum_total)
        return 0;
    return fe_svg_font_append_command(commands, count, capacity, &value);
}

int fe_svg_font_append_command(FontEngineSvgPathCommand **commands, uint32_t *count, uint32_t *capacity,
                                const FontEngineSvgPathCommand *command)
{
    FontEngineSvgPathCommand *grown;
    uint32_t next;
    if (commands == 0 || count == 0 || capacity == 0 || command == 0 || *count >= SVG_PATH_COMMAND_LIMIT) {
        return 0;
    }
    if (*count == *capacity) {
        next = *capacity == 0u ? 16u : *capacity * 2u;
        if (next < *capacity || next > SVG_PATH_COMMAND_LIMIT)
            next = SVG_PATH_COMMAND_LIMIT;
        grown = (FontEngineSvgPathCommand *)realloc(*commands, (size_t)next * sizeof(**commands));
        if (grown == 0)
            return 0;
        *commands = grown;
        *capacity = next;
    }
    (*commands)[(*count)++] = *command;
    return 1;
}

int fe_svg_font_parse_number(const unsigned char *bytes, uint32_t length, uint32_t *position, double *value,
                              int comma_separators)
{
    double mantissa = 0.0, parsed, scale;
    uint32_t fractional_used = 0u, leading_fractional_zeros = 0u;
    uint32_t integer_extra = 0u, significant = 0u, explicit_exponent = 0u;
    uint32_t exponent_digits = 0u;
    int negative = 0, exponent_negative = 0, digits = 0, after_decimal = 0, nonzero = 0;
    while (*position < length &&
           (bytes[*position] == ' ' || bytes[*position] == '\t' || bytes[*position] == '\r' ||
            bytes[*position] == '\n' || (comma_separators && bytes[*position] == ','))) {
        ++*position;
    }
    if (*position < length && (bytes[*position] == '+' || bytes[*position] == '-')) {
        negative = bytes[*position] == '-';
        ++*position;
    }
    while (*position < length) {
        unsigned char ch = bytes[*position];
        uint32_t digit;
        if (ch >= '0' && ch <= '9') {
            digit = ch - '0';
            digits = 1;
            if (!nonzero && digit == 0u) {
                if (after_decimal && leading_fractional_zeros < 1000u)
                    ++leading_fractional_zeros;
            } else {
                nonzero = 1;
                if (significant < 18u) {
                    mantissa = mantissa * 10.0 + digit;
                    ++significant;
                    if (after_decimal)
                        ++fractional_used;
                } else if (!after_decimal) {
                    ++integer_extra;
                }
            }
            ++*position;
        } else if (ch == '.' && !after_decimal) {
            after_decimal = 1;
            ++*position;
        } else {
            break;
        }
    }
    if (!digits)
        return 0;
    if (*position < length && (bytes[*position] == 'e' || bytes[*position] == 'E')) {
        ++*position;
        if (*position < length && (bytes[*position] == '+' || bytes[*position] == '-')) {
            exponent_negative = bytes[*position] == '-';
            ++*position;
        }
        while (*position < length && bytes[*position] >= '0' && bytes[*position] <= '9') {
            if (explicit_exponent < 1001u)
                explicit_exponent = explicit_exponent * 10u + (bytes[*position] - '0');
            ++exponent_digits;
            ++*position;
        }
        if (exponent_digits == 0u)
            return 0;
    }
    if (integer_extra > 308u || explicit_exponent > 1000u)
        return 0;
    if (!nonzero) {
        *value = 0.0;
        return 1;
    }
    parsed = (double)((int)integer_extra - (int)fractional_used - (int)leading_fractional_zeros +
                      (exponent_negative ? -(int)explicit_exponent : (int)explicit_exponent));
    if (parsed > 308.0)
        return 0;
    scale = parsed < -400.0 ? 0.0 : pow(10.0, parsed);
    parsed = mantissa * scale;
    if (negative)
        parsed = -parsed;
    if (parsed != parsed || parsed > 1.0e9 || parsed < -1.0e9)
        return 0;
    *value = parsed;
    return 1;
}

static int read_number(const unsigned char *bytes, uint32_t length, uint32_t *position, double *value)
{
    return fe_svg_font_parse_number(bytes, length, position, value, 1);
}

static int read_flag(const unsigned char *bytes, uint32_t length, uint32_t *position, int *value)
{
    while (*position < length &&
           (bytes[*position] == ' ' || bytes[*position] == '\t' || bytes[*position] == '\r' ||
            bytes[*position] == '\n' || bytes[*position] == ','))
        ++*position;
    if (*position >= length || (bytes[*position] != '0' && bytes[*position] != '1'))
        return 0;
    *value = bytes[(*position)++] == '1';
    return 1;
}

static int read_point(const unsigned char *bytes, uint32_t length, uint32_t *position, SvgPoint *point)
{
    return read_number(bytes, length, position, &point->x) && read_number(bytes, length, position, &point->y);
}

static int is_letter(unsigned char value)
{
    return (value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z');
}

static int finite_point(SvgPoint point)
{
    return point.x == point.x && point.y == point.y && point.x <= 1.0e12 && point.x >= -1.0e12 &&
           point.y <= 1.0e12 && point.y >= -1.0e12;
}

static double vector_angle(double ux, double uy, double vx, double vy)
{
    return atan2(ux * vy - uy * vx, ux * vx + uy * vy);
}

static double arc_hypot(double x, double y)
{
    double scale = fabs(x) > fabs(y) ? fabs(x) : fabs(y);
    if (scale == 0.0)
        return 0.0;
    x /= scale;
    y /= scale;
    return scale * sqrt(x * x + y * y);
}

static SvgPoint ellipse_point(double cx, double cy, double cs, double sn, double rx, double ry, double angle)
{
    SvgPoint point;
    point.x = cx + cs * rx * cos(angle) - sn * ry * sin(angle);
    point.y = cy + sn * rx * cos(angle) + cs * ry * sin(angle);
    return point;
}

static SvgPoint ellipse_derivative(double cs, double sn, double rx, double ry, double angle)
{
    SvgPoint point;
    point.x = -cs * rx * sin(angle) - sn * ry * cos(angle);
    point.y = -sn * rx * sin(angle) + cs * ry * cos(angle);
    return point;
}

static int arc_to(FontEngineSvgPathCommand **commands, uint32_t *count, uint32_t *capacity, SvgPoint from,
                  SvgPoint to, double rx, double ry, double degrees, int large_arc, int sweep,
                  uint32_t maximum_total)
{
    double phi, cs, sn, dx, dy, xp, yp, lambda, scale;
    double sign, factor, cxp, cyp, cx, cy, radius_scale, nx, ny, norm;
    double ux, uy, vx, vy, start, delta, pi, step;
    uint32_t segments, index;
    rx = fabs(rx);
    ry = fabs(ry);
    if (from.x == to.x && from.y == to.y)
        return 1;
    if (rx == 0.0 || ry == 0.0)
        return append(commands, count, capacity, FONT_ENGINE_SVG_PATH_LINE, to, zero_point(),
                      zero_point(), maximum_total);
    phi = fmod(degrees, 360.0) * (acos(-1.0) / 180.0);
    cs = cos(phi);
    sn = sin(phi);
    dx = (from.x - to.x) / 2.0;
    dy = (from.y - to.y) / 2.0;
    xp = cs * dx + sn * dy;
    yp = -sn * dx + cs * dy;
    /* Normalize the radii before squaring: tiny valid radii can underflow. */
    radius_scale = rx > ry ? rx : ry;
    nx = rx / radius_scale;
    ny = ry / radius_scale;
    if (nx == 0.0 || ny == 0.0)
        return 0;
    scale = arc_hypot(xp / nx, yp / ny);
    if (!(scale <= 1.0e12))
        return 0;
    if (scale > radius_scale) {
        rx = nx * scale;
        ry = ny * scale;
    }
    ux = xp / rx;
    uy = yp / ry;
    norm = arc_hypot(ux, uy);
    if (!(norm > 0.0 && norm <= 1.000000000001))
        return 0;
    lambda = scale >= radius_scale || norm >= 1.0 - 1.0e-15 ? 1.0 : norm * norm;
    sign = (large_arc == sweep) ? -1.0 : 1.0;
    factor = sign * sqrt(lambda < 1.0 ? 1.0 - lambda : 0.0);
    cxp = rx * (uy / norm) * factor;
    cyp = -ry * (ux / norm) * factor;
    cx = cs * cxp - sn * cyp + (from.x + to.x) / 2.0;
    cy = sn * cxp + cs * cyp + (from.y + to.y) / 2.0;
    ux = (xp - cxp) / rx;
    uy = (yp - cyp) / ry;
    vx = (-xp - cxp) / rx;
    vy = (-yp - cyp) / ry;
    start = atan2(uy, ux);
    pi = acos(-1.0);
    delta = vector_angle(ux, uy, vx, vy);
    if (!sweep && delta > 0.0)
        delta -= 2.0 * pi;
    else if (sweep && delta < 0.0)
        delta += 2.0 * pi;
    /* The center sign already selects the large arc. Avoid splitting a
       quarter turn twice when atan2 rounds just above pi/2. */
    segments = (uint32_t)ceil(fabs(delta) / (pi / 2.0) - 1.0e-12);
    if (segments == 0u)
        segments = 1u;
    if (segments > 4u)
        return 0;
    step = delta / segments;
    for (index = 0u; index < segments; ++index) {
        double a0 = start + index * step;
        double a1 = a0 + step;
        double alpha = (4.0 / 3.0) * tan((a1 - a0) / 4.0);
        SvgPoint p0 = ellipse_point(cx, cy, cs, sn, rx, ry, a0);
        SvgPoint d0 = ellipse_derivative(cs, sn, rx, ry, a0);
        SvgPoint p3 = ellipse_point(cx, cy, cs, sn, rx, ry, a1);
        SvgPoint d1 = ellipse_derivative(cs, sn, rx, ry, a1);
        SvgPoint p1, p2;
        p1.x = p0.x + d0.x * alpha;
        p1.y = p0.y + d0.y * alpha;
        p2.x = p3.x - d1.x * alpha;
        p2.y = p3.y - d1.y * alpha;
        if (!finite_point(p1) || !finite_point(p2) || !finite_point(p3) ||
            !append(commands, count, capacity, FONT_ENGINE_SVG_PATH_CUBIC, p3, p1, p2, maximum_total))
            return 0;
    }
    return 1;
}

int fe_svg_font_parse_path(const unsigned char *bytes, uint32_t byte_count,
                            FontEngineSvgPathCommand **commands, uint32_t *command_count,
                            uint32_t *command_capacity, uint32_t maximum_total)
{
    uint32_t position = 0u;
    unsigned char command = 0u, previous = 0u;
    SvgPoint current = {0.0, 0.0}, subpath = {0.0, 0.0}, control = {0.0, 0.0};
    int have_current = 0;
    if ((bytes == 0 && byte_count != 0u) || commands == 0 || command_count == 0 || command_capacity == 0)
        return 0;
    while (position < byte_count) {
        int relative, consumed = 0;
        unsigned char op;
        while (position < byte_count &&
               (bytes[position] == ' ' || bytes[position] == '\t' || bytes[position] == '\r' ||
                bytes[position] == '\n' || bytes[position] == ','))
            ++position;
        if (position >= byte_count)
            break;
        if (is_letter(bytes[position]))
            command = bytes[position++];
        else if (command == 0u)
            return 0;
        relative = command >= 'a' && command <= 'z';
        op = relative ? (unsigned char)(command - 'a' + 'A') : command;
        if (!have_current && op != 'M')
            return 0;
        if (op == 'Z') {
            if (!have_current ||
                !append(commands, command_count, command_capacity, FONT_ENGINE_SVG_PATH_CLOSE, current,
                        zero_point(), zero_point(), maximum_total))
                return 0;
            current = subpath;
            previous = command;
            command = 0u;
            continue;
        }
        do {
            SvgPoint end = {0.0, 0.0};
            SvgPoint first = {0.0, 0.0};
            SvgPoint second = {0.0, 0.0};
            if (op == 'M' || op == 'L') {
                if (!read_point(bytes, byte_count, &position, &end))
                    break;
                if (relative) {
                    end.x += current.x;
                    end.y += current.y;
                }
                if (!finite_point(end) || !append(commands, command_count, command_capacity,
                                                  op == 'M' && !consumed ? FONT_ENGINE_SVG_PATH_MOVE
                                                                         : FONT_ENGINE_SVG_PATH_LINE,
                                                  end, first, second, maximum_total))
                    return 0;
                if (op == 'M' && !consumed)
                    subpath = end;
                current = end;
                have_current = 1;
            } else if (op == 'H' || op == 'V') {
                double value;
                if (!read_number(bytes, byte_count, &position, &value))
                    break;
                if (!have_current)
                    return 0;
                end = current;
                if (op == 'H')
                    end.x = relative ? current.x + value : value;
                else
                    end.y = relative ? current.y + value : value;
                if (!finite_point(end) ||
                    !append(commands, command_count, command_capacity, FONT_ENGINE_SVG_PATH_LINE, end,
                            first, second, maximum_total))
                    return 0;
                current = end;
            } else if (op == 'C' || op == 'S') {
                if (op == 'C') {
                    if (!read_point(bytes, byte_count, &position, &first) ||
                        !read_point(bytes, byte_count, &position, &second) ||
                        !read_point(bytes, byte_count, &position, &end))
                        break;
                } else {
                    if (!read_point(bytes, byte_count, &position, &second) ||
                        !read_point(bytes, byte_count, &position, &end))
                        break;
                    if (!have_current)
                        return 0;
                    if (previous == 'C' || previous == 'c' || previous == 'S' || previous == 's') {
                        first.x = 2.0 * current.x - control.x;
                        first.y = 2.0 * current.y - control.y;
                    } else
                        first = current;
                }
                if (relative) {
                    if (op == 'C') {
                        first.x += current.x;
                        first.y += current.y;
                    }
                    second.x += current.x;
                    second.y += current.y;
                    end.x += current.x;
                    end.y += current.y;
                }
                if (!finite_point(first) || !finite_point(second) || !finite_point(end) ||
                    !append(commands, command_count, command_capacity, FONT_ENGINE_SVG_PATH_CUBIC, end,
                            first, second, maximum_total))
                    return 0;
                current = end;
                control = second;
            } else if (op == 'Q' || op == 'T') {
                if (op == 'Q') {
                    if (!read_point(bytes, byte_count, &position, &first) ||
                        !read_point(bytes, byte_count, &position, &end))
                        break;
                } else {
                    if (!read_point(bytes, byte_count, &position, &end))
                        break;
                    if (!have_current)
                        return 0;
                    if (previous == 'Q' || previous == 'q' || previous == 'T' || previous == 't') {
                        first.x = 2.0 * current.x - control.x;
                        first.y = 2.0 * current.y - control.y;
                    } else
                        first = current;
                }
                if (relative) {
                    if (op == 'Q') {
                        first.x += current.x;
                        first.y += current.y;
                    }
                    end.x += current.x;
                    end.y += current.y;
                }
                if (!finite_point(first) || !finite_point(end) ||
                    !append(commands, command_count, command_capacity, FONT_ENGINE_SVG_PATH_QUADRATIC,
                            end, first, second, maximum_total))
                    return 0;
                current = end;
                control = first;
            } else if (op == 'A') {
                double rx, ry, rotation;
                int large_arc, sweep;
                if (!read_number(bytes, byte_count, &position, &rx) ||
                    !read_number(bytes, byte_count, &position, &ry) ||
                    !read_number(bytes, byte_count, &position, &rotation) ||
                    !read_flag(bytes, byte_count, &position, &large_arc) ||
                    !read_flag(bytes, byte_count, &position, &sweep) ||
                    !read_point(bytes, byte_count, &position, &end))
                    break;
                if (!have_current)
                    return 0;
                if (relative) {
                    end.x += current.x;
                    end.y += current.y;
                }
                if (!finite_point(end) || !arc_to(commands, command_count, command_capacity, current, end, rx,
                                                  ry, rotation, large_arc, sweep, maximum_total))
                    return 0;
                current = end;
            } else {
                return 0;
            }
            consumed = 1;
            previous = command;
            while (position < byte_count &&
                   (bytes[position] == ' ' || bytes[position] == '\t' || bytes[position] == '\r' ||
                    bytes[position] == '\n' || bytes[position] == ','))
                ++position;
        } while (position < byte_count && !is_letter(bytes[position]));
        if (!consumed)
            return 0;
        if (op == 'M')
            command = relative ? 'l' : 'L';
    }
    return 1;
}
