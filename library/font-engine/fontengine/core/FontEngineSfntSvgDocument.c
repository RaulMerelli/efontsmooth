#include "fontengine/core/FontEngineSfntSvgBuild.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int shape_name(SvgXmlSlice name)
{
    return fe_svg_xml_name_equals(name, "path") || fe_svg_xml_name_equals(name, "rect") ||
           fe_svg_xml_name_equals(name, "circle") || fe_svg_xml_name_equals(name, "ellipse") ||
           fe_svg_xml_name_equals(name, "line") || fe_svg_xml_name_equals(name, "polygon") ||
           fe_svg_xml_name_equals(name, "polyline");
}

static int add_image(SvgBuild *b, const SvgXmlToken *t, const SvgTransform *transform, double opacity)
{
    OtSvgLayer *layer = fe_ot_svg_add_layer(b, 0, opacity);
    int ok;
    if (!layer)
        return 0;
    ok = fe_ot_svg_add_image(t, transform, &b->doc, layer);
    if (ok && layer->image.rgba) {
        uint64_t bytes = (uint64_t)layer->image.width * layer->image.height * 4u;
        if (bytes > 268435456u - b->image_bytes)
            return 0;
        b->image_bytes += (uint32_t)bytes;
    }
    if (ok && !layer->count)
        --b->count;
    return ok;
}

int fe_ot_svg_document_walk(SvgBuild *b, uint32_t index, const SvgTransform *parent,
                             OtSvgStyle inherited, uint32_t depth);

static int walk_body(SvgBuild *b, uint32_t index, const SvgTransform *parent, OtSvgStyle inherited,
                     uint32_t depth)
{
    const OtSvgNode *node = &b->doc.nodes[index];
    const SvgXmlToken *t = &node->token;
    SvgTransform transform, viewport_transform;
    double opacity;
    double previous_width, previous_height, child_width, child_height, clip_width, clip_height;
    uint32_t i;
    int empty, is_viewport, viewport_clip, ok;
    if (depth >= 64u || ++b->visits > FE_SVG_NODE_LIMIT * 8u)
        return 0;
    for (i = 0u; i < depth; ++i)
        if (b->active[i] == index)
            return 0;
    b->active[depth] = index;
    if (!fe_ot_svg_style_read(index, &inherited, &opacity, &b->doc))
        return 0;
    /* A clipPath is only rendered when referenced, and its own display is
     * ignored. */
    if (fe_svg_xml_name_equals(t->name, "clipPath")) {
        if (!b->clipping)
            return 1;
        inherited.visible = 1;
        opacity = inherited.opacity = 1.0;
    }
    if (fe_svg_xml_name_equals(t->name, "svg") && node->parent != 0xffffffffu)
        return fe_ot_svg_nested_viewport(b, index, parent, inherited, depth, opacity);
    if (b->measuring && depth == 0u)
        transform = *parent;
    else if (!fe_ot_svg_node_transform(t, &b->doc, parent, 0, 1, &transform, &viewport_transform,
                                        &child_width, &child_height, &clip_width, &clip_height, &is_viewport,
                                        &empty))
        return 0;
    if (!inherited.visible || (!b->measuring && !b->clipping && opacity == 0.0))
        return 1;
    if (shape_name(t->name)) {
        if (!b->measuring && !inherited.paint_visible)
            return 1;
        if (!b->measuring && !b->clipping && opacity != 1.0 && fe_ot_svg_add_layer(b, 1, opacity) == 0)
            return 0;
        if (!fe_ot_svg_add_shape(b, t, &transform, &inherited, 1.0, b->clipping || b->measuring))
            return 0;
        return b->measuring || b->clipping || opacity == 1.0 || fe_ot_svg_add_layer(b, 2, 1.0) != 0;
    }
    if (fe_svg_xml_name_equals(t->name, "image") && !b->measuring && !inherited.paint_visible)
        return 1;
    if (fe_svg_xml_name_equals(t->name, "image"))
        return add_image(b, t, &transform, opacity);
    if (fe_svg_xml_name_equals(t->name, "use")) {
        char href[256];
        uint32_t target;
        int found = fe_ot_svg_attribute(t, "href", href, sizeof(href));
        if (found != 1 || href[0] != '#')
            return 0;
        target = fe_ot_svg_find_id(&b->doc, href + 1);
        if (target == 0xffffffffu)
            return 0;
        if (!b->measuring && !b->clipping && opacity != 1.0 && fe_ot_svg_add_layer(b, 1, opacity) == 0)
            return 0;
        if (fe_svg_xml_name_equals(b->doc.nodes[target].token.name, "symbol")) {
            static const unsigned char group_name[] = "g";
            SvgXmlToken *symbol = &b->doc.nodes[target].token;
            SvgXmlSlice original = symbol->name;
            SvgTransform viewport;
            int empty, ok;
            if (!fe_svg_symbol_transform(symbol, t, &transform, &viewport, &empty))
                return 0;
            if (!empty) {
                symbol->name.bytes = group_name;
                symbol->name.length = 1u;
                ok = fe_ot_svg_document_walk(b, target, &viewport, inherited, depth + 1u);
                symbol->name = original;
                if (!ok)
                    return 0;
            }
        } else if (fe_svg_xml_name_equals(b->doc.nodes[target].token.name, "svg")) {
            SvgXmlToken *svg = &b->doc.nodes[target].token;
            SvgXmlToken original = *svg, replacement;
            if (!fe_svg_core_use_dimensions(&replacement, &original, t))
                return 0;
            *svg = replacement;
            ok = fe_ot_svg_document_walk(b, target, &transform, inherited, depth + 1u);
            *svg = original;
            if (!ok)
                return 0;
        } else if (!fe_ot_svg_document_walk(b, target, &transform, inherited, depth + 1u))
            return 0;
        return b->measuring || b->clipping || opacity == 1.0 || fe_ot_svg_add_layer(b, 2, 1.0) != 0;
    }
    if (!fe_svg_xml_name_equals(t->name, "g") && !fe_svg_xml_name_equals(t->name, "a") &&
        !fe_svg_xml_name_equals(t->name, "svg") && !fe_svg_xml_name_equals(t->name, "clipPath"))
        return 1;
    if (!b->measuring && !b->clipping && opacity != 1.0 && fe_ot_svg_add_layer(b, 1, opacity) == 0)
        return 0;
    for (i = index + 1u; i < node->end; i = b->doc.nodes[i].end)
        if (!fe_ot_svg_document_walk(b, i, &transform, inherited, depth + 1u))
            return 0;
    return b->measuring || b->clipping || opacity == 1.0 || fe_ot_svg_add_layer(b, 2, 1.0) != 0;
}

