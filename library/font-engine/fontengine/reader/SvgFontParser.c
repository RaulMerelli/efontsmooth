#include "fontengine/reader/SvgFontReaderInternal.h"
#include "fontengine/reader/SvgFontXml.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static unsigned char *copy_attribute(const SvgXmlToken *token, const char *name, uint32_t *length,
                                     int *present)
{
    const SvgXmlAttribute *attribute = fe_svg_xml_attribute(token, name);
    if (present != 0)
        *present = attribute != 0;
    if (attribute == 0) {
        *length = 0u;
        return 0;
    }
    return fe_svg_xml_decode(attribute->value.bytes, attribute->value.length, length);
}

static int attribute_number(const SvgXmlToken *token, const char *name, double fallback, double *value)
{
    uint32_t length = 0u, position = 0u;
    unsigned char *text = copy_attribute(token, name, &length, 0);
    double parsed;
    if (text == 0) {
        if (fe_svg_xml_attribute(token, name) != 0)
            return 0;
        *value = fallback;
        return 1;
    }
    if (length == 0u) {
        free(text);
        *value = fallback;
        return 1;
    }
    if (!fe_svg_font_parse_number(text, length, &position, &parsed, 0)) {
        free(text);
        return 0;
    }
    while (position < length && (text[position] == ' ' || text[position] == '\t' || text[position] == '\r' ||
                                 text[position] == '\n'))
        ++position;
    free(text);
    if (position != length)
        return 0;
    *value = parsed;
    return 1;
}

static int vertical_attributes(const SvgXmlToken *token, double *advance, double *x, double *y,
                               unsigned int *flags)
{
    *flags = 0u;
    if (fe_svg_xml_attribute(token, "vert-adv-y") != 0) {
        if (!attribute_number(token, "vert-adv-y", 0.0, advance) || *advance < 0.0 || *advance > 1.0e7)
            return 0;
        *flags |= SVG_VERTICAL_ADVANCE;
    }
    if (fe_svg_xml_attribute(token, "vert-origin-x") != 0) {
        if (!attribute_number(token, "vert-origin-x", 0.0, x) || fabs(*x) > 1.0e7)
            return 0;
        *flags |= SVG_VERTICAL_X;
    }
    if (fe_svg_xml_attribute(token, "vert-origin-y") != 0) {
        if (!attribute_number(token, "vert-origin-y", 0.0, y) || fabs(*y) > 1.0e7)
            return 0;
        *flags |= SVG_VERTICAL_Y;
    }
    return 1;
}

static int face_metric_attributes(FontEngineSvgFontView *view, const SvgXmlToken *token)
{
    FontEngineMetrics *m = &view->face_metrics;
    if (!attribute_number(token, "x-height", 0.0, &m->x_height) ||
        !attribute_number(token, "cap-height", 0.0, &m->cap_height) ||
        !attribute_number(token, "underline-position", 0.0, &m->underline_position) ||
        !attribute_number(token, "underline-thickness", 0.0, &m->underline_thickness) ||
        !attribute_number(token, "strikethrough-position", 0.0, &m->strike_position) ||
        !attribute_number(token, "strikethrough-thickness", 0.0, &m->strike_thickness))
        return 0;
    if (m->x_height < 0.0 || m->cap_height < 0.0 || m->underline_thickness < 0.0 ||
        m->strike_thickness < 0.0 || m->x_height > 1.0e7 || m->cap_height > 1.0e7 ||
        fabs(m->underline_position) > 1.0e7 || m->underline_thickness > 1.0e7 ||
        fabs(m->strike_position) > 1.0e7 || m->strike_thickness > 1.0e7)
        return 0;
    m->underline_position = -m->underline_position;
    return 1;
}

static int append_glyph(FontEngineSvgFontView *view)
{
    SvgStoredGlyph *grown;
    uint32_t capacity;
    if (view->glyph_count >= SVG_FONT_MAX_GLYPHS)
        return 0;
    if (view->glyph_count == view->glyph_capacity) {
        capacity = view->glyph_capacity == 0u ? 64u : view->glyph_capacity * 2u;
        if (capacity < view->glyph_capacity || capacity > SVG_FONT_MAX_GLYPHS)
            capacity = SVG_FONT_MAX_GLYPHS;
        grown = (SvgStoredGlyph *)realloc(view->glyphs, (size_t)capacity * sizeof(grown[0]));
        if (grown == 0)
            return 0;
        view->glyphs = grown;
        view->glyph_capacity = capacity;
    }
    memset(&view->glyphs[view->glyph_count], 0, sizeof(view->glyphs[view->glyph_count]));
    ++view->glyph_count;
    return 1;
}

