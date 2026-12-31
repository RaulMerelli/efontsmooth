#include "fontengine/core/FontEngineSfntSvgBuild.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static double clamp_opacity(double x)
{
    return x < 0.0 ? 0.0 : x > 1.0 ? 1.0 : x;
}

int fe_ot_svg_property(const OtSvgDocument *doc, uint32_t node, const char *name, char *out,
                        uint32_t capacity)
{
    char resolved[1024];
    int sheet;
    if (!doc || node >= doc->count)
        return -1;
    sheet = fe_svg_css_property(doc, node, name, out, capacity);
    if (sheet < 0)
        return sheet;
    if (!sheet)
        sheet = fe_ot_svg_attribute(&doc->nodes[node].token, name, out, capacity);
    if (sheet <= 0 || !strstr(out, "var("))
        return sheet;
    sheet = fe_svg_css_variables(doc, node, out, resolved, sizeof(resolved));
    if (sheet <= 0)
        return sheet;
    if (strlen(resolved) >= capacity)
        return -1;
    strcpy(out, resolved);
    return 1;
}

/* Resolve inherited presentation properties along the XML ancestry, including
   explicit inherit. The referenced element's ancestry is independent of <use>.
 */
int fe_ot_svg_inherited_property(const OtSvgDocument *doc, uint32_t index, const char *name, char *out,
                                  uint32_t capacity)
{
    while (index != 0xffffffffu && index < doc->count) {
        int found = fe_ot_svg_property(doc, index, name, out, capacity);
        if (found < 0 || (found && strcmp(out, "inherit") != 0))
            return found;
        index = doc->nodes[index].parent;
    }
    return 0;
}

int fe_ot_svg_style_read(uint32_t node, OtSvgStyle *style, double *opacity,
                          const OtSvgDocument *document)
{
    char text[256];
    double value, parent_opacity = style->opacity;
    int found;
    *opacity = 1.0;
    found = fe_ot_svg_property(document, node, "fill", text, sizeof(text));
    if (found < 0)
        return 0;
    if (found && strcmp(text, "inherit") != 0)
        strcpy(style->fill, text);
    found = fe_ot_svg_property(document, node, "stroke", text, sizeof(text));
    if (found < 0)
        return 0;
    if (found && strcmp(text, "inherit") != 0)
        strcpy(style->stroke, text);
    found = fe_ot_svg_property(document, node, "stroke-width", text, sizeof(text));
    if (found < 0)
        return 0;
    if (found && strcmp(text, "inherit") == 0)
        found = 0;
    if (found && (!fe_ot_svg_stroke_length(text, document, &value) || value < 0.0))
        return 0;
    if (found)
        style->stroke_width = value;
    found = fe_ot_svg_property(document, node, "stroke-opacity", text, sizeof(text));
    if (found < 0)
        return 0;
    if (found && strcmp(text, "inherit") == 0)
        found = 0;
    if (found && !fe_ot_svg_number(text, &value))
        return 0;
    if (found)
        style->stroke_opacity = clamp_opacity(value);
    found = fe_ot_svg_property(document, node, "stroke-linecap", text, sizeof(text));
    if (found < 0)
        return 0;
    if (found && strcmp(text, "inherit") != 0)
        style->line_cap = strcmp(text, "round") == 0 ? 1u : strcmp(text, "square") == 0 ? 2u : 0u;
    found = fe_ot_svg_property(document, node, "stroke-linejoin", text, sizeof(text));
    if (found < 0)
        return 0;
    if (found && strcmp(text, "inherit") != 0)
        style->line_join = strcmp(text, "round") == 0 ? 1u : strcmp(text, "bevel") == 0 ? 2u : 0u;
    found = fe_ot_svg_property(document, node, "stroke-miterlimit", text, sizeof(text));
    if (found < 0)
        return 0;
    if (found && strcmp(text, "inherit") == 0)
        found = 0;
    if (found && (!fe_ot_svg_number(text, &value) || value < 1.0))
        return 0;
    if (found)
        style->miter_limit = value;
    found = fe_ot_svg_property(document, node, "color", text, sizeof(text));
    if (found < 0 ||
        (found && strcmp(text, "inherit") != 0 && !fe_ot_svg_color(text, style->color, &style->color)))
        return 0;
    found = fe_ot_svg_property(document, node, "fill-opacity", text, sizeof(text));
    if (found < 0)
        return 0;
    if (found && strcmp(text, "inherit") == 0)
        found = 0;
    if (found && !fe_ot_svg_number(text, &value))
        return 0;
    if (found)
        style->fill_opacity = clamp_opacity(value);
    found = fe_ot_svg_property(document, node, "opacity", text, sizeof(text));
    if (found < 0)
        return 0;
    if (found && strcmp(text, "inherit") == 0)
        *opacity = parent_opacity;
    else if (found && !fe_ot_svg_number(text, &value))
        return 0;
    else if (found)
        *opacity = clamp_opacity(value);
    style->opacity = *opacity;
    found = fe_ot_svg_property(document, node, "fill-rule", text, sizeof(text));
    if (found < 0)
        return 0;
    if (found && strcmp(text, "inherit") != 0)
        style->even_odd = strcmp(text, "evenodd") == 0;
    found = fe_ot_svg_property(document, node, "clip-rule", text, sizeof(text));
    if (found < 0)
        return 0;
    if (found && strcmp(text, "inherit") != 0)
        style->clip_even_odd = strcmp(text, "evenodd") == 0;
    found = fe_ot_svg_property(document, node, "display", text, sizeof(text));
    if (found < 0)
        return 0;
    if (found && strcmp(text, "none") == 0)
        style->visible = 0;
    found = fe_ot_svg_property(document, node, "visibility", text, sizeof(text));
    if (found < 0)
        return 0;
    if (found) {
        if (strcmp(text, "visible") == 0)
            style->paint_visible = 1;
        else if (strcmp(text, "hidden") == 0 || strcmp(text, "collapse") == 0)
            style->paint_visible = 0;
        else if (strcmp(text, "inherit") != 0)
            return 0;
    }
    return fe_ot_svg_stroke_style(node, style, document);
}

