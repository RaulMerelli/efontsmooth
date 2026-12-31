#include "fontengine/core/FontEngineSfntSvg.h"
#include "fontengine/core/SvgColorNames.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

int fe_ot_svg_attribute(const SvgXmlToken *token, const char *name, char *out, uint32_t capacity)
{
    const SvgXmlAttribute *a = fe_svg_xml_attribute(token, name);
    unsigned char *decoded;
    uint32_t n;
    if (a == 0)
        return 0;
    decoded = fe_svg_xml_decode(a->value.bytes, a->value.length, &n);
    if (decoded == 0 || n >= capacity || memchr(decoded, 0, n) != 0) {
        free(decoded);
        return -1;
    }
    memcpy(out, decoded, n);
    out[n] = 0;
    free(decoded);
    return 1;
}

int fe_ot_svg_number(const char *text, double *value)
{
    uint32_t p = 0u, n = (uint32_t)strlen(text);
    double v;
    while (p < n && isspace((unsigned char)text[p]))
        ++p;
    if (!fe_svg_font_parse_number((const unsigned char *)text, n, &p, &v, 0))
        return 0;
    while (p < n && isspace((unsigned char)text[p]))
        ++p;
    if (p != n || !(fabs(v) <= 1.0e12))
        return 0;
    *value = v;
    return 1;
}

static int hex_digit(int c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

static int equal_name(const char *a, const char *b)
{
    while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
        ++a;
        ++b;
    }
    return *a == 0 && *b == 0;
}

static int rgb_function(const char *text, uint32_t *color)
{
    uint32_t p = 4u, n = (uint32_t)strlen(text), i, rgb = 0u;
    if (n < 5u || tolower((unsigned char)text[0]) != 'r' || tolower((unsigned char)text[1]) != 'g' ||
        tolower((unsigned char)text[2]) != 'b' || text[3] != '(')
        return 0;
    for (i = 0u; i < 3u; ++i) {
        double v;
        int percent;
        if (!fe_svg_font_parse_number((const unsigned char *)text, n, &p, &v, 0))
            return 0;
        percent = p < n && text[p] == '%';
        if (percent) {
            ++p;
            v = v * 255.0 / 100.0;
        }
        while (p < n && isspace((unsigned char)text[p]))
            ++p;
        if (v < 0.0)
            v = 0.0;
        if (v > 255.0)
            v = 255.0;
        rgb = (rgb << 8) | (uint32_t)(v + 0.5);
        if (p >= n || text[p++] != (i == 2u ? ')' : ','))
            return 0;
    }
    while (p < n && isspace((unsigned char)text[p]))
        ++p;
    if (p != n)
        return 0;
    *color = (rgb << 8) | 255u;
    return 1;
}

int fe_ot_svg_color(const char *text, uint32_t current, uint32_t *color)
{
    uint32_t i, rgb = 0u;
    size_t n = strlen(text);
    if (equal_name(text, "currentColor")) {
        *color = current;
        return 1;
    }
    if (equal_name(text, "none") || equal_name(text, "transparent")) {
        *color = 0u;
        return 1;
    }
    if (rgb_function(text, color))
        return 1;
    if (text[0] == '#' && (n == 4u || n == 5u || n == 7u || n == 9u)) {
        for (i = 1u; i < (uint32_t)n; ++i) {
            int d = hex_digit((unsigned char)text[i]);
            if (d < 0)
                return 0;
            rgb = (rgb << 4) | (uint32_t)d;
            if (n == 4u || n == 5u)
                rgb = (rgb << 4) | (uint32_t)d;
        }
        *color = n == 5u || n == 9u ? rgb : (rgb << 8) | 255u;
        return 1;
    }
    for (i = 0u; i < sizeof(fe_svg_color_names) / sizeof(fe_svg_color_names[0]); ++i)
        if (equal_name(text, fe_svg_color_names[i].name)) {
            *color = (fe_svg_color_names[i].rgb << 8) | 255u;
            return 1;
        }
    return 0;
}

