#include "fontengine/reader/SvgFontReaderInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SVG_KAPPA 0.5522847498307933984

static int attribute(const SvgXmlToken *token, const char *name, double extent, double *value)
{
    const SvgXmlAttribute *a = fe_svg_xml_attribute(token, name);
    unsigned char *text;
    uint32_t length, position = 0u;
    int ok;
    double factor = 1.0;
    *value = 0.0;
    if (a == 0)
        return 1;
    text = fe_svg_xml_decode(a->value.bytes, a->value.length, &length);
    if (text == 0)
        return 0;
    ok = fe_svg_font_parse_number(text, length, &position, value, 0);
    if (ok && position < length) {
        uint32_t start = position;
        if (text[position] == '%') {
            if (!(extent > 0.0))
                ok = 0;
            factor = extent / 100.0;
            ++position;
        } else {
            while (position < length && text[position] >= 'a' && text[position] <= 'z')
                ++position;
            if (position - start == 2u && memcmp(text + start, "px", 2u) == 0)
                factor = 1.0;
            else if (position - start == 2u && memcmp(text + start, "in", 2u) == 0)
                factor = 96.0;
            else if (position - start == 2u && memcmp(text + start, "cm", 2u) == 0)
                factor = 96.0 / 2.54;
            else if (position - start == 2u && memcmp(text + start, "mm", 2u) == 0)
                factor = 96.0 / 25.4;
            else if (position - start == 2u && memcmp(text + start, "pt", 2u) == 0)
                factor = 96.0 / 72.0;
            else if (position - start == 2u && memcmp(text + start, "pc", 2u) == 0)
                factor = 16.0;
            else if (position != start)
                ok = 0;
        }
    }
    while (position < length && (text[position] == ' ' || text[position] == '\t' || text[position] == '\r' ||
                                 text[position] == '\n'))
        ++position;
    free(text);
    *value *= factor;
    return ok && position == length && fabs(*value) <= 1.0e12;
}

static int emit(FontEngineSvgPathCommand **commands, uint32_t *count, uint32_t *capacity, uint32_t *total,
                uint32_t type, double x, double y, double x1, double y1, double x2, double y2)
{
    FontEngineSvgPathCommand c;
    if (*total >= SVG_FONT_MAX_PATH_COMMANDS)
        return 0;
    c.type = type;
    c.end_x = x;
    c.end_y = y;
    c.control1_x = x1;
    c.control1_y = y1;
    c.control2_x = x2;
    c.control2_y = y2;
    if (!fe_svg_font_append_command(commands, count, capacity, &c))
        return 0;
    ++*total;
    return 1;
}

