#include "fontengine/reader/SvgFontReaderInternal.h"

#include <float.h>
#include <stdlib.h>
#include <string.h>

static int space(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static int unit_scale(const unsigned char *unit, uint32_t length, double *scale)
{
    *scale = 1.0;
    if (length == 0u || (length == 2u && memcmp(unit, "px", 2u) == 0))
        return 1;
    if (length != 2u)
        return 0;
    if (memcmp(unit, "pt", 2u) == 0)
        *scale = 4.0 / 3.0;
    else if (memcmp(unit, "pc", 2u) == 0)
        *scale = 16.0;
    else if (memcmp(unit, "in", 2u) == 0)
        *scale = 96.0;
    else if (memcmp(unit, "cm", 2u) == 0)
        *scale = 96.0 / 2.54;
    else if (memcmp(unit, "mm", 2u) == 0)
        *scale = 96.0 / 25.4;
    else
        return 0;
    return 1;
}

static unsigned char lower(unsigned char c)
{
    return c >= 'A' && c <= 'Z' ? (unsigned char)(c + ('a' - 'A')) : c;
}

int fe_svg_font_sizes(FontEngineSvgFontView *view, const SvgXmlToken *token)
{
    const SvgXmlAttribute *attribute = fe_svg_xml_attribute(token, "font-size");
    unsigned char *text;
    uint32_t length, pos = 0u, capacity = 1u, end;
    double *sizes;
    if (attribute == 0)
        return 1;
    text = fe_svg_xml_decode(attribute->value.bytes, attribute->value.length, &length);
    if (text == 0)
        return 0;
    while (pos < length && space(text[pos])) ++pos;
    end = length;
    while (end > pos && space(text[end - 1u])) --end;
    if (end - pos == 3u && lower(text[pos]) == 'a' && lower(text[pos + 1u]) == 'l' &&
        lower(text[pos + 2u]) == 'l') {
        free(text);
        return 1;
    }
    for (length = pos; length < end; ++length)
        if (text[length] == ',' && ++capacity > 4096u) {
            free(text);
            return 0;
        }
    sizes = (double *)malloc((size_t)capacity * sizeof(*sizes));
    if (sizes == 0) {
        free(text);
        return 0;
    }
    while (pos < end) {
        uint32_t unit;
        double value, scale;
        if (!fe_svg_font_parse_number(text, end, &pos, &value, 0) || value < 0.0)
            goto invalid;
        unit = pos;
        while (pos < end && lower(text[pos]) >= 'a' && lower(text[pos]) <= 'z') {
            text[pos] = lower(text[pos]);
            ++pos;
        }
        if (!unit_scale(text + unit, pos - unit, &scale) || value > DBL_MAX / scale)
            goto invalid;
        sizes[view->font_size_count++] = value * scale;
        while (pos < end && space(text[pos])) ++pos;
        if (pos == end)
            break;
        if (text[pos++] != ',')
            goto invalid;
        while (pos < end && space(text[pos])) ++pos;
        if (pos == end)
            goto invalid;
    }
    free(text);
    if (view->font_size_count == 0u) {
        free(sizes);
        return 0;
    }
    view->font_sizes = sizes;
    return 1;
invalid:
    free(sizes);
    free(text);
    view->font_size_count = 0u;
    return 0;
}