static int viewbox_map(const double box[4], double width, double height, const char *align,
                       SvgTransform *map, double *user_width, double *user_height)
{
    double sx = width / box[2], sy = height / box[3], dx = 0.0, dy = 0.0;
    fe_svg_transform_identity(map);
    if (align == 0 || strcmp(align, "none") != 0) {
        double scale = align != 0 && strstr(align, "slice") != 0 ? fmax(sx, sy) : fmin(sx, sy);
        const char *a = align == 0 ? "xMidYMid" : align;
        dx = width - box[2] * scale;
        dy = height - box[3] * scale;
        dx *= strstr(a, "xMin") != 0 ? 0.0 : strstr(a, "xMax") != 0 ? 1.0 : 0.5;
        dy *= strstr(a, "YMin") != 0 ? 0.0 : strstr(a, "YMax") != 0 ? 1.0 : 0.5;
        sx = sy = scale;
    }
    map->v[0] = sx;
    map->v[3] = sy;
    map->v[4] = dx - box[0] * sx;
    map->v[5] = dy - box[1] * sy;
    *user_width = width / sx;
    *user_height = height / sy;
    return fabs(map->v[4]) <= 1.0e12 && fabs(map->v[5]) <= 1.0e12 && sx > 0.0 && sy > 0.0 && sx <= 1.0e12 &&
           sy <= 1.0e12;
}

static int viewbox_values(const SvgXmlToken *token, double box[4])
{
    char text[512];
    uint32_t p = 0u, n, i;
    if (fe_ot_svg_attribute(token, "viewBox", text, sizeof(text)) != 1)
        return 0;
    n = (uint32_t)strlen(text);
    for (i = 0u; i < 4u; ++i)
        if (!fe_svg_font_parse_number((const unsigned char *)text, n, &p, &box[i], 1))
            return 0;
    while (p < n && isspace((unsigned char)text[p]))
        ++p;
    return p == n && box[2] >= 0.0 && box[3] >= 0.0 && fabs(box[0]) <= 1.0e12 && fabs(box[1]) <= 1.0e12 &&
           box[2] <= 1.0e12 && box[3] <= 1.0e12;
}