static void release_layers(SvgBuild *b)
{
    uint32_t i;
    for (i = 0u; i < b->count; ++i) {
        free(b->layers[i].commands);
        free(b->layers[i].stroke_commands);
        free(b->layers[i].paint.stops);
        font_engine_image_release(&b->layers[i].image);
    }
    free(b->layers);
}

/* Measure in the referencing element's user space, excluding its own transform,
   clipping, opacity and stroke. Descendant transforms still apply. */
static int object_bounds(SvgBuild *b, uint32_t index, OtSvgStyle style, double bounds[4])
{
    SvgBuild measure = *b;
    SvgTransform identity;
    uint32_t i;
    int ok, has_bounds = 0;
    measure.layers = 0;
    measure.count = measure.capacity = measure.command_count = measure.image_bytes = 0u;
    measure.measuring = 1;
    measure.clipping = 0;
    fe_svg_transform_identity(&identity);
    ok = walk_body(&measure, index, &identity, style, 0u);
    for (i = 0u; ok && i < measure.count; ++i) {
        double l, t, r, bottom;
        OtSvgLayer *layer = &measure.layers[i];
        if (layer->operation || !layer->count)
            continue;
        if (font_engine_measure_outline(layer->commands, layer->count, &l, &t, &r, &bottom) !=
            FONT_ENGINE_OK) {
            ok = 0;
            break;
        }
        if (!has_bounds || l < bounds[0])
            bounds[0] = l;
        if (!has_bounds || -t < bounds[1])
            bounds[1] = -t;
        if (!has_bounds || r > bounds[2])
            bounds[2] = r;
        if (!has_bounds || -bottom > bounds[3])
            bounds[3] = -bottom;
        has_bounds = 1;
    }
    release_layers(&measure);
    if (!has_bounds)
        memset(bounds, 0, 4u * sizeof(*bounds));
    return ok;
}

