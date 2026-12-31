#include "fontengine/core/FontEngineSfntSvgBuild.h"
#include "fontengine/reader/SvgFontReaderInternal.h"
#include "fontengine/abi/FontEngineSvgMetricsAbi.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct SvgFontPaintDocument {
    OtSvgDocument doc;
    unsigned char *owned_xml;
    uint32_t *glyph_nodes;
    uint32_t font_node;
} SvgFontPaintDocument;

void font_engine_svg_paint_release(FontEngineFont *font)
{
    SvgFontPaintDocument *paint = font->svg_paint_document;
    if (paint == 0)
        return;
    fe_ot_svg_release_document(&paint->doc);
    free(paint->owned_xml);
    free(paint->glyph_nodes);
    free(paint);
    font->svg_paint_document = 0;
}

static FontEngineStatus open_paint_document(FontEngineFont *font)
{
    SvgFontPaintDocument *paint;
    const unsigned char *xml;
    uint32_t size, i, face = 0u, glyph = 1u;
    int encoding;
    if (font->svg_paint_document != 0)
        return FONT_ENGINE_OK;
    paint = (SvgFontPaintDocument *)calloc(1u, sizeof(*paint));
    if (paint == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    font->svg_paint_document = paint;
    encoding = fe_svg_xml_utf8(font->source_bytes, font->source_byte_count, &xml, &size, &paint->owned_xml);
    if (encoding <= 0 || size > FE_SVG_DOCUMENT_LIMIT || !fe_ot_svg_read_document(xml, size, &paint->doc))
        goto invalid;
    paint->font_node = 0xffffffffu;
    for (i = 1u; i < paint->doc.count; ++i) {
        OtSvgNode *node = &paint->doc.nodes[i];
        if (fe_svg_xml_name_equals(node->token.name, "font")) {
            uint32_t parent = node->parent;
            while (parent != 0xffffffffu && parent < paint->doc.count &&
                   !fe_svg_xml_name_equals(paint->doc.nodes[parent].token.name, "font"))
                parent = paint->doc.nodes[parent].parent;
            if (parent == 0xffffffffu && face++ == font->face_index) {
                paint->font_node = i;
                break;
            }
        }
    }
    if (paint->font_node == 0xffffffffu)
        goto invalid;
    if (font->face_info.glyph_count > SVG_FONT_MAX_GLYPHS)
        goto invalid;
    paint->glyph_nodes = (uint32_t *)malloc(((size_t)font->face_info.glyph_count + 1u) * sizeof(uint32_t));
    if (paint->glyph_nodes == 0) {
        font_engine_svg_paint_release(font);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    for (i = 0u; i <= font->face_info.glyph_count; ++i)
        paint->glyph_nodes[i] = 0xffffffffu;
    for (i = paint->font_node + 1u; i < paint->doc.nodes[paint->font_node].end; ++i) {
        OtSvgNode *node = &paint->doc.nodes[i];
        if (node->parent != paint->font_node)
            continue;
        if (fe_svg_xml_name_equals(node->token.name, "missing-glyph"))
            paint->glyph_nodes[0] = i;
        else if (fe_svg_xml_name_equals(node->token.name, "glyph")) {
            if (glyph > font->face_info.glyph_count)
                goto invalid;
            paint->glyph_nodes[glyph++] = i;
        }
    }
    if (glyph != font->face_info.glyph_count + 1u)
        goto invalid;
    return FONT_ENGINE_OK;
invalid:
    font_engine_svg_paint_release(font);
    return FONT_ENGINE_INVALID_FONT;
}

static void release_layers(SvgBuild *build)
{
    uint32_t i;
    for (i = 0u; i < build->count; ++i) {
        free(build->layers[i].commands);
        free(build->layers[i].stroke_commands);
        free(build->layers[i].paint.stops);
        font_engine_image_release(&build->layers[i].image);
    }
    free(build->layers);
}

static FontEngineStatus build_glyph(FontEngineFont *font, uint32_t glyph_id,
                                       const FontEngineGlyphRenderOptions *options, SvgBuild *build)
{
    const FontEngineSvgMetricsAbi *metrics;
    SvgFontPaintDocument *paint;
    FontEngineStatus status;
    OtSvgStyle style;
    SvgTransform root;
    double x, y, advance, vx, vy;
    if (glyph_id > font->face_info.glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    if (!fe_svg_font_has_graphics(font->svg_font_view, glyph_id))
        return FONT_ENGINE_NOT_FOUND;
    status = open_paint_document(font);
    if (status != FONT_ENGINE_OK)
        return status;
    paint = font->svg_paint_document;
    if (paint->glyph_nodes[glyph_id] == 0xffffffffu)
        return FONT_ENGINE_INVALID_FONT;
    metrics = font_engine_svg_metrics_get_abi(FONT_ENGINE_SVG_METRICS_ABI_VERSION);
    if (metrics == 0 || metrics->metrics(font->svg_font_view, glyph_id ? glyph_id - 1u : 0xffffffffu, &x, &y,
                                         &advance, &vx, &vy) != FONT_ENGINE_OK)
        return FONT_ENGINE_INVALID_FONT;
    memset(build, 0, sizeof(*build));
    memset(&style, 0, sizeof(style));
    build->doc = paint->doc;
    build->doc.foreground = options ? options->foreground_rgba : 255u;
    build->doc.viewport_width = build->doc.viewport_height = font->face_info.units_per_em;
    build->doc.palette = options && options->palette_index != 0xffffffffu ? options->palette_index : 0u;
    strcpy(style.fill, "currentColor");
    strcpy(style.stroke, "none");
    style.color = build->doc.foreground;
    style.fill_opacity = style.stroke_opacity = style.stroke_width = style.opacity = 1.0;
    style.miter_limit = 4.0;
    style.visible = style.paint_visible = 1;
    fe_svg_transform_identity(&root);
    /* Font coordinates are y-up, whereas the SVG paint walker is y-down. */
    root.v[3] = -1.0;
    root.v[4] = -x;
    root.v[5] = y;
    return fe_ot_svg_font_build(build, paint->font_node, paint->glyph_nodes[glyph_id], &root, style)
               ? FONT_ENGINE_OK
               : FONT_ENGINE_INVALID_FONT;
}

FontEngineStatus font_engine_svg_glyph_image(FontEngineFont *font, uint32_t glyph_id,
                                                    const FontEngineGlyphRenderOptions *options,
                                                    FontEngineGlyphImageInfo *info, unsigned char *rgba,
                                                    uint32_t capacity)
{
    SvgBuild build;
    FontEngineStatus status;
    memset(&build, 0, sizeof(build));
    status = build_glyph(font, glyph_id, options, &build);
    if (status == FONT_ENGINE_OK)
        status = fe_ot_svg_finish(&build, font->face_info.units_per_em, font->em_size, options, info, rgba,
                                   capacity);
    release_layers(&build);
    return status;
}

FontEngineStatus font_engine_svg_glyph_bounds(FontEngineFont *font, uint32_t glyph_id, double *left,
                                                     double *top, double *right, double *bottom)
{
    SvgBuild build;
    FontEngineStatus status;
    double bounds[4], scale;
    memset(&build, 0, sizeof(build));
    status = build_glyph(font, glyph_id, 0, &build);
    if (status == FONT_ENGINE_OK) {
        if (!fe_ot_svg_bounds(&build, bounds))
            status = FONT_ENGINE_INVALID_FONT;
        else {
            scale = font->em_size / font->face_info.units_per_em;
            *left = bounds[0] * scale;
            *top = -bounds[1] * scale;
            *right = bounds[2] * scale;
            *bottom = -bounds[3] * scale;
        }
    }
    release_layers(&build);
    return status;
}

/* The coverage API uses the alpha of the fully composited glyph. */
FontEngineStatus font_engine_svg_rasterize(FontEngineFont *font, uint32_t glyph_id,
                                                  double device_scale, double subpixel_x, double subpixel_y,
                                                  const FontEngineGlyphRenderOptions *options,
                                                  unsigned char *coverage, int width, int height, int stride,
                                                  int *origin_x, int *origin_y)
{
    SvgBuild build;
    FontEngineGlyphRenderOptions render;
    FontEngineGlyphImageInfo info;
    FontEngineStatus status;
    unsigned char *pixels = 0;
    double ix = floor(subpixel_x), iy = floor(subpixel_y), ox, oy;
    int x, y;
    memset(&build, 0, sizeof(build));
    status = build_glyph(font, glyph_id, 0, &build);
    if (status != FONT_ENGINE_OK) {
        release_layers(&build);
        return status;
    }
    memset(&render, 0, sizeof(render));
    render.struct_size = sizeof(render);
    render.version = FONT_ENGINE_ABI_VERSION;
    render.foreground_rgba = 0xffffffffu;
    render.subpixel_x = subpixel_x - ix;
    render.subpixel_y = subpixel_y - iy;
    memset(&info, 0, sizeof(info));
    info.struct_size = sizeof(info);
    info.version = FONT_ENGINE_ABI_VERSION;
    status = fe_ot_svg_finish(&build, font->face_info.units_per_em, font->em_size * device_scale, &render,
                               &info, 0, 0u);
    if (status != FONT_ENGINE_OK)
        goto done;
    ox = info.bearing_x + ix;
    oy = -info.bearing_y + iy;
    if (!(ox >= -2147483648.0 && ox <= 2147483647.0 && oy >= -2147483648.0 && oy <= 2147483647.0)) {
        status = FONT_ENGINE_INVALID_ARGUMENT;
        goto done;
    }
    *origin_x = (int)ox;
    *origin_y = (int)oy;
    if (width && height)
        for (y = 0; y < height; ++y)
            memset(coverage + (size_t)y * stride, 0, (size_t)width);
    if (!width || !height || !info.required_bytes)
        goto done;
    pixels = (unsigned char *)malloc(info.required_bytes);
    if (!pixels) {
        status = FONT_ENGINE_OUT_OF_MEMORY;
        goto done;
    }
    status = fe_ot_svg_finish(&build, font->face_info.units_per_em, font->em_size * device_scale, &render,
                               &info, pixels, info.required_bytes);
    if (status != FONT_ENGINE_OK)
        goto done;
    for (y = 0; y < height && y < info.height; ++y) {
        const unsigned char *src = pixels + (size_t)y * info.stride;
        unsigned char *dst = coverage + (size_t)y * stride;
        for (x = 0; x < width && x < info.width; ++x) {
            unsigned char alpha = src[x * 4 + 3];
            if (options &&
                (options->flags & (FONT_ENGINE_RENDER_MONOCHROME | FONT_ENGINE_RENDER_NO_ANTIALIAS)))
                alpha = alpha >= 128u ? 255u : 0u;
            dst[x] = alpha;
        }
    }
done:
    free(pixels);
    release_layers(&build);
    return status;
}