int fe_ot_svg_node_transform(const SvgXmlToken *token, const OtSvgDocument *doc,
                              const SvgTransform *parent, int nested_viewport, int apply_transform,
                              SvgTransform *transform, SvgTransform *viewport_transform,
                              double *child_width, double *child_height, double *clip_width,
                              double *clip_height, int *is_viewport, int *empty)
{
    SvgTransform base, shift, map;
    char text[512], align[96];
    double x = 0.0, y = 0.0, width = doc->viewport_width, height = doc->viewport_height;
    double box[4], user_width, user_height;
    int found, has_viewbox, has_aspect;
    *is_viewport = 0;
    *empty = 0;
    *child_width = doc->viewport_width;
    *child_height = doc->viewport_height;
    *clip_width = doc->viewport_width;
    *clip_height = doc->viewport_height;
    if (!nested_viewport && !apply_transform) {
        *transform = *parent;
        *viewport_transform = *parent;
        return 1;
    }
    if (apply_transform) {
        if (!fe_svg_transform_parse(token, parent, &base))
            return 0;
    } else
        base = *parent;
    if (fe_svg_xml_name_equals(token->name, "use")) {
        found = fe_ot_svg_attribute(token, "x", text, sizeof(text));
        if (found < 0 || (found && !fe_ot_svg_length(text, doc->viewport_width, &x)))
            return 0;
        found = fe_ot_svg_attribute(token, "y", text, sizeof(text));
        if (found < 0 || (found && !fe_ot_svg_length(text, doc->viewport_height, &y)))
            return 0;
        fe_svg_transform_identity(&shift);
        shift.v[4] = x;
        shift.v[5] = y;
        *viewport_transform = base;
        return fe_svg_transform_multiply(transform, &base, &shift);
    }
    if (!nested_viewport || !fe_svg_xml_name_equals(token->name, "svg")) {
        *transform = base;
        *viewport_transform = base;
        return 1;
    }
    *is_viewport = 1;
    found = fe_ot_svg_attribute(token, "x", text, sizeof(text));
    if (found < 0 || (found && !fe_ot_svg_length(text, doc->viewport_width, &x)))
        return 0;
    found = fe_ot_svg_attribute(token, "y", text, sizeof(text));
    if (found < 0 || (found && !fe_ot_svg_length(text, doc->viewport_height, &y)))
        return 0;
    found = fe_ot_svg_attribute(token, "width", text, sizeof(text));
    if (found < 0 || (found && !fe_ot_svg_length(text, doc->viewport_width, &width)) || width < 0.0)
        return 0;
    found = fe_ot_svg_attribute(token, "height", text, sizeof(text));
    if (found < 0 || (found && !fe_ot_svg_length(text, doc->viewport_height, &height)) || height < 0.0)
        return 0;
    *clip_width = width;
    *clip_height = height;
    fe_svg_transform_identity(&shift);
    shift.v[4] = x;
    shift.v[5] = y;
    if (!fe_svg_transform_multiply(viewport_transform, &base, &shift))
        return 0;
    has_viewbox = fe_ot_svg_attribute(token, "viewBox", text, sizeof(text));
    if (has_viewbox < 0)
        return 0;
    if (has_viewbox && !viewbox_values(token, box))
        return 0;
    has_aspect = fe_ot_svg_attribute(token, "preserveAspectRatio", align, sizeof(align));
    if (has_aspect < 0)
        return 0;
    if (width == 0.0 || height == 0.0 || (has_viewbox && (box[2] == 0.0 || box[3] == 0.0))) {
        *empty = 1;
        *transform = *viewport_transform;
        *child_width = width;
        *child_height = height;
        return 1;
    }
    if (!has_viewbox) {
        *transform = *viewport_transform;
        *child_width = width;
        *child_height = height;
        return 1;
    }
    if (!viewbox_map(box, width, height, has_aspect ? align : 0, &map, &user_width, &user_height) ||
        !fe_svg_transform_multiply(transform, viewport_transform, &map))
        return 0;
    *child_width = user_width;
    *child_height = user_height;
    return 1;
}