int fe_ot_svg_document_walk(SvgBuild *b, uint32_t index, const SvgTransform *parent,
                             OtSvgStyle inherited, uint32_t depth)
{
    const SvgXmlToken *t = &b->doc.nodes[index].token;
    char clip[256], id[256], units[96];
    uint32_t target, n;
    SvgTransform transform, viewport_transform;
    double child_width, child_height, clip_width, clip_height;
    int is_viewport, empty;
    int normalized = 0, previous_normalized;
    int found = fe_ot_svg_property(&b->doc, index, "clip-path", clip, sizeof(clip));
    if (!b->clipping && fe_svg_xml_name_equals(t->name, "clipPath"))
        return 1;
    if (b->measuring)
        return walk_body(b, index, parent, inherited, depth);
    if (found < 0)
        return 0;
    if (!found || strcmp(clip, "none") == 0)
        return walk_body(b, index, parent, inherited, depth);
    n = (uint32_t)strlen(clip);
    if (n < 7u || strncmp(clip, "url(#", 5u) != 0 || clip[n - 1u] != ')' || n - 6u >= sizeof(id))
        return 0;
    memcpy(id, clip + 5u, n - 6u);
    id[n - 6u] = 0;
    target = fe_ot_svg_find_id(&b->doc, id);
    if (target == 0xffffffffu || !fe_svg_xml_name_equals(b->doc.nodes[target].token.name, "clipPath") ||
        !fe_ot_svg_node_transform(t, &b->doc, parent,
                                   fe_svg_xml_name_equals(t->name, "svg") &&
                                       b->doc.nodes[index].parent != 0xffffffffu,
                                   1, &transform, &viewport_transform, &child_width, &child_height,
                                   &clip_width, &clip_height, &is_viewport, &empty))
        return 0;
    found = fe_ot_svg_attribute(&b->doc.nodes[target].token, "clipPathUnits", units, sizeof(units));
    if (found < 0 ||
        (found && strcmp(units, "userSpaceOnUse") != 0 && strcmp(units, "objectBoundingBox") != 0))
        return 0;
    if (found && strcmp(units, "objectBoundingBox") == 0) {
        double bounds[4];
        SvgTransform box;
        if (!object_bounds(b, index, inherited, bounds))
            return 0;
        if (bounds[2] <= bounds[0] || bounds[3] <= bounds[1])
            return walk_body(b, index, parent, inherited, depth);
        fe_svg_transform_identity(&box);
        box.v[0] = bounds[2] - bounds[0];
        box.v[3] = bounds[3] - bounds[1];
        box.v[4] = bounds[0];
        box.v[5] = bounds[1];
        if (!fe_svg_transform_multiply(&transform, &transform, &box))
            return 0;
        normalized = 1;
    }
    if (fe_ot_svg_add_layer(b, 3, 1.0) == 0 || !walk_body(b, index, parent, inherited, depth) ||
        fe_ot_svg_add_layer(b, 4, 1.0) == 0)
        return 0;
    {
        uint32_t ancestors[64], count = 0u, at = b->doc.nodes[target].parent;
        double ignored;
        while (at != 0xffffffffu) {
            if (at >= b->doc.count || count == 64u)
                return 0;
            ancestors[count++] = at;
            at = b->doc.nodes[at].parent;
        }
        strcpy(inherited.fill, "black");
        strcpy(inherited.stroke, "none");
        inherited.color = b->doc.foreground;
        inherited.fill_opacity = inherited.stroke_opacity = inherited.stroke_width = inherited.opacity = 1.0;
        inherited.miter_limit = 4.0;
        inherited.dash_count = inherited.line_cap = inherited.line_join = 0u;
        inherited.even_odd = inherited.clip_even_odd = 0;
        inherited.dash_offset = 0.0;
        inherited.dash_offset_percent = 0u;
        inherited.visible = inherited.paint_visible = 1;
        while (count != 0u) {
            at = ancestors[--count];
            if (!fe_ot_svg_style_read(at, &inherited, &ignored, &b->doc))
                return 0;
            /* display on the definition's ancestors does not hide a referenced
             * clipPath. */
            inherited.visible = 1;
        }
    }
    previous_normalized = b->normalized;
    if (normalized)
        b->normalized = 1;
    ++b->clipping;
    if (!fe_ot_svg_document_walk(b, target, &transform, inherited, depth + 1u))
        return 0;
    --b->clipping;
    b->normalized = previous_normalized;
    return fe_ot_svg_add_layer(b, 5, 1.0) != 0;
}

