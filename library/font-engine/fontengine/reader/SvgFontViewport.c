#include "fontengine/reader/SvgFontReaderInternal.h"

#include <stdlib.h>
#include <string.h>

static int space(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static int equal(const unsigned char *text, uint32_t length, const char *name)
{
    return length == strlen(name) && memcmp(text, name, length) == 0;
}

static int length_attribute(const SvgXmlToken *token, const char *name, double *value)
{
    const SvgXmlAttribute *attribute = fe_svg_xml_attribute(token, name);
    unsigned char *text;
    uint32_t length, pos = 0u;
    int ok;
    if (attribute == 0)
        return 0;
    text = fe_svg_xml_decode(attribute->value.bytes, attribute->value.length, &length);
    if (text == 0)
        return 0;
    ok = fe_svg_font_parse_number(text, length, &pos, value, 0);
    if (pos + 2u <= length && text[pos] == 'p' && text[pos + 1u] == 'x')
        pos += 2u;
    while (pos < length && space(text[pos]))
        ++pos;
    free(text);
    return ok && pos == length && *value >= 0.0 && *value <= 1.0e12;
}

static int coordinate_attribute(const SvgXmlToken *token, const char *name, double *value)
{
    const SvgXmlAttribute *attribute = fe_svg_xml_attribute(token, name);
    unsigned char *text;
    uint32_t length, pos = 0u;
    int ok;
    *value = 0.0;
    if (attribute == 0)
        return 1;
    text = fe_svg_xml_decode(attribute->value.bytes, attribute->value.length, &length);
    if (text == 0)
        return 0;
    ok = fe_svg_font_parse_number(text, length, &pos, value, 0);
    while (pos < length && text[pos] <= 32u)
        ++pos;
    free(text);
    return ok && pos == length && *value >= -1.0e12 && *value <= 1.0e12;
}

static int view_box(const SvgXmlAttribute *attribute, double box[4])
{
    unsigned char *text;
    uint32_t length, pos = 0u, i;
    int ok = 0;
    text = fe_svg_xml_decode(attribute->value.bytes, attribute->value.length, &length);
    if (text == 0)
        return 0;
    for (i = 0u; i < 4u; ++i) {
        while (pos < length && space(text[pos]))
            ++pos;
        if (!fe_svg_font_parse_number(text, length, &pos, &box[i], 0))
            goto done;
        if (i != 3u) {
            uint32_t start = pos;
            while (pos < length && space(text[pos]))
                ++pos;
            if (pos < length && text[pos] == ',') {
                ++pos;
                while (pos < length && space(text[pos]))
                    ++pos;
            } else if (pos == start)
                goto done;
        }
    }
    while (pos < length && space(text[pos]))
        ++pos;
    ok = pos == length && box[2] > 0.0 && box[3] > 0.0;
done:
    free(text);
    return ok;
}

static int aspect(const SvgXmlToken *symbol, int *ax, int *ay, int *slice)
{
    const SvgXmlAttribute *attribute = fe_svg_xml_attribute(symbol, "preserveAspectRatio");
    unsigned char *text;
    uint32_t length, pos = 0u, start, i;
    static const char *alignments[3][3] = {{"xMinYMin", "xMinYMid", "xMinYMax"},
                                           {"xMidYMin", "xMidYMid", "xMidYMax"},
                                           {"xMaxYMin", "xMaxYMid", "xMaxYMax"}};
    int x, y, found = 0, ok = 0;
    *ax = *ay = 1;
    *slice = 0;
    if (attribute == 0)
        return 1;
    text = fe_svg_xml_decode(attribute->value.bytes, attribute->value.length, &length);
    if (text == 0)
        return 0;
    while (pos < length && space(text[pos]))
        ++pos;
    start = pos;
    while (pos < length && !space(text[pos]))
        ++pos;
    if (equal(text + start, pos - start, "none"))
        *ax = *ay = -1;
    else {
        for (x = 0; x < 3; ++x)
            for (y = 0; y < 3; ++y)
                if (equal(text + start, pos - start, alignments[x][y])) {
                    *ax = x;
                    *ay = y;
                    found = 1;
                }
        if (!found)
            goto done;
    }
    while (pos < length && space(text[pos]))
        ++pos;
    start = pos;
    while (pos < length && !space(text[pos]))
        ++pos;
    i = pos - start;
    if (i != 0u) {
        if (equal(text + start, i, "slice"))
            *slice = 1;
        else if (!equal(text + start, i, "meet"))
            goto done;
    }
    while (pos < length && space(text[pos]))
        ++pos;
    ok = pos == length;
done:
    free(text);
    return ok;
}

static int effective_length(const SvgXmlToken *svg, const SvgXmlToken *use, const char *name,
                            double *value)
{
    const SvgXmlAttribute *attribute = fe_svg_xml_attribute(use, name);
    SvgXmlToken selected;
    if (attribute != 0) {
        memset(&selected, 0, sizeof(selected));
        selected.attribute_count = 1u;
        selected.attributes[0] = *attribute;
        return length_attribute(&selected, name, value);
    }
    return length_attribute(svg, name, value);
}

int fe_svg_core_use_dimensions(SvgXmlToken *replacement, const SvgXmlToken *target,
                                const SvgXmlToken *use)
{
    const SvgXmlAttribute *overrides[2];
    const char *names[2] = {"width", "height"};
    uint32_t k, i;
    *replacement = *target;
    overrides[0] = fe_svg_xml_attribute(use, names[0]);
    overrides[1] = fe_svg_xml_attribute(use, names[1]);
    for (k = 0u; k < 2u; ++k) {
        int found = 0;
        if (overrides[k] == 0)
            continue;
        for (i = 0u; i < replacement->attribute_count; ++i) {
            SvgXmlAttribute *attribute = &replacement->attributes[i];
            if (attribute->namespace_kind == FE_SVG_XML_NS_NONE &&
                fe_svg_xml_name_equals(attribute->name, names[k])) {
                attribute->value = overrides[k]->value;
                found = 1;
                break;
            }
        }
        if (!found) {
            if (replacement->attribute_count >= FE_SVG_XML_MAX_ATTRIBUTES)
                return 0;
            replacement->attributes[replacement->attribute_count++] = *overrides[k];
        }
    }
    return 1;
}

int fe_svg_reference_svg_transform(const SvgXmlToken *svg, const SvgXmlToken *use,
                                    const SvgTransform *parent, SvgTransform *result, int *empty)
{
    const SvgXmlAttribute *attribute = fe_svg_xml_attribute(svg, "viewBox");
    SvgTransform shift, viewport;
    double box[4], width = 0.0, height = 0.0, sx, sy, scale, x = 0.0, y = 0.0;
    int ax, ay, slice, have_width, have_height;
    *empty = 0;
    have_width = fe_svg_xml_attribute(use, "width") != 0 || fe_svg_xml_attribute(svg, "width") != 0;
    have_height = fe_svg_xml_attribute(use, "height") != 0 || fe_svg_xml_attribute(svg, "height") != 0;
    if ((have_width && !effective_length(svg, use, "width", &width)) ||
        (have_height && !effective_length(svg, use, "height", &height)) ||
        !coordinate_attribute(svg, "x", &x) || !coordinate_attribute(svg, "y", &y))
        return 0;
    fe_svg_transform_identity(&shift);
    shift.v[4] = x;
    shift.v[5] = y;
    if (!fe_svg_transform_multiply(&viewport, parent, &shift))
        return 0;
    if ((have_width && width == 0.0) || (have_height && height == 0.0)) {
        *empty = 1;
        *result = viewport;
        return 1;
    }
    if (attribute == 0) {
        *result = viewport;
        return 1;
    }
    if (!have_width || !have_height || !view_box(attribute, box) || !aspect(svg, &ax, &ay, &slice))
        return 0;
    if (box[2] == 0.0 || box[3] == 0.0) {
        *empty = 1;
        *result = viewport;
        return 1;
    }
    sx = width / box[2];
    sy = height / box[3];
    if (ax >= 0) {
        scale = slice ? (sx > sy ? sx : sy) : (sx < sy ? sx : sy);
        sx = sy = scale;
    }
    fe_svg_transform_identity(&shift);
    shift.v[0] = sx;
    shift.v[3] = sy;
    shift.v[4] = -box[0] * sx + (ax < 0 ? 0.0 : (width - box[2] * sx) * ax / 2.0);
    shift.v[5] = -box[1] * sy + (ay < 0 ? 0.0 : (height - box[3] * sy) * ay / 2.0);
    return fe_svg_transform_multiply(result, &viewport, &shift);
}

int fe_svg_symbol_transform(const SvgXmlToken *symbol, const SvgXmlToken *use,
                             const SvgTransform *parent, SvgTransform *result, int *empty)
{
    const SvgXmlAttribute *attribute = fe_svg_xml_attribute(symbol, "viewBox");
    SvgTransform viewport;
    double box[4], width, height, sx, sy, scale;
    int ax, ay, slice;
    *empty = 0;
    if (attribute == 0) {
        *result = *parent;
        return 1;
    }
    /* Percentages require an enclosing viewport, which the font ABI does not supply. */
    if (!view_box(attribute, box) || !length_attribute(use, "width", &width) ||
        !length_attribute(use, "height", &height) || !aspect(symbol, &ax, &ay, &slice))
        return 0;
    if (width == 0.0 || height == 0.0) {
        *empty = 1;
        *result = *parent;
        return 1;
    }
    sx = width / box[2];
    sy = height / box[3];
    if (ax >= 0) {
        scale = slice ? (sx > sy ? sx : sy) : (sx < sy ? sx : sy);
        sx = sy = scale;
    }
    fe_svg_transform_identity(&viewport);
    viewport.v[0] = sx;
    viewport.v[3] = sy;
    viewport.v[4] = -box[0] * sx + (ax < 0 ? 0.0 : (width - box[2] * sx) * ax / 2.0);
    viewport.v[5] = -box[1] * sy + (ay < 0 ? 0.0 : (height - box[3] * sy) * ay / 2.0);
    return fe_svg_transform_multiply(result, parent, &viewport);
}