int fe_svg_font_append_shape_viewport(const SvgXmlToken *token, FontEngineSvgPathCommand **commands,
                                       uint32_t *count, uint32_t *capacity, uint32_t *total,
                                       const SvgTransform *transform, double viewport_width,
                                       double viewport_height)
{
    uint32_t first = *count;
    double x, y, w, h, rx, ry;
    int ok = 0;
    if (fe_svg_xml_name_equals(token->name, "line")) {
        double x2, y2;
        if (!attribute(token, "x1", viewport_width, &x) || !attribute(token, "y1", viewport_height, &y) ||
            !attribute(token, "x2", viewport_width, &x2) || !attribute(token, "y2", viewport_height, &y2))
            return 0;
        ok = emit(commands, count, capacity, total, 0u, x, y, 0, 0, 0, 0) &&
             emit(commands, count, capacity, total, 1u, x2, y2, 0, 0, 0, 0);
    } else if (fe_svg_xml_name_equals(token->name, "rect")) {
        if (!attribute(token, "x", viewport_width, &x) || !attribute(token, "y", viewport_height, &y) ||
            !attribute(token, "width", viewport_width, &w) ||
            !attribute(token, "height", viewport_height, &h) ||
            !attribute(token, "rx", viewport_width, &rx) || !attribute(token, "ry", viewport_height, &ry) ||
            w < 0 || h < 0 || rx < 0 || ry < 0)
            return 0;
        if (w == 0 || h == 0)
            return 1;
        if (fe_svg_xml_attribute(token, "rx") == 0)
            rx = ry;
        if (fe_svg_xml_attribute(token, "ry") == 0)
            ry = rx;
        if (rx > w / 2)
            rx = w / 2;
        if (ry > h / 2)
            ry = h / 2;
        if (rx == 0 || ry == 0) {
            ok = emit(commands, count, capacity, total, 0u, x, y, 0, 0, 0, 0) &&
                 emit(commands, count, capacity, total, 1u, x + w, y, 0, 0, 0, 0) &&
                 emit(commands, count, capacity, total, 1u, x + w, y + h, 0, 0, 0, 0) &&
                 emit(commands, count, capacity, total, 1u, x, y + h, 0, 0, 0, 0) &&
                 emit(commands, count, capacity, total, 4u, x, y, 0, 0, 0, 0);
        } else {
            double kx = rx * SVG_KAPPA, ky = ry * SVG_KAPPA;
            ok = emit(commands, count, capacity, total, 0u, x + rx, y, 0, 0, 0, 0) &&
                 emit(commands, count, capacity, total, 1u, x + w - rx, y, 0, 0, 0, 0) &&
                 emit(commands, count, capacity, total, 3u, x + w, y + ry, x + w - rx + kx, y, x + w,
                      y + ry - ky) &&
                 emit(commands, count, capacity, total, 1u, x + w, y + h - ry, 0, 0, 0, 0) &&
                 emit(commands, count, capacity, total, 3u, x + w - rx, y + h, x + w, y + h - ry + ky,
                      x + w - rx + kx, y + h) &&
                 emit(commands, count, capacity, total, 1u, x + rx, y + h, 0, 0, 0, 0) &&
                 emit(commands, count, capacity, total, 3u, x, y + h - ry, x + rx - kx, y + h, x,
                      y + h - ry + ky) &&
                 emit(commands, count, capacity, total, 1u, x, y + ry, 0, 0, 0, 0) &&
                 emit(commands, count, capacity, total, 3u, x + rx, y, x, y + ry - ky, x + rx - kx, y) &&
                 emit(commands, count, capacity, total, 4u, x + rx, y, 0, 0, 0, 0);
        }
    } else if (fe_svg_xml_name_equals(token->name, "polygon") ||
               fe_svg_xml_name_equals(token->name, "polyline")) {
        const SvgXmlAttribute *points = fe_svg_xml_attribute(token, "points");
        unsigned char *text;
        uint32_t length, pos = 0u, n = 0u;
        int polygon = fe_svg_xml_name_equals(token->name, "polygon");
        if (points == 0)
            return 1;
        text = fe_svg_xml_decode(points->value.bytes, points->value.length, &length);
        if (text == 0)
            return 0;
        while (pos < length) {
            while (pos < length &&
                   (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '\r' || text[pos] == '\n'))
                ++pos;
            if (pos == length)
                break;
            if (!fe_svg_font_parse_number(text, length, &pos, &x, 1) ||
                !fe_svg_font_parse_number(text, length, &pos, &y, 1) ||
                !emit(commands, count, capacity, total, n ? 1u : 0u, x, y, 0, 0, 0, 0)) {
                free(text);
                return 0;
            }
            ++n;
        }
        free(text);
        ok = n == 0u || !polygon || emit(commands, count, capacity, total, 4u, 0, 0, 0, 0, 0, 0);
    } else if (fe_svg_xml_name_equals(token->name, "circle") ||
               fe_svg_xml_name_equals(token->name, "ellipse")) {
        double kx, ky;
        if (!attribute(token, "cx", viewport_width, &x) || !attribute(token, "cy", viewport_height, &y))
            return 0;
        if (fe_svg_xml_name_equals(token->name, "circle")) {
            if (!attribute(token, "r",
                           sqrt((viewport_width * viewport_width + viewport_height * viewport_height) * 0.5),
                           &rx))
                return 0;
            ry = rx;
        } else if (!attribute(token, "rx", viewport_width, &rx) ||
                   !attribute(token, "ry", viewport_height, &ry))
            return 0;
        if (rx < 0 || ry < 0)
            return 0;
        if (rx == 0 || ry == 0)
            return 1;
        kx = rx * SVG_KAPPA;
        ky = ry * SVG_KAPPA;
        ok = emit(commands, count, capacity, total, 0u, x + rx, y, 0, 0, 0, 0) &&
             emit(commands, count, capacity, total, 3u, x, y + ry, x + rx, y + ky, x + kx, y + ry) &&
             emit(commands, count, capacity, total, 3u, x - rx, y, x - kx, y + ry, x - rx, y + ky) &&
             emit(commands, count, capacity, total, 3u, x, y - ry, x - rx, y - ky, x - kx, y - ry) &&
             emit(commands, count, capacity, total, 3u, x + rx, y, x + kx, y - ry, x + rx, y - ky) &&
             emit(commands, count, capacity, total, 4u, x + rx, y, 0, 0, 0, 0);
    } else
        return 0;
    return ok && fe_svg_transform_commands(transform, *commands, first, *count);
}

int fe_svg_font_append_shape(const SvgXmlToken *token, FontEngineSvgPathCommand **commands,
                              uint32_t *count, uint32_t *capacity, uint32_t *total,
                              const SvgTransform *transform)
{
    return fe_svg_font_append_shape_viewport(token, commands, count, capacity, total, transform, 0.0, 0.0);
}

static int css_word(const unsigned char *p, uint32_t length, const char *word)
{
    uint32_t i;
    if (length != (uint32_t)strlen(word))
        return 0;
    for (i = 0u; i < length; ++i) {
        unsigned char c = p[i];
        if (c >= 'A' && c <= 'Z')
            c = (unsigned char)(c + ('a' - 'A'));
        if (c != (unsigned char)word[i])
            return 0;
    }
    return 1;
}