int fe_ot_svg_resolve_color(const OtSvgDocument *doc, const char *text, uint32_t current, uint32_t *color)
{
    uint32_t index = 0u;
    const char *p;
    char fallback[256];
    size_t n;
    if (strncmp(text, "var(--color", 11u) != 0)
        return fe_ot_svg_color(text, current, color);
    p = text + 11u;
    if (!isdigit((unsigned char)*p))
        return 0;
    while (isdigit((unsigned char)*p)) {
        if (index > 6553u)
            return 0;
        index = index * 10u + (uint32_t)(*p++ - '0');
    }
    if (index > 65535u)
        return 0;
    if (*p == ')')
        ++p;
    else {
        if (*p++ != ',')
            return 0;
        while (isspace((unsigned char)*p))
            ++p;
        n = strlen(p);
        if (n < 2u || p[n - 1u] != ')' || n >= sizeof(fallback))
            return 0;
        memcpy(fallback, p, n - 1u);
        fallback[n - 1u] = 0;
        if (doc->cpal &&
            font_engine_sfnt_color_palette_entry(doc->cpal, doc->cpal_length, doc->palette,
                                                     (uint16_t)index, current, color) == FONT_ENGINE_OK)
            return 1;
        return fe_ot_svg_color(fallback, current, color);
    }
    if (*p || !doc->cpal || index > 65535u)
        return 0;
    return font_engine_sfnt_color_palette_entry(doc->cpal, doc->cpal_length, doc->palette,
                                                    (uint16_t)index, current, color) == FONT_ENGINE_OK;
}

uint32_t fe_ot_svg_find_id(const OtSvgDocument *document, const char *id)
{
    uint32_t i;
    char name[256];
    for (i = 0u; i < document->count; ++i)
        if (fe_ot_svg_attribute(&document->nodes[i].token, "id", name, sizeof(name)) == 1 &&
            strcmp(name, id) == 0)
            return i;
    return 0xffffffffu;
}

static int coordinate(const SvgXmlToken *t, const char *name, double fallback, double extent, double *out)
{
    char text[96];
    size_t n;
    int found = fe_ot_svg_attribute(t, name, text, sizeof(text));
    if (found == 0) {
        *out = fallback * extent;
        return 1;
    }
    if (found < 0)
        return 0;
    n = strlen(text);
    if (n && text[n - 1u] == '%') {
        text[n - 1u] = 0;
        if (!fe_ot_svg_number(text, out))
            return 0;
        *out = *out * extent / 100.0;
        return 1;
    }
    return fe_ot_svg_number(text, out);
}

static int gradient_attribute(const OtSvgDocument *doc, uint32_t index, const char *name, char *out,
                              uint32_t capacity)
{
    uint32_t depth;
    for (depth = 0u; depth < 64u; ++depth) {
        const SvgXmlToken *t = &doc->nodes[index].token;
        char href[256];
        int found = fe_ot_svg_attribute(t, name, out, capacity);
        if (found)
            return found;
        found = fe_ot_svg_attribute(t, "href", href, sizeof(href));
        if (!found)
            return 0;
        if (found < 0 || href[0] != '#')
            return -1;
        index = fe_ot_svg_find_id(doc, href + 1u);
        if (index == 0xffffffffu ||
            (!fe_svg_xml_name_equals(doc->nodes[index].token.name, "linearGradient") &&
             !fe_svg_xml_name_equals(doc->nodes[index].token.name, "radialGradient")))
            return -1;
    }
    return -1;
}

static int gradient_coordinate(const OtSvgDocument *doc, uint32_t index, const char *name, double fallback,
                               double extent, double *out)
{
    char text[96];
    int found = gradient_attribute(doc, index, name, text, sizeof(text));
    size_t n;
    if (found < 0)
        return 0;
    if (!found) {
        *out = fallback * extent;
        return 1;
    }
    n = strlen(text);
    if (n && text[n - 1u] == '%') {
        text[n - 1u] = 0;
        if (!fe_ot_svg_number(text, out))
            return 0;
        *out = *out * extent / 100.0;
        return 1;
    }
    return fe_ot_svg_number(text, out);
}

static int inverse(const SvgTransform *m, double out[6])
{
    double d = m->v[0] * m->v[3] - m->v[1] * m->v[2];
    if (!(fabs(d) > 1.0e-20))
        return 0;
    out[0] = m->v[3] / d;
    out[1] = -m->v[1] / d;
    out[2] = -m->v[2] / d;
    out[3] = m->v[0] / d;
    out[4] = -(out[0] * m->v[4] + out[2] * m->v[5]);
    out[5] = -(out[1] * m->v[4] + out[3] * m->v[5]);
    return 1;
}