int fe_ot_svg_viewport_clip(const OtSvgDocument *doc, uint32_t index, int *clip)
{
    uint32_t at = index, depth = 0u;
    while (at != 0xffffffffu && at < doc->count && depth++ <= doc->count) {
        char value[96];
        int found = fe_ot_svg_property(doc, at, "overflow", value, sizeof(value));
        if (found < 0)
            return 0;
        if (found && strcmp(value, "inherit") == 0) {
            at = doc->nodes[at].parent;
            continue;
        }
        if (found && (strcmp(value, "hidden") == 0 || strcmp(value, "scroll") == 0)) {
            *clip = 1;
            return 1;
        }
        if (found && (strcmp(value, "visible") == 0 || strcmp(value, "auto") == 0)) {
            *clip = 0;
            return 1;
        }
        *clip =
            fe_svg_xml_name_equals(doc->nodes[at].token.name, "svg") && doc->nodes[at].parent != 0xffffffffu;
        return 1;
    }
    *clip = 0;
    return 1;
}

int fe_ot_svg_add_viewport_clip(SvgBuild *build, const SvgTransform *transform, double width,
                                 double height, const OtSvgStyle *style)
{
    static const unsigned char rect_name[] = "rect", x_name[] = "x", y_name[] = "y";
    static const unsigned char width_name[] = "width", height_name[] = "height", zero[] = "0";
    SvgXmlToken rect;
    char w[64], h[64];
    int ok;
    memset(&rect, 0, sizeof(rect));
    sprintf(w, "%.17g", width);
    sprintf(h, "%.17g", height);
    rect.name.bytes = rect_name;
    rect.name.length = 4u;
    rect.attribute_count = 4u;
    rect.attributes[0].name.bytes = x_name;
    rect.attributes[0].name.length = 1u;
    rect.attributes[0].value.bytes = zero;
    rect.attributes[0].value.length = 1u;
    rect.attributes[1].name.bytes = y_name;
    rect.attributes[1].name.length = 1u;
    rect.attributes[1].value.bytes = zero;
    rect.attributes[1].value.length = 1u;
    rect.attributes[2].name.bytes = width_name;
    rect.attributes[2].name.length = 5u;
    rect.attributes[2].value.bytes = (const unsigned char *)w;
    rect.attributes[2].value.length = (uint32_t)strlen(w);
    rect.attributes[3].name.bytes = height_name;
    rect.attributes[3].name.length = 6u;
    rect.attributes[3].value.bytes = (const unsigned char *)h;
    rect.attributes[3].value.length = (uint32_t)strlen(h);
    if (fe_ot_svg_add_layer(build, 4, 1.0) == 0)
        return 0;
    ++build->clipping;
    ok = fe_ot_svg_add_shape(build, &rect, transform, style, 1.0, 1);
    --build->clipping;
    return ok && fe_ot_svg_add_layer(build, 5, 1.0) != 0;
}