static int append_path(const SvgXmlToken *token, const char *attribute_name,
                       FontEngineSvgPathCommand **commands, uint32_t *count, uint32_t *capacity,
                       uint32_t *total_commands, const SvgTransform *transform)
{
    uint32_t length = 0u, start_count = *count;
    unsigned char *path = copy_attribute(token, attribute_name, &length, 0);
    int result;
    if (path == 0) {
        return fe_svg_xml_attribute(token, attribute_name) == 0;
    }
    if (length == 0u) {
        free(path);
        return 1;
    }
    result = fe_svg_font_parse_path(path, length, commands, count, capacity,
                                     start_count + (SVG_FONT_MAX_PATH_COMMANDS - *total_commands));
    free(path);
    if (!result || *count - start_count > SVG_FONT_MAX_PATH_COMMANDS - *total_commands ||
        (transform != 0 && !fe_svg_transform_commands(transform, *commands, start_count, *count)))
        return 0;
    *total_commands += *count - start_count;
    return 1;
}

static int set_font_string(const SvgXmlToken *token, const char *attribute_name,
                           unsigned char **destination, uint32_t *destination_length)
{
    uint32_t length = 0u;
    unsigned char *value = copy_attribute(token, attribute_name, &length, 0);
    if (value == 0 && fe_svg_xml_attribute(token, attribute_name) != 0)
        return 0;
    free(*destination);
    *destination = value;
    *destination_length = length;
    return 1;
}

static int shape_element(SvgXmlSlice name)
{
    return fe_svg_xml_name_equals(name, "rect") || fe_svg_xml_name_equals(name, "circle") ||
           fe_svg_xml_name_equals(name, "ellipse") || fe_svg_xml_name_equals(name, "line") ||
           fe_svg_xml_name_equals(name, "polygon") || fe_svg_xml_name_equals(name, "polyline");
}

int fe_svg_font_nonrendering(SvgXmlSlice name)
{
    return fe_svg_xml_name_equals(name, "defs") || fe_svg_xml_name_equals(name, "symbol") ||
           fe_svg_xml_name_equals(name, "desc") || fe_svg_xml_name_equals(name, "title") ||
           fe_svg_xml_name_equals(name, "metadata") || fe_svg_xml_name_equals(name, "clipPath") ||
           fe_svg_xml_name_equals(name, "mask") || fe_svg_xml_name_equals(name, "pattern") ||
           fe_svg_xml_name_equals(name, "linearGradient") || fe_svg_xml_name_equals(name, "radialGradient") ||
           fe_svg_xml_name_equals(name, "filter") || fe_svg_xml_name_equals(name, "marker") ||
           fe_svg_xml_name_equals(name, "style") || fe_svg_xml_name_equals(name, "script");
}