static double srgb_to_linear(double c)
{
    return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

static uint32_t element_color(const OtSvgDocument *doc, uint32_t index)
{
    while (index != 0xffffffffu && index < doc->count) {
        char text[256];
        uint32_t color;
        int found = fe_ot_svg_property(doc, index, "color", text, sizeof(text));
        if (found == 1 && strcmp(text, "inherit") != 0 && strcmp(text, "currentColor") != 0 &&
            fe_ot_svg_color(text, doc->foreground, &color))
            return color;
        index = doc->nodes[index].parent;
    }
    return doc->foreground;
}

/* stop-color and stop-opacity do not inherit by default; an explicit inherit
   takes the computed value of the parent. */
static int stop_property(const OtSvgDocument *doc, uint32_t index, const char *name, char *out,
                         uint32_t capacity)
{
    while (index != 0xffffffffu && index < doc->count) {
        int found = fe_ot_svg_property(doc, index, name, out, capacity);
        if (found <= 0 || strcmp(out, "inherit") != 0)
            return found;
        index = doc->nodes[index].parent;
    }
    return 0;
}

int fe_ot_svg_paint_parse(const OtSvgDocument *doc, const char *value, uint32_t foreground,
                           const double bounds[4], const SvgTransform *transform, OtSvgPaint *paint)
{
    char id[256], text[256];
    const SvgXmlToken *t;
    SvgTransform base, local, combined;
    uint32_t index, i, count = 0u;
    size_t n = strlen(value);
    int object, radial, found;
    double ex, ey, er;
    uint32_t stop_index;
    memset(paint, 0, sizeof(*paint));
    if (strncmp(value, "url(#", 5u) != 0)
        return fe_ot_svg_resolve_color(doc, value, foreground, &paint->color);
    if (n < 7u || value[n - 1u] != ')' || n - 6u >= sizeof(id))
        return 0;
    memcpy(id, value + 5u, n - 6u);
    id[n - 6u] = 0;
    index = fe_ot_svg_find_id(doc, id);
    if (index == 0xffffffffu)
        return 0;
    t = &doc->nodes[index].token;
    radial = fe_svg_xml_name_equals(t->name, "radialGradient");
    if (!radial && !fe_svg_xml_name_equals(t->name, "linearGradient"))
        return 0;
    found = fe_ot_svg_inherited_property(doc, index, "color-interpolation", text, sizeof(text));
    if (found < 0)
        return 0;
    paint->linear_rgb = found && strcmp(text, "linearRGB") == 0;
    found = gradient_attribute(doc, index, "gradientUnits", text, sizeof(text));
    if (found < 0)
        return 0;
    object = !(found && strcmp(text, "userSpaceOnUse") == 0);
    ex = object ? 1.0 : doc->viewport_width;
    ey = object ? 1.0 : doc->viewport_height;
    er = sqrt((ex * ex + ey * ey) / 2.0);
    base = *transform;
    if (object) {
        fe_svg_transform_identity(&local);
        local.v[0] = bounds[2] - bounds[0];
        local.v[3] = bounds[3] - bounds[1];
        local.v[4] = bounds[0];
        local.v[5] = bounds[1];
        if (!fe_svg_transform_multiply(&base, &base, &local))
            return 0;
    }
    /* Reuse the SVG transform grammar with the gradientTransform attribute. */
    {
        SvgXmlToken alias;
        found = gradient_attribute(doc, index, "gradientTransform", text, sizeof(text));
        if (found < 0)
            return 0;
        if (found) {
            static const unsigned char name[] = "transform";
            memset(&alias, 0, sizeof(alias));
            alias.attribute_count = 1u;
            alias.attributes[0].name.bytes = name;
            alias.attributes[0].name.length = 9u;
            alias.attributes[0].value.bytes = (const unsigned char *)text;
            alias.attributes[0].value.length = (uint32_t)strlen(text);
            if (!fe_svg_transform_parse(&alias, &base, &combined))
                return 0;
        } else
            combined = base;
    }
    if (!inverse(&combined, paint->inverse))
        return 0;
    paint->gradient = radial ? 2 : 1;
    found = gradient_attribute(doc, index, "spreadMethod", text, sizeof(text));
    if (found < 0)
        return 0;
    if (found)
        paint->spread = strcmp(text, "repeat") == 0 ? 1 : strcmp(text, "reflect") == 0 ? 2 : 0;
    if (radial) {
        if (!gradient_coordinate(doc, index, "cx", 0.5, ex, &paint->x1) ||
            !gradient_coordinate(doc, index, "cy", 0.5, ey, &paint->y1) ||
            !gradient_coordinate(doc, index, "r", 0.5, er, &paint->radius))
            return 0;
        paint->fx = paint->x1;
        paint->fy = paint->y1;
        found = gradient_attribute(doc, index, "fx", text, sizeof(text));
        if (found < 0 || (found && !gradient_coordinate(doc, index, "fx", 0.0, ex, &paint->fx)))
            return 0;
        found = gradient_attribute(doc, index, "fy", text, sizeof(text));
        if (found < 0 || (found && !gradient_coordinate(doc, index, "fy", 0.0, ey, &paint->fy)))
            return 0;
        /* SVG 1.1 projects an external focal point onto the outer circle. */
        if (paint->radius < 0.0)
            return 0;
        {
            double dx = paint->fx - paint->x1, dy = paint->fy - paint->y1;
            double distance = sqrt(dx * dx + dy * dy);
            if (distance > paint->radius && distance > 0.0) {
                double ratio = paint->radius / distance;
                paint->fx = paint->x1 + dx * ratio;
                paint->fy = paint->y1 + dy * ratio;
            }
        }
    } else if (!gradient_coordinate(doc, index, "x1", 0.0, ex, &paint->x1) ||
               !gradient_coordinate(doc, index, "y1", 0.0, ey, &paint->y1) ||
               !gradient_coordinate(doc, index, "x2", 1.0, ex, &paint->x2) ||
               !gradient_coordinate(doc, index, "y2", 0.0, ey, &paint->y2))
        return 0;
    stop_index = index;
    for (i = 0u; i < 64u; ++i) {
        uint32_t j;
        char href[256];
        for (j = stop_index + 1u; j < doc->nodes[stop_index].end; j = doc->nodes[j].end)
            if (fe_svg_xml_name_equals(doc->nodes[j].token.name, "stop"))
                ++count;
        if (count)
            break;
        found = fe_ot_svg_attribute(&doc->nodes[stop_index].token, "href", href, sizeof(href));
        /* A gradient without stops paints as none. */
        if (found == 0) {
            paint->gradient = 0;
            paint->color = 0u;
            return 1;
        }
        if (found != 1 || href[0] != '#')
            return 0;
        stop_index = fe_ot_svg_find_id(doc, href + 1u);
        if (stop_index == 0xffffffffu)
            return 0;
    }
    index = stop_index;
    if (count == 0u || count > 4096u)
        return 0;
    paint->stops = (OtSvgStop *)calloc(count, sizeof(*paint->stops));
    if (paint->stops == 0)
        return 0;
    for (i = index + 1u; i < doc->nodes[index].end; i = doc->nodes[i].end) {
        const SvgXmlToken *stop = &doc->nodes[i].token;
        uint32_t color = 255u;
        double off = 0.0, alpha = 1.0;
        if (!fe_svg_xml_name_equals(stop->name, "stop"))
            continue;
        if (!coordinate(stop, "offset", 0.0, 1.0, &off))
            goto fail;
        found = stop_property(doc, i, "stop-color", text, sizeof(text));
        if (found < 0 || (found && !fe_ot_svg_resolve_color(doc, text, element_color(doc, i), &color)))
            goto fail;
        found = stop_property(doc, i, "stop-opacity", text, sizeof(text));
        if (found < 0 || (found && !fe_ot_svg_number(text, &alpha)))
            goto fail;
        if (off < 0.0)
            off = 0.0;
        if (off > 1.0)
            off = 1.0;
        if (paint->stop_count && off < paint->stops[paint->stop_count - 1u].offset)
            off = paint->stops[paint->stop_count - 1u].offset;
        if (alpha < 0.0)
            alpha = 0.0;
        if (alpha > 1.0)
            alpha = 1.0;
        color = (color & 0xffffff00u) | (uint32_t)((color & 255u) * alpha + 0.5);
        paint->stops[paint->stop_count].offset = off;
        if (paint->linear_rgb) {
            uint32_t channel;
            for (channel = 0u; channel < 3u; ++channel)
                paint->stops[paint->stop_count].linear[channel] =
                    srgb_to_linear(((color >> (24u - channel * 8u)) & 255u) / 255.0);
        }
        paint->stops[paint->stop_count++].color = color;
    }
    /* A zero length vector or radius uses the last stop, regardless of spread. */
    if ((radial && paint->radius == 0.0) || (!radial && paint->x1 == paint->x2 && paint->y1 == paint->y2)) {
        paint->color = paint->stops[paint->stop_count - 1u].color;
        free(paint->stops);
        paint->stops = 0;
        paint->stop_count = 0u;
        paint->gradient = 0;
    }
    return 1;
fail:
    free(paint->stops);
    paint->stops = 0;
    paint->stop_count = 0;
    return 0;
}