/* SVG 1.1 paints the d attribute with the text's style, then paints the
   cloned glyph children with the font and glyph presentation properties. */
int fe_ot_svg_font_build(SvgBuild *b, uint32_t font_node, uint32_t glyph_node, const SvgTransform *root,
                          OtSvgStyle style)
{
    static const unsigned char path_name[] = "path", group_name[] = "g";
    SvgXmlToken *glyph = &b->doc.nodes[glyph_node].token;
    SvgXmlSlice original_name = glyph->name;
    const SvgXmlAttribute *d = fe_svg_xml_attribute(glyph, "d");
    double opacity;
    int ok;
    if (d != 0) {
        SvgXmlToken path;
        memset(&path, 0, sizeof(path));
        path.name.bytes = path_name;
        path.name.length = 4u;
        path.attributes[0] = *d;
        path.attribute_count = 1u;
        if (!fe_ot_svg_add_shape(b, &path, root, &style, 1.0, 0))
            return 0;
    }
    if (!fe_ot_svg_style_read(font_node, &style, &opacity, &b->doc))
        return 0;
    if (!style.visible || opacity == 0.0)
        return 1;
    if (opacity != 1.0 && !fe_ot_svg_add_layer(b, 1, opacity))
        return 0;
    glyph->name.bytes = group_name;
    glyph->name.length = 1u;
    ok = fe_ot_svg_document_walk(b, glyph_node, root, style, 0u);
    glyph->name = original_name;
    return ok && (opacity == 1.0 || fe_ot_svg_add_layer(b, 2, 1.0) != 0);
}

static void release_build(SvgBuild *b)
{
    release_layers(b);
    fe_ot_svg_release_document(&b->doc);
}

int fe_ot_svg_bounds(const SvgBuild *b, double bounds[4])
{
    uint32_t i, clip_depth = 0u;
    double left = 1.0e30, top = 1.0e30, right = -1.0e30, bottom = -1.0e30;
    for (i = 0u; i < b->count; ++i) {
        double l, t, r, bot;
        if (b->layers[i].operation == 4) {
            ++clip_depth;
            continue;
        }
        if (b->layers[i].operation == 5) {
            if (clip_depth)
                --clip_depth;
            continue;
        }
        if (clip_depth)
            continue;
        if (b->layers[i].operation)
            continue;
        if (font_engine_measure_outline(b->layers[i].commands, b->layers[i].count, &l, &t, &r, &bot) !=
            FONT_ENGINE_OK)
            return 0;
        if (b->layers[i].stroke_width > 0.0) {
            double radius = b->layers[i].stroke_width * 0.5 * b->layers[i].stroke_scale *
                            fmax(b->layers[i].miter_limit, 1.4142135623730951);
            l -= radius;
            r += radius;
            t += radius;
            bot -= radius;
        }
        if (l < left)
            left = l;
        if (-t < top)
            top = -t;
        if (r > right)
            right = r;
        if (-bot > bottom)
            bottom = -bot;
    }
    if (right < left) {
        bounds[0] = bounds[1] = bounds[2] = bounds[3] = 0.0;
    } else {
        bounds[0] = left;
        bounds[1] = top;
        bounds[2] = right;
        bounds[3] = bottom;
    }
    return 1;
}

