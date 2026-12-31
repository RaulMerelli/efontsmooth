#include "fontengine/core/FontEngineSfntSvg.h"

#include <ctype.h>
#include <math.h>
#include <string.h>

static int length_value(const char *text, uint32_t size, uint32_t *position, double extent, double *value)
{
    uint32_t p = *position, start;
    double v, factor = 1.0;
    if (!fe_svg_font_parse_number((const unsigned char *)text, size, &p, &v, 0))
        return 0;
    start = p;
    if (p < size && text[p] == '%') {
        factor = extent / 100.0;
        ++p;
    } else {
        while (p < size && isalpha((unsigned char)text[p]))
            ++p;
        if (p == start || (p - start == 2u && memcmp(text + start, "px", 2) == 0))
            factor = 1.0;
        else if (p - start == 2u && memcmp(text + start, "in", 2) == 0)
            factor = 96.0;
        else if (p - start == 2u && memcmp(text + start, "cm", 2) == 0)
            factor = 96.0 / 2.54;
        else if (p - start == 2u && memcmp(text + start, "mm", 2) == 0)
            factor = 96.0 / 25.4;
        else if (p - start == 2u && memcmp(text + start, "pt", 2) == 0)
            factor = 96.0 / 72.0;
        else if (p - start == 2u && memcmp(text + start, "pc", 2) == 0)
            factor = 16.0;
        else
            return 0;
    }
    if (!(fabs(v * factor) <= 1.0e12))
        return 0;
    *value = v * factor;
    *position = p;
    return 1;
}

int fe_ot_svg_length(const char *text, double extent, double *value)
{
    uint32_t p = 0u, n = (uint32_t)strlen(text);
    if (!length_value(text, n, &p, extent, value))
        return 0;
    while (p < n && isspace((unsigned char)text[p]))
        ++p;
    return p == n;
}

int fe_ot_svg_stroke_length(const char *text, const OtSvgDocument *doc, double *value)
{
    double w = doc->viewport_width, h = doc->viewport_height;
    return fe_ot_svg_length(text, sqrt((w * w + h * h) * 0.5), value);
}

static int dash_list(const char *text, const OtSvgDocument *doc, double *values, unsigned char *percent,
                     uint32_t *count)
{
    uint32_t p = 0u, n = (uint32_t)strlen(text), used = 0u;
    double w = doc->viewport_width, h = doc->viewport_height;
    double extent = sqrt((w * w + h * h) * 0.5);
    while (p < n) {
        double v;
        if (used == FE_SVG_DASH_LIMIT || !length_value(text, n, &p, extent, &v) || v < 0.0)
            return 0;
        percent[used] = p != 0u && text[p - 1u] == '%';
        values[used++] = v;
        if (p == n)
            break;
        if (!isspace((unsigned char)text[p]) && text[p] != ',')
            return 0;
        while (p < n && isspace((unsigned char)text[p]))
            ++p;
        if (p == n)
            break;
        if (p < n && text[p] == ',') {
            ++p;
            while (p < n && isspace((unsigned char)text[p]))
                ++p;
            if (p == n)
                return 0;
        }
    }
    *count = used;
    return used != 0u;
}

int fe_ot_svg_stroke_style(uint32_t node, OtSvgStyle *style, const OtSvgDocument *doc)
{
    char text[256];
    int found;
    double value, values[FE_SVG_DASH_LIMIT];
    unsigned char percent[FE_SVG_DASH_LIMIT];
    uint32_t count;
    found = fe_ot_svg_property(doc, node, "stroke-dasharray", text, sizeof(text));
    if (found < 0)
        return 0;
    if (found && strcmp(text, "none") == 0)
        style->dash_count = 0u;
    else if (found && dash_list(text, doc, values, percent, &count)) {
        memcpy(style->dash, values, count * sizeof(*values));
        memcpy(style->dash_percent, percent, count);
        style->dash_count = count;
    }
    found = fe_ot_svg_property(doc, node, "stroke-dashoffset", text, sizeof(text));
    if (found < 0)
        return 0;
    if (found && fe_ot_svg_stroke_length(text, doc, &value)) {
        style->dash_offset = value;
        style->dash_offset_percent = strchr(text, '%') != 0;
    }
    return 1;
}
