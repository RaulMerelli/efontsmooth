#ifndef FONT_ENGINE_SFNT_SVG_H
#define FONT_ENGINE_SFNT_SVG_H

#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineShpDash.h"
#include "fontengine/core/FontEngineSvgCss.h"
#include "fontengine/reader/FontEngineImage.h"
#include "fontengine/reader/SvgFontReaderInternal.h"

#define FE_SVG_DOCUMENT_LIMIT (16u * 1024u * 1024u)
#define FE_SVG_NODE_LIMIT 16384u
#define FE_SVG_LAYER_LIMIT 16384u

typedef struct OtSvgStyle {
    char fill[256];
    char stroke[256];
    uint32_t color;
    double fill_opacity, stroke_opacity, stroke_width, miter_limit, opacity;
    double dash[FE_SVG_DASH_LIMIT], dash_offset;
    unsigned char dash_percent[FE_SVG_DASH_LIMIT], dash_offset_percent;
    uint32_t dash_count;
    uint32_t line_cap, line_join;
    int even_odd, visible, paint_visible, clip_even_odd;
} OtSvgStyle;

typedef struct OtSvgNode {
    SvgXmlToken token;
    uint32_t end, parent, previous, text_start, text_end;
    SvgCssValue *css;
} OtSvgNode;

typedef struct OtSvgDocument {
    OtSvgNode *nodes;
    uint32_t count;
    const unsigned char *cpal;
    uint32_t cpal_length, palette, foreground;
    double viewport_width, viewport_height;
} OtSvgDocument;

typedef struct OtSvgStop {
    double offset;
    double linear[3];
    uint32_t color;
} OtSvgStop;

typedef struct OtSvgPaint {
    uint32_t color;
    int gradient;
    int spread;
    int linear_rgb;
    double inverse[6];
    double x1, y1, x2, y2, radius, fx, fy;
    OtSvgStop *stops;
    uint32_t stop_count;
} OtSvgPaint;

typedef struct OtSvgLayer {
    FontEngineOutlineCommand *commands;
    FontEngineOutlineCommand *stroke_commands;
    uint32_t count;
    OtSvgPaint paint;
    double opacity;
    double stroke_width, miter_limit;
    double dash[FE_SVG_DASH_LIMIT], dash_offset, path_length;
    unsigned char dash_percent[FE_SVG_DASH_LIMIT], dash_offset_percent;
    uint32_t dash_count;
    double stroke_transform[6], stroke_scale;
    uint32_t line_cap, line_join;
    FontEngineImage image;
    double image_inverse[6];
    int even_odd;
    int operation; /* shape, begin/end opacity group, begin clip, begin mask, end
                      clip */
} OtSvgLayer;

int fe_ot_svg_read_document(const unsigned char *bytes, uint32_t size, OtSvgDocument *document);
int fe_ot_svg_style_read(uint32_t node, OtSvgStyle *style, double *opacity,
                          const OtSvgDocument *document);
void fe_ot_svg_release_document(OtSvgDocument *document);
int fe_ot_svg_stroke_style(uint32_t node, OtSvgStyle *style, const OtSvgDocument *document);
int fe_ot_svg_stroke_length(const char *text, const OtSvgDocument *document, double *value);
int fe_ot_svg_length(const char *text, double extent, double *value);
int fe_ot_svg_viewport(const SvgXmlToken *root, double upem, SvgTransform *transform,
                        OtSvgDocument *document);
int fe_ot_svg_node_transform(const SvgXmlToken *token, const OtSvgDocument *document,
                              const SvgTransform *parent, int nested_viewport, int apply_transform,
                              SvgTransform *transform, SvgTransform *viewport_transform,
                              double *child_width, double *child_height, double *clip_width,
                              double *clip_height, int *is_viewport, int *empty);
int fe_ot_svg_viewport_clip(const OtSvgDocument *document, uint32_t node, int *clip);
int fe_ot_svg_attribute(const SvgXmlToken *token, const char *name, char *out, uint32_t capacity);
int fe_ot_svg_property(const OtSvgDocument *document, uint32_t node, const char *name, char *out,
                        uint32_t capacity);
int fe_ot_svg_inherited_property(const OtSvgDocument *document, uint32_t index, const char *name,
                                  char *out, uint32_t capacity);
int fe_ot_svg_number(const char *text, double *value);
uint32_t fe_ot_svg_find_id(const OtSvgDocument *document, const char *id);
int fe_ot_svg_paint_parse(const OtSvgDocument *document, const char *value, uint32_t foreground,
                           const double bounds[4], const SvgTransform *transform, OtSvgPaint *paint);
int fe_ot_svg_color(const char *text, uint32_t current, uint32_t *color);
int fe_ot_svg_resolve_color(const OtSvgDocument *document, const char *text, uint32_t current,
                             uint32_t *color);
int fe_ot_svg_add_image(const SvgXmlToken *token, const SvgTransform *transform,
                         const OtSvgDocument *document, OtSvgLayer *layer);
void fe_ot_svg_image_sample(const OtSvgLayer *layer, double x, double y, unsigned char rgba[4]);
void fe_ot_svg_paint_sample(const OtSvgPaint *paint, double x, double y, unsigned char rgba[4]);
FontEngineStatus fe_ot_svg_stroke(const OtSvgLayer *layer, double scale, double px, double py,
                                      int left, int top, unsigned char *mask, int width, int height);
FontEngineStatus fe_ot_svg_render_layers(const OtSvgLayer *layers, uint32_t count, double scale,
                                             double px, double py, int left, int top, uint32_t width,
                                             uint32_t height, unsigned char *rgba);
FontEngineStatus fe_ot_svg_render(const unsigned char *bytes, uint32_t length, uint32_t glyph_id,
                                      const unsigned char *cpal, uint32_t cpal_length, double units_per_em,
                                      double em_size, const FontEngineGlyphRenderOptions *options,
                                      FontEngineGlyphImageInfo *info, unsigned char *rgba,
                                      uint32_t capacity);
FontEngineStatus font_engine_sfnt_svg_glyph_image(const FontEngineFont *font, uint32_t glyph_id,
                                                         const FontEngineGlyphRenderOptions *options,
                                                         FontEngineGlyphImageInfo *info,
                                                         unsigned char *rgba, uint32_t capacity);
#endif