static int display_value(const unsigned char *p, uint32_t length)
{
    static const char *values[] = {
        "inline", "block", "list-item", "run-in", "compact", "marker", "table", "inline-table",
        "table-row-group", "table-header-group", "table-footer-group", "table-row", "table-column-group",
        "table-column", "table-cell", "table-caption", "inherit", "initial", "unset", "revert",
        "inline-block", "flex", "inline-flex", "grid", "inline-grid", "contents", "flow-root"
    };
    uint32_t i;
    if (css_word(p, length, "none"))
        return 1;
    for (i = 0u; i < (uint32_t)(sizeof(values) / sizeof(values[0])); ++i)
        if (css_word(p, length, values[i]))
            return 0;
    return -1;
}

static int visibility_value(const unsigned char *p, uint32_t length, int inherited)
{
    if (css_word(p, length, "visible") || css_word(p, length, "initial"))
        return 0;
    if (css_word(p, length, "hidden") || css_word(p, length, "collapse"))
        return 1;
    if (css_word(p, length, "inherit") || css_word(p, length, "unset") || css_word(p, length, "revert"))
        return inherited;
    return -1;
}

static int css_hidden(const SvgXmlToken *token, int visibility, int inherited)
{
    const char *property = visibility ? "visibility" : "display";
    const SvgXmlAttribute *attribute = fe_svg_xml_attribute(token, property);
    const SvgXmlAttribute *style = fe_svg_xml_attribute(token, "style");
    unsigned char *bytes;
    uint32_t length, pos = 0u, start;
    int hidden = visibility ? inherited : 0, important = 0;
    if (attribute != 0) {
        bytes = fe_svg_xml_decode(attribute->value.bytes, attribute->value.length, &length);
        if (bytes == 0)
            return -1;
        start = 0u;
        while (start < length && bytes[start] <= 32u)
            ++start;
        while (length > start && bytes[length - 1u] <= 32u)
            --length;
        hidden = visibility ? visibility_value(bytes + start, length - start, inherited)
                            : display_value(bytes + start, length - start);
        if (hidden < 0)
            hidden = visibility ? inherited : 0;
        free(bytes);
    }
    if (style == 0)
        return hidden;
    bytes = fe_svg_xml_decode(style->value.bytes, style->value.length, &length);
    if (bytes == 0)
        return -1;
    while (pos < length) {
        uint32_t key, key_end, value, end, value_end;
        int priority = 0, is_none, is_display;
        unsigned char quote = 0u;
        int parens = 0;
        while (pos < length && (bytes[pos] <= 32u || bytes[pos] == ';'))
            ++pos;
        key = pos;
        while (pos < length && bytes[pos] != ':' && bytes[pos] != ';')
            ++pos;
        key_end = pos;
        while (key_end > key && bytes[key_end - 1u] <= 32u)
            --key_end;
        if (pos == length || bytes[pos] != ':') {
            if (pos < length)
                ++pos;
            continue;
        }
        is_display = css_word(bytes + key, key_end - key, property);
        ++pos;
        while (pos < length && bytes[pos] <= 32u)
            ++pos;
        value = pos;
        while (pos < length) {
            unsigned char c = bytes[pos];
            if (quote) {
                if (c == 0x5cu && pos + 1u < length)
                    ++pos;
                else if (c == quote)
                    quote = 0u;
            } else if (c == 0x22u || c == 0x27u)
                quote = c;
            else if (c == '(')
                ++parens;
            else if (c == ')' && parens)
                --parens;
            else if (c == ';' && !parens)
                break;
            ++pos;
        }
        end = pos;
        while (end > value && bytes[end - 1u] <= 32u)
            --end;
        value_end = end;
        if (end >= value + 10u && css_word(bytes + end - 9u, 9u, "important")) {
            uint32_t bang = end - 9u;
            while (bang > value && bytes[bang - 1u] <= 32u)
                --bang;
            if (bang > value && bytes[bang - 1u] == '!') {
                priority = 1;
                value_end = bang - 1u;
                while (value_end > value && bytes[value_end - 1u] <= 32u)
                    --value_end;
            }
        }
        is_none = visibility ? visibility_value(bytes + value, value_end - value, inherited)
                             : display_value(bytes + value, value_end - value);
        if (is_display && is_none >= 0 && priority >= important) {
            hidden = is_none;
            important = priority;
        }
    }
    free(bytes);
    return hidden;
}

int fe_svg_font_display_none(const SvgXmlToken *token)
{
    return css_hidden(token, 0, 0);
}

int fe_svg_font_visibility_hidden(const SvgXmlToken *token, int inherited)
{
    return css_hidden(token, 1, inherited);
}