FontEngineStatus fe_svg_font_parse_xml(const unsigned char *bytes, uint32_t byte_count,
                                           uint32_t face_index, FontEngineSvgFontView *view)
{
    SvgXmlScanner scanner;
    SvgXmlToken token;
    SvgTransform transforms[65];
    int visibility[65];
    uint32_t total_commands = 0u, active_glyph = 0u, skip_depth = 0u, font_index = 0u;
    int active_kind = 0, in_font = 0, saw_svg = 0, saw_font = 0, saw_face = 0;
    int token_result;
    memset(&scanner, 0, sizeof(scanner));
    scanner.bytes = bytes;
    scanner.length = byte_count;
    if (byte_count >= 3u && bytes[0] == 0xefu && bytes[1] == 0xbbu && bytes[2] == 0xbfu)
        scanner.position = 3u;
    while ((token_result = fe_svg_xml_next(&scanner, &token)) > 0) {
        if (skip_depth != 0u) {
            if (token.kind == 2u && scanner.depth < skip_depth)
                skip_depth = 0u;
            continue;
        }
        if (token.kind == 1u) {
            uint32_t depth = scanner.depth - (token.self_closing ? 0u : 1u);
            if (token.name.length == 0u) {
                if (!token.self_closing)
                    skip_depth = scanner.depth;
                continue;
            }
            if (depth >= 65u)
                return FONT_ENGINE_INVALID_FONT;
            if (!in_font && fe_svg_xml_name_equals(token.name, "font")) {
                if (font_index++ != face_index) {
                    if (!token.self_closing)
                        skip_depth = scanner.depth;
                    continue;
                }
            }
            if (active_kind != 0) {
                int hidden = fe_svg_font_display_none(&token);
                SvgTransform parent;
                if (hidden < 0)
                    return FONT_ENGINE_INVALID_FONT;
                if (hidden) {
                    if (!token.self_closing)
                        skip_depth = scanner.depth;
                    continue;
                }
                visibility[depth] = fe_svg_font_visibility_hidden(&token, depth ? visibility[depth - 1u] : 0);
                if (visibility[depth] < 0)
                    return FONT_ENGINE_INVALID_FONT;
                if (depth != 0u)
                    parent = transforms[depth - 1u];
                else
                    fe_svg_transform_identity(&parent);
                if (fe_svg_xml_name_equals(token.name, "g") || fe_svg_xml_name_equals(token.name, "a") ||
                    fe_svg_xml_name_equals(token.name, "path") ||
                    fe_svg_xml_name_equals(token.name, "use") || shape_element(token.name)) {
                    if (!fe_svg_transform_parse(&token, &parent, &transforms[depth]))
                        return FONT_ENGINE_INVALID_FONT;
                } else
                    transforms[depth] = parent;
            }
            if (!saw_svg) {
                if (!fe_svg_xml_name_equals(token.name, "svg"))
                    return FONT_ENGINE_INVALID_FONT;
                saw_svg = 1;
            } else if (!saw_font && fe_svg_xml_name_equals(token.name, "font")) {
                double advance;
                if (!attribute_number(&token, "horiz-adv-x", 1000.0, &advance) || advance < 0.0 ||
                    advance > 1.0e7 ||
                    !attribute_number(&token, "horiz-origin-x", 0.0, &view->horizontal_origin_x) ||
                    !attribute_number(&token, "horiz-origin-y", 0.0, &view->horizontal_origin_y) ||
                    fabs(view->horizontal_origin_x) > 1.0e7 || fabs(view->horizontal_origin_y) > 1.0e7 ||
                    !vertical_attributes(&token, &view->vertical_advance, &view->vertical_origin_x,
                                         &view->vertical_origin_y, &view->vertical_flags))
                    return FONT_ENGINE_INVALID_FONT;
                view->default_advance = advance;
                view->missing_advance = advance;
                saw_font = 1;
                in_font = 1;
            } else if (in_font && fe_svg_xml_name_equals(token.name, "font-face")) {
                double units, ascent, descent, default_ascent, default_descent;
                if (saw_face || !set_font_string(&token, "font-family", &view->family, &view->family_length) ||
                    !set_font_string(&token, "font-style", &view->style, &view->style_length) ||
                    !attribute_number(&token, "units-per-em", 1000.0, &units) ||
                    !fe_svg_font_descriptors(view, &token) || !fe_svg_font_sizes(view, &token) ||
                    !fe_svg_font_unicode_ranges(view, &token) ||
                    !face_metric_attributes(view, &token))
                    return FONT_ENGINE_INVALID_FONT;
                /* Without either origin or ascent, retain the conventional 80/20 split. */
                default_ascent =
                    (view->vertical_flags & SVG_VERTICAL_Y) ? units - view->vertical_origin_y : units * 0.8;
                if (!attribute_number(&token, "ascent", default_ascent, &ascent))
                    return FONT_ENGINE_INVALID_FONT;
                default_descent = (view->vertical_flags & SVG_VERTICAL_Y)
                                      ? view->vertical_origin_y
                                      : (fe_svg_xml_attribute(&token, "ascent") != 0 ? ascent : units * 0.2);
                if (!attribute_number(&token, "descent", default_descent, &descent))
                    return FONT_ENGINE_INVALID_FONT;
                view->units_per_em = units;
                view->ascent = ascent;
                view->descent = -fabs(descent);
                view->face_metrics.ascent = ascent;
                view->face_metrics.descent = fabs(descent);
                if (units <= 0.0 || units > 1.0e7 || ascent <= 0.0 || ascent <= view->descent ||
                    fabs(ascent) > 1.0e7 || fabs(view->descent) > 1.0e7)
                    return FONT_ENGINE_INVALID_FONT;
                saw_face = 1;
            } else if (in_font && (fe_svg_xml_name_equals(token.name, "glyph") ||
                                   fe_svg_xml_name_equals(token.name, "missing-glyph"))) {
                double advance;
                int is_missing = fe_svg_xml_name_equals(token.name, "missing-glyph");
                if (!attribute_number(&token, "horiz-adv-x", view->default_advance, &advance) ||
                    advance < 0.0 || advance > 1.0e7)
                    return FONT_ENGINE_INVALID_FONT;
                if (is_missing) {
                    view->missing_advance = advance;
                    if (!vertical_attributes(&token, &view->missing_vertical_advance,
                                             &view->missing_vertical_origin_x,
                                             &view->missing_vertical_origin_y, &view->missing_vertical_flags))
                        return FONT_ENGINE_INVALID_FONT;
                    active_kind = 2;
                } else {
                    SvgStoredGlyph *glyph;
                    if (!append_glyph(view))
                        return FONT_ENGINE_OUT_OF_MEMORY;
                    active_glyph = view->glyph_count - 1u;
                    glyph = &view->glyphs[active_glyph];
                    glyph->advance = advance;
                    {
                        uint32_t length = 0u;
                        unsigned char *orientation = copy_attribute(&token, "orientation", &length, 0);
                        if (orientation == 0 && fe_svg_xml_attribute(&token, "orientation") != 0)
                            return FONT_ENGINE_INVALID_FONT;
                        if (orientation != 0) {
                            if (length != 1u || (orientation[0] != 'h' && orientation[0] != 'v')) {
                                free(orientation);
                                return FONT_ENGINE_INVALID_FONT;
                            }
                            glyph->orientation = orientation[0];
                            free(orientation);
                        }
                    }
                    if (!vertical_attributes(&token, &glyph->vertical_advance, &glyph->vertical_origin_x,
                                             &glyph->vertical_origin_y, &glyph->vertical_flags))
                        return FONT_ENGINE_INVALID_FONT;
                    glyph->unicode = copy_attribute(&token, "unicode", &glyph->unicode_length, 0);
                    if (glyph->unicode == 0 && fe_svg_xml_attribute(&token, "unicode") != 0)
                        return FONT_ENGINE_INVALID_FONT;
                    glyph->id = copy_attribute(&token, "id", &glyph->id_length, 0);
                    if (glyph->id == 0 && fe_svg_xml_attribute(&token, "id") != 0)
                        return FONT_ENGINE_INVALID_FONT;
                    glyph->name = copy_attribute(&token, "glyph-name", &glyph->name_length, 0);
                    if (glyph->name == 0 && fe_svg_xml_attribute(&token, "glyph-name") != 0)
                        return FONT_ENGINE_INVALID_FONT;
                    glyph->languages = copy_attribute(&token, "lang", &glyph->languages_length, 0);
                    if (glyph->languages == 0 && fe_svg_xml_attribute(&token, "lang") != 0)
                        return FONT_ENGINE_INVALID_FONT;
                    {
                        uint32_t length = 0u;
                        unsigned char *form = copy_attribute(&token, "arabic-form", &length, 0);
                        if (form == 0 && fe_svg_xml_attribute(&token, "arabic-form") != 0)
                            return FONT_ENGINE_INVALID_FONT;
                        if (form != 0) {
                            if (length == 7u && memcmp(form, "initial", 7u) == 0)
                                glyph->arabic_form = 0x696e6974u;
                            else if (length == 6u && memcmp(form, "medial", 6u) == 0)
                                glyph->arabic_form = 0x6d656469u;
                            else if (length == 8u && memcmp(form, "terminal", 8u) == 0)
                                glyph->arabic_form = 0x66696e61u;
                            else if (length == 8u && memcmp(form, "isolated", 8u) == 0)
                                glyph->arabic_form = 0x69736f6cu;
                            else {
                                free(form);
                                return FONT_ENGINE_INVALID_FONT;
                            }
                            free(form);
                        }
                    }
                    active_kind = 1;
                }
                if (!append_path(&token, "d",
                                 is_missing ? &view->missing_commands : &view->glyphs[active_glyph].commands,
                                 is_missing ? &view->missing_command_count
                                            : &view->glyphs[active_glyph].command_count,
                                 is_missing ? &view->missing_command_capacity
                                            : &view->glyphs[active_glyph].command_capacity,
                                 &total_commands, 0))
                    return FONT_ENGINE_INVALID_FONT;
                fe_svg_transform_identity(&transforms[depth]);
                visibility[depth] = fe_svg_font_visibility_hidden(&token, 0);
                if (visibility[depth] < 0)
                    return FONT_ENGINE_INVALID_FONT;
                if (token.self_closing)
                    active_kind = 0;
            } else if (in_font && active_kind == 0 &&
                       (fe_svg_xml_name_equals(token.name, "hkern") ||
                        fe_svg_xml_name_equals(token.name, "vkern"))) {
                if (!fe_svg_font_add_kern(view, &token, fe_svg_xml_name_equals(token.name, "vkern")))
                    return FONT_ENGINE_INVALID_FONT;
            } else if (in_font && active_kind != 0 &&
                       (fe_svg_xml_name_equals(token.name, "path") ||
                        fe_svg_xml_name_equals(token.name, "use") || shape_element(token.name) ||
                        fe_svg_xml_name_equals(token.name, "image"))) {
                if (active_kind == 1)
                    view->glyphs[active_glyph].has_graphics = 1;
                else
                    view->missing_has_graphics = 1;
                if (fe_svg_xml_name_equals(token.name, "use")) {
                    SvgStoredGlyph *glyph = active_kind == 1 ? &view->glyphs[active_glyph] : 0;
                    if (!fe_svg_font_append_use(
                            view, bytes, byte_count, &token, &transforms[depth], visibility[depth],
                            active_kind == 1 ? &glyph->commands : &view->missing_commands,
                            active_kind == 1 ? &glyph->command_count : &view->missing_command_count,
                            active_kind == 1 ? &glyph->command_capacity : &view->missing_command_capacity,
                            &total_commands))
                        return FONT_ENGINE_INVALID_FONT;
                    if (!token.self_closing)
                        skip_depth = scanner.depth;
                } else if (!visibility[depth] && fe_svg_xml_name_equals(token.name, "path")) {
                    SvgStoredGlyph *glyph = active_kind == 1 ? &view->glyphs[active_glyph] : 0;
                    if (!append_path(&token, "d", active_kind == 1 ? &glyph->commands : &view->missing_commands,
                                     active_kind == 1 ? &glyph->command_count : &view->missing_command_count,
                                     active_kind == 1 ? &glyph->command_capacity : &view->missing_command_capacity,
                                     &total_commands, &transforms[depth]))
                        return FONT_ENGINE_INVALID_FONT;
                } else if (!visibility[depth] && shape_element(token.name)) {
                    SvgStoredGlyph *glyph = active_kind == 1 ? &view->glyphs[active_glyph] : 0;
                    if (!fe_svg_font_append_shape(&token, active_kind == 1 ? &glyph->commands : &view->missing_commands,
                            active_kind == 1 ? &glyph->command_count : &view->missing_command_count,
                            active_kind == 1 ? &glyph->command_capacity : &view->missing_command_capacity,
                            &total_commands, &transforms[depth]))
                        return FONT_ENGINE_INVALID_FONT;
                }
            } else if (in_font && active_kind != 0 &&
                       fe_svg_font_nonrendering(token.name)) {
                if (!token.self_closing)
                    skip_depth = scanner.depth;
            }
            if (token.self_closing && fe_svg_xml_name_equals(token.name, "font") && in_font)
                in_font = 0;
        } else if (token.kind == 2u) {
            if (fe_svg_xml_name_equals(token.name, "glyph") ||
                fe_svg_xml_name_equals(token.name, "missing-glyph"))
                active_kind = 0;
            else if (fe_svg_xml_name_equals(token.name, "font") && in_font)
                in_font = 0;
        }
    }
    if (token_result < 0 || !saw_svg || !saw_font || !saw_face)
        return FONT_ENGINE_INVALID_FONT;
    return FONT_ENGINE_OK;
}
