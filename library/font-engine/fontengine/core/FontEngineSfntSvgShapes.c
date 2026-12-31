#include "fontengine/core/FontEngineSfntSvgBuild.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

OtSvgLayer *fe_ot_svg_add_layer(SvgBuild *b, int operation, double opacity)
{
    OtSvgLayer *layer;
    if (b->count >= FE_SVG_LAYER_LIMIT)
        return 0;
    if (b->count == b->capacity) {
        OtSvgLayer *grown;
        b->capacity = b->capacity == 0u ? 32u : b->capacity * 2u;
        grown = (OtSvgLayer *)realloc(b->layers, (size_t)b->capacity * sizeof(*grown));
        if (grown == 0)
            return 0;
        b->layers = grown;
    }
    layer = &b->layers[b->count++];
    memset(layer, 0, sizeof(*layer));
    layer->operation = operation;
    layer->opacity = opacity;
    return layer;
}

int fe_ot_svg_add_shape(SvgBuild *b, const SvgXmlToken *t, const SvgTransform *transform,
                         const OtSvgStyle *style, double opacity, int clipping)
{
    FontEngineSvgPathCommand *path = 0;
    OtSvgLayer *layer, *stroke = 0;
    uint32_t count = 0u, capacity = 0u, total = 0u, i;
    double bounds[4];
    int ok = 0;
    int fill_enabled = clipping || (strcmp(style->fill, "none") != 0 && opacity * style->fill_opacity > 0.0);
    int stroke_enabled = !clipping && strcmp(style->stroke, "none") != 0 &&
                         opacity * style->stroke_opacity > 0.0 && style->stroke_width > 0.0;
    if (!fill_enabled && !stroke_enabled)
        return 1;
    if (fe_svg_xml_name_equals(t->name, "path")) {
        const SvgXmlAttribute *d = fe_svg_xml_attribute(t, "d");
        unsigned char *text;
        uint32_t length;
        if (d == 0)
            return 1;
        text = fe_svg_xml_decode(d->value.bytes, d->value.length, &length);
        if (text == 0)
            return 0;
        ok = fe_svg_font_parse_path(text, length, &path, &count, &capacity, SVG_FONT_MAX_PATH_COMMANDS);
        free(text);
    } else {
        SvgTransform identity;
        fe_svg_transform_identity(&identity);
        ok = fe_svg_font_append_shape_viewport(t, &path, &count, &capacity, &total, &identity,
                                                b->normalized ? 1.0 : b->doc.viewport_width,
                                                b->normalized ? 1.0 : b->doc.viewport_height);
    }
    if (!ok || count > SVG_FONT_MAX_PATH_COMMANDS - b->command_count) {
        free(path);
        return 0;
    }
    if (count == 0u) {
        free(path);
        return 1;
    }
    b->command_count += count;
    layer = fe_ot_svg_add_layer(b, 0, clipping ? 1.0 : opacity * style->fill_opacity);
    if (layer == 0) {
        free(path);
        return 0;
    }
    layer->commands = (FontEngineOutlineCommand *)calloc(count, sizeof(*layer->commands));
    if (layer->commands == 0) {
        free(path);
        return 0;
    }
    layer->count = count;
    layer->even_odd = clipping ? style->clip_even_odd : style->even_odd;
    for (i = 0u; i < count; ++i) {
        FontEngineOutlineCommand *c = &layer->commands[i];
        const FontEngineSvgPathCommand *s = &path[i];
        c->opcode = (FontEngineOutlineOpcode)s->type;
        if (s->type == FONT_ENGINE_SVG_PATH_QUADRATIC || s->type == FONT_ENGINE_SVG_PATH_CUBIC) {
            c->x1 = s->control1_x;
            c->y1 = s->control1_y;
            c->x2 = s->type == FONT_ENGINE_SVG_PATH_CUBIC ? s->control2_x : s->end_x;
            c->y2 = s->type == FONT_ENGINE_SVG_PATH_CUBIC ? s->control2_y : s->end_y;
            if (s->type == FONT_ENGINE_SVG_PATH_CUBIC) {
                c->x3 = s->end_x;
                c->y3 = s->end_y;
            }
        } else {
            c->x1 = s->end_x;
            c->y1 = s->end_y;
        }
    }
    free(path);
    /* Bounds in local SVG space determine objectBoundingBox gradient coordinates. */
    {
        double l, top, r, bottom;
        if (font_engine_measure_outline(layer->commands, count, &l, &top, &r, &bottom) !=
            FONT_ENGINE_OK)
            return 0;
        bounds[0] = l;
        bounds[1] = bottom;
        bounds[2] = r;
        bounds[3] = top;
    }
    if (fill_enabled && !fe_ot_svg_paint_parse(&b->doc, clipping ? "black" : style->fill, style->color,
                                                bounds, transform, &layer->paint))
        return 0;
    if (stroke_enabled) {
        uint32_t layer_index = b->count - 1u;
        double sx = sqrt(transform->v[0] * transform->v[0] + transform->v[2] * transform->v[2]);
        double sy = sqrt(transform->v[1] * transform->v[1] + transform->v[3] * transform->v[3]);
        stroke = fe_ot_svg_add_layer(b, 0, opacity * style->stroke_opacity);
        if (!stroke)
            return 0;
        layer = &b->layers[layer_index];
        stroke->commands = (FontEngineOutlineCommand *)malloc((size_t)count * sizeof(*stroke->commands));
        if (!stroke->commands)
            return 0;
        stroke->stroke_commands =
            (FontEngineOutlineCommand *)malloc((size_t)count * sizeof(*stroke->commands));
        if (!stroke->stroke_commands)
            return 0;
        memcpy(stroke->stroke_commands, layer->commands, (size_t)count * sizeof(*stroke->commands));
        stroke->count = count;
        stroke->stroke_width = style->stroke_width;
        stroke->stroke_scale = sqrt(sx * sx + sy * sy);
        stroke->stroke_transform[0] = transform->v[0];
        stroke->stroke_transform[1] = -transform->v[1];
        stroke->stroke_transform[2] = transform->v[2];
        stroke->stroke_transform[3] = -transform->v[3];
        stroke->stroke_transform[4] = transform->v[4];
        stroke->stroke_transform[5] = -transform->v[5];
        stroke->line_cap = style->line_cap;
        stroke->line_join = style->line_join;
        stroke->miter_limit = style->miter_limit;
        stroke->dash_count = style->dash_count;
        stroke->dash_offset = style->dash_offset;
        memcpy(stroke->dash, style->dash, sizeof(stroke->dash));
        memcpy(stroke->dash_percent, style->dash_percent, sizeof(stroke->dash_percent));
        stroke->dash_offset_percent = style->dash_offset_percent;
        stroke->path_length = -1.0;
        {
            char text[96];
            int found = fe_ot_svg_attribute(t, "pathLength", text, sizeof(text));
            double length;
            if (found < 0)
                return 0;
            if (found && fe_ot_svg_number(text, &length) && length >= 0.0)
                stroke->path_length = length;
        }
        if (!fe_ot_svg_paint_parse(&b->doc, style->stroke, style->color, bounds, transform, &stroke->paint))
            return 0;
    }
    /* Rasterizer uses a y-up coordinate system; paint stays in SVG space. */
    {
        SvgTransform m = *transform;
        for (i = 0u; i < count; ++i) {
            FontEngineOutlineCommand *c = &layer->commands[i];
            double *xs[3], *ys[3];
            unsigned int j, points = c->opcode == FONT_ENGINE_OUTLINE_CUBIC       ? 3u
                                     : c->opcode == FONT_ENGINE_OUTLINE_QUADRATIC ? 2u
                                     : c->opcode == FONT_ENGINE_OUTLINE_CLOSE     ? 0u
                                                                                      : 1u;
            xs[0] = &c->x1;
            xs[1] = &c->x2;
            xs[2] = &c->x3;
            ys[0] = &c->y1;
            ys[1] = &c->y2;
            ys[2] = &c->y3;
            for (j = 0u; j < points; ++j) {
                double x = *xs[j], y = *ys[j];
                *xs[j] = m.v[0] * x + m.v[2] * y + m.v[4];
                *ys[j] = -(m.v[1] * x + m.v[3] * y + m.v[5]);
                if (!(fabs(*xs[j]) <= 1.0e12 && fabs(*ys[j]) <= 1.0e12))
                    return 0;
            }
        }
    }
    if (stroke != 0)
        memcpy(stroke->commands, layer->commands, (size_t)count * sizeof(*stroke->commands));
    if (!fill_enabled) {
        free(layer->commands);
        *layer = *stroke;
        memset(stroke, 0, sizeof(*stroke));
        --b->count;
    }
    return 1;
}