FontEngineStatus fe_ot_svg_finish(SvgBuild *b, double units_per_em, double em_size,
                                      const FontEngineGlyphRenderOptions *options,
                                      FontEngineGlyphImageInfo *info, unsigned char *rgba,
                                      uint32_t capacity)
{
    uint32_t width, height, required;
    double scale, px = FONT_ENGINE_RENDER_SUBPIXEL_X(options),
                  py = FONT_ENGINE_RENDER_SUBPIXEL_Y(options);
    double bounds[4], left, top, right, bottom;
    FontEngineStatus status;
    if (!(units_per_em > 0.0 && em_size > 0.0 && px >= 0.0 && px < 1.0 && py >= 0.0 && py < 1.0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!fe_ot_svg_bounds(b, bounds))
        return FONT_ENGINE_INVALID_FONT;
    scale = em_size / units_per_em;
    left = bounds[0] * scale + px;
    top = bounds[1] * scale + py;
    right = bounds[2] * scale + px;
    bottom = bounds[3] * scale + py;
    left = floor(left);
    top = floor(top);
    right = ceil(right);
    bottom = ceil(bottom);
    if (!(left >= -1.0e9 && top >= -1.0e9 && right <= 1.0e9 && bottom <= 1.0e9 && right - left <= 32767.0 &&
          bottom - top <= 32767.0 && (right - left) * (bottom - top) * 4.0 <= 268435456.0))
        return FONT_ENGINE_INVALID_FONT;
    width = (uint32_t)(right - left);
    height = (uint32_t)(bottom - top);
    required = width * height * 4u;
    info->width = (int32_t)width;
    info->height = (int32_t)height;
    info->stride = (int32_t)(width * 4u);
    info->required_bytes = required;
    info->bearing_x = (int32_t)left;
    info->bearing_y = -(int32_t)top;
    info->pixel_format = (px != 0.0 || py != 0.0) ? FONT_ENGINE_PIXEL_RGBA8_COLOR_PHASED
                                                  : FONT_ENGINE_PIXEL_RGBA8_COLOR;
    status = FONT_ENGINE_OK;
    if (!required || (!rgba && !capacity))
        return status;
    if (capacity < required)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    memset(rgba, 0, required);
    status = fe_ot_svg_render_layers(b->layers, b->count, scale, px, py, (int)left, (int)top, width, height,
                                      rgba);
    return status;
}

FontEngineStatus fe_ot_svg_render(const unsigned char *bytes, uint32_t length, uint32_t glyph_id,
                                      const unsigned char *cpal, uint32_t cpal_length, double units_per_em,
                                      double em_size, const FontEngineGlyphRenderOptions *options,
                                      FontEngineGlyphImageInfo *info, unsigned char *rgba,
                                      uint32_t capacity)
{
    SvgBuild b;
    OtSvgStyle style;
    SvgTransform root;
    uint32_t selected;
    double px = FONT_ENGINE_RENDER_SUBPIXEL_X(options), py = FONT_ENGINE_RENDER_SUBPIXEL_Y(options);
    char id[32];
    FontEngineStatus status = FONT_ENGINE_INVALID_FONT;
    memset(&b, 0, sizeof(b));
    memset(&style, 0, sizeof(style));
    b.doc.cpal = cpal;
    b.doc.cpal_length = cpal_length;
    b.doc.palette = options == 0 || options->palette_index == 0xffffffffu ? 0u : options->palette_index;
    b.doc.foreground = options == 0 ? 255u : options->foreground_rgba;
    if (!(units_per_em > 0.0 && em_size > 0.0 && px >= 0.0 && px < 1.0 && py >= 0.0 && py < 1.0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!fe_ot_svg_read_document(bytes, length, &b.doc))
        goto done;
    sprintf(id, "glyph%u", (unsigned int)glyph_id);
    selected = fe_ot_svg_find_id(&b.doc, id);
    if (selected == 0xffffffffu || !fe_ot_svg_viewport(&b.doc.nodes[0].token, units_per_em, &root, &b.doc))
        goto done;
    strcpy(style.fill, "black");
    strcpy(style.stroke, "none");
    style.color = options == 0 ? 255u : options->foreground_rgba;
    style.fill_opacity = style.stroke_opacity = style.stroke_width = style.opacity = 1.0;
    style.miter_limit = 4.0;
    style.visible = style.paint_visible = 1;
    if (selected == 0u) {
        if (!fe_ot_svg_document_walk(&b, 0u, &root, style, 0u))
            goto done;
    } else {
        double opacity;
        if (!fe_ot_svg_style_read(0u, &style, &opacity, &b.doc))
            goto done;
        if (opacity != 1.0 && fe_ot_svg_add_layer(&b, 1, opacity) == 0)
            goto done;
        if (!fe_ot_svg_document_walk(&b, selected, &root, style, 0u))
            goto done;
        if (opacity != 1.0 && fe_ot_svg_add_layer(&b, 2, 1.0) == 0)
            goto done;
    }
    status = fe_ot_svg_finish(&b, units_per_em, em_size, options, info, rgba, capacity);
done:
    release_build(&b);
    return status;
}
