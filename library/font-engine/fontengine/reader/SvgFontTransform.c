#include "fontengine/reader/SvgFontReaderInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SVG_ANGLE_SCALE 0.01745329251994329577
#define SVG_TRANSFORM_LIMIT 1.0e12

void fe_svg_transform_identity(SvgTransform *matrix)
{
    memset(matrix, 0, sizeof(*matrix));
    matrix->v[0] = matrix->v[3] = 1.0;
}

int fe_svg_transform_multiply(SvgTransform *out, const SvgTransform *a, const SvgTransform *b)
{
    SvgTransform r;
    unsigned int i;
    r.v[0] = a->v[0] * b->v[0] + a->v[2] * b->v[1];
    r.v[1] = a->v[1] * b->v[0] + a->v[3] * b->v[1];
    r.v[2] = a->v[0] * b->v[2] + a->v[2] * b->v[3];
    r.v[3] = a->v[1] * b->v[2] + a->v[3] * b->v[3];
    r.v[4] = a->v[0] * b->v[4] + a->v[2] * b->v[5] + a->v[4];
    r.v[5] = a->v[1] * b->v[4] + a->v[3] * b->v[5] + a->v[5];
    for (i = 0u; i < 6u; ++i)
        if (!(fabs(r.v[i]) <= SVG_TRANSFORM_LIMIT))
            return 0;
    *out = r;
    return 1;
}

static int space(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static int named(const unsigned char *p, uint32_t length, const char *name)
{
    return strlen(name) == length && memcmp(p, name, length) == 0;
}

static int operation(SvgTransform *m, const unsigned char *name, uint32_t length,
                     const double *v, uint32_t count)
{
    double angle, cs, sn;
    fe_svg_transform_identity(m);
    if (named(name, length, "matrix") && count == 6u) {
        memcpy(m->v, v, sizeof(m->v));
    } else if (named(name, length, "translate") && (count == 1u || count == 2u)) {
        m->v[4] = v[0];
        m->v[5] = count == 2u ? v[1] : 0.0;
    } else if (named(name, length, "scale") && (count == 1u || count == 2u)) {
        m->v[0] = v[0];
        m->v[3] = count == 2u ? v[1] : v[0];
    } else if (named(name, length, "rotate") && (count == 1u || count == 3u)) {
        angle = fmod(v[0], 360.0) * SVG_ANGLE_SCALE;
        cs = cos(angle);
        sn = sin(angle);
        m->v[0] = m->v[3] = cs;
        m->v[1] = sn;
        m->v[2] = -sn;
        if (count == 3u) {
            m->v[4] = v[1] - cs * v[1] + sn * v[2];
            m->v[5] = v[2] - sn * v[1] - cs * v[2];
        }
    } else if ((named(name, length, "skewX") || named(name, length, "skewY")) && count == 1u) {
        angle = fmod(v[0], 180.0) * SVG_ANGLE_SCALE;
        if (fabs(cos(angle)) < 1.0e-12)
            return 0;
        m->v[named(name, length, "skewX") ? 2 : 1] = tan(angle);
    } else
        return 0;
    return 1;
}

int fe_svg_transform_parse(const SvgXmlToken *token, const SvgTransform *parent, SvgTransform *result)
{
    const SvgXmlAttribute *attribute = fe_svg_xml_attribute(token, "transform");
    unsigned char *bytes;
    uint32_t length, pos = 0u;
    SvgTransform accumulated = *parent;
    if (attribute == 0) {
        *result = accumulated;
        return 1;
    }
    bytes = fe_svg_xml_decode(attribute->value.bytes, attribute->value.length, &length);
    if (bytes == 0)
        return 0;
    while (pos < length) {
        uint32_t start, count = 0u;
        double values[6];
        SvgTransform op;
        while (pos < length && space(bytes[pos])) ++pos;
        if (pos == length) break;
        start = pos;
        while (pos < length && ((bytes[pos] >= 'a' && bytes[pos] <= 'z') ||
                               (bytes[pos] >= 'A' && bytes[pos] <= 'Z'))) ++pos;
        if (pos == start) goto fail;
        {
            uint32_t name_end = pos;
            while (pos < length && space(bytes[pos])) ++pos;
            if (pos == length || bytes[pos++] != '(') goto fail;
            for (;;) {
                while (pos < length && space(bytes[pos])) ++pos;
                if (pos < length && bytes[pos] == ')') { ++pos; break; }
                if (count == 6u || !fe_svg_font_parse_number(bytes, length, &pos, &values[count], 0)) goto fail;
                ++count;
                {
                    uint32_t separator = pos;
                    while (pos < length && space(bytes[pos])) ++pos;
                    if (pos < length && bytes[pos] == ',') {
                        ++pos;
                        while (pos < length && space(bytes[pos])) ++pos;
                        if (pos == length || bytes[pos] == ')') goto fail;
                    } else if (pos < length && pos == separator && bytes[pos] != ')') goto fail;
                }
            }
            if (!operation(&op, bytes + start, name_end - start, values, count) ||
                !fe_svg_transform_multiply(&accumulated, &accumulated, &op)) goto fail;
        }
        while (pos < length && space(bytes[pos])) ++pos;
        if (pos < length && bytes[pos] == ',') {
            ++pos;
            while (pos < length && space(bytes[pos])) ++pos;
            if (pos == length) goto fail;
        }
    }
    free(bytes);
    *result = accumulated;
    return 1;
fail:
    free(bytes);
    return 0;
}

static int transform_point(const SvgTransform *m, double *x, double *y)
{
    double a = *x, b = *y;
    *x = m->v[0] * a + m->v[2] * b + m->v[4];
    *y = m->v[1] * a + m->v[3] * b + m->v[5];
    return fabs(*x) <= SVG_TRANSFORM_LIMIT && fabs(*y) <= SVG_TRANSFORM_LIMIT;
}

int fe_svg_transform_commands(const SvgTransform *matrix, FontEngineSvgPathCommand *commands,
                               uint32_t first, uint32_t end)
{
    uint32_t i;
    for (i = first; i < end; ++i) {
        FontEngineSvgPathCommand *c = &commands[i];
        if (c->type == FONT_ENGINE_SVG_PATH_CLOSE) continue;
        if (!transform_point(matrix, &c->end_x, &c->end_y)) return 0;
        if ((c->type == FONT_ENGINE_SVG_PATH_QUADRATIC || c->type == FONT_ENGINE_SVG_PATH_CUBIC) &&
            !transform_point(matrix, &c->control1_x, &c->control1_y)) return 0;
        if (c->type == FONT_ENGINE_SVG_PATH_CUBIC &&
            !transform_point(matrix, &c->control2_x, &c->control2_y)) return 0;
    }
    return 1;
}