int fe_ot_svg_nested_viewport(SvgBuild *b, uint32_t index, const SvgTransform *parent,
                               OtSvgStyle inherited, uint32_t depth, double opacity)
{
    const OtSvgNode *node = &b->doc.nodes[index];
    const SvgXmlToken *token = &node->token;
    SvgTransform transform, viewport_transform;
    const SvgTransform *child_parent;
    double previous_width, previous_height, child_width, child_height;
    double clip_width, clip_height;
    uint32_t i;
    int empty, is_viewport, viewport_clip, ok;
    if (!fe_ot_svg_node_transform(token, &b->doc, parent, 1, !(b->measuring && depth == 0u), &transform,
                                   &viewport_transform, &child_width, &child_height, &clip_width,
                                   &clip_height, &is_viewport, &empty) ||
        !is_viewport)
        return 0;
    if (empty)
        return 1;
    child_parent = (b->measuring && depth == 0u) ? parent : &transform;
    previous_width = b->doc.viewport_width;
    previous_height = b->doc.viewport_height;
    b->doc.viewport_width = child_width;
    b->doc.viewport_height = child_height;
    ok = 0;
    if (!inherited.visible || (!b->measuring && !b->clipping && opacity == 0.0)) {
        ok = 1;
        goto nested_done;
    }
    viewport_clip = 0;
    if (!b->measuring && !fe_ot_svg_viewport_clip(&b->doc, index, &viewport_clip))
        goto nested_done;
    if (!b->measuring && !b->clipping && opacity != 1.0 && fe_ot_svg_add_layer(b, 1, opacity) == 0)
        goto nested_done;
    if (viewport_clip && fe_ot_svg_add_layer(b, 3, 1.0) == 0)
        goto nested_done;
    ok = 1;
    for (i = index + 1u; i < node->end; i = b->doc.nodes[i].end)
        if (!fe_ot_svg_document_walk(b, i, child_parent, inherited, depth + 1u)) {
            ok = 0;
            break;
        }
    if (!ok)
        goto nested_done;
    if (viewport_clip &&
        !fe_ot_svg_add_viewport_clip(b, &viewport_transform, clip_width, clip_height, &inherited))
        ok = 0;
    if (ok && !b->measuring && !b->clipping && opacity != 1.0 && fe_ot_svg_add_layer(b, 2, 1.0) == 0)
        ok = 0;
nested_done:
    b->doc.viewport_width = previous_width;
    b->doc.viewport_height = previous_height;
    return ok;
}

int fe_ot_svg_viewport(const SvgXmlToken *root, double upem, SvgTransform *m, OtSvgDocument *doc)
{
    char text[512], align[96];
    double v[4], w = upem, h = upem, user_width, user_height;
    SvgTransform map;
    uint32_t p = 0u, n, i;
    int found;
    fe_svg_transform_identity(m);
    doc->viewport_width = doc->viewport_height = upem;
    found = fe_ot_svg_attribute(root, "viewBox", text, sizeof(text));
    if (found < 0)
        return 0;
    if (!found) {
        found = fe_ot_svg_attribute(root, "width", text, sizeof(text));
        if (found < 0 || (found && !fe_ot_svg_length(text, upem, &w)))
            return 0;
        found = fe_ot_svg_attribute(root, "height", text, sizeof(text));
        if (found < 0 || (found && !fe_ot_svg_length(text, upem, &h)))
            return 0;
        doc->viewport_width = w;
        doc->viewport_height = h;
        return w > 0.0 && h > 0.0;
    }
    n = (uint32_t)strlen(text);
    for (i = 0u; i < 4u; ++i)
        if (!fe_svg_font_parse_number((const unsigned char *)text, n, &p, &v[i], 1))
            return 0;
    while (p < n && isspace((unsigned char)text[p]))
        ++p;
    if (p != n || v[2] <= 0.0 || v[3] <= 0.0)
        return 0;
    doc->viewport_width = v[2];
    doc->viewport_height = v[3];
    found = fe_ot_svg_attribute(root, "width", text, sizeof(text));
    if (found < 0 || (found && !fe_ot_svg_length(text, upem, &w)))
        return 0;
    found = fe_ot_svg_attribute(root, "height", text, sizeof(text));
    if (found < 0 || (found && !fe_ot_svg_length(text, upem, &h)))
        return 0;
    if (w <= 0.0 || h <= 0.0)
        return 0;
    found = fe_ot_svg_attribute(root, "preserveAspectRatio", align, sizeof(align));
    if (found < 0)
        return 0;
    if (w <= 0.0 || h <= 0.0 || !viewbox_map(v, w, h, found ? align : 0, &map, &user_width, &user_height))
        return 0;
    *m = map;
    doc->viewport_width = user_width;
    doc->viewport_height = user_height;
    return 1;
}
