#ifndef FONT_ENGINE_SFNT_SVG_BUILD_H
#define FONT_ENGINE_SFNT_SVG_BUILD_H

#include "fontengine/core/FontEngineSfntSvg.h"

typedef struct SvgBuild {
    OtSvgDocument doc;
    OtSvgLayer *layers;
    uint32_t count, capacity, visits, command_count, image_bytes;
    int clipping, measuring, normalized;
    uint32_t active[64];
} SvgBuild;

int fe_ot_svg_font_build(SvgBuild *build, uint32_t font_node, uint32_t glyph_node,
                          const SvgTransform *root, OtSvgStyle style);
void font_engine_svg_paint_release(FontEngineFont *font);
FontEngineStatus font_engine_svg_glyph_image(FontEngineFont *font, uint32_t glyph_id,
                                                    const FontEngineGlyphRenderOptions *options,
                                                    FontEngineGlyphImageInfo *info, unsigned char *rgba,
                                                    uint32_t capacity);
FontEngineStatus font_engine_svg_rasterize(FontEngineFont *font, uint32_t glyph_id,
                                                  double device_scale, double subpixel_x, double subpixel_y,
                                                  const FontEngineGlyphRenderOptions *options,
                                                  unsigned char *coverage, int width, int height, int stride,
                                                  int *origin_x, int *origin_y);
int fe_ot_svg_bounds(const SvgBuild *build, double bounds[4]);
FontEngineStatus font_engine_svg_glyph_bounds(FontEngineFont *font, uint32_t glyph_id, double *left,
                                                     double *top, double *right, double *bottom);
FontEngineStatus fe_ot_svg_finish(SvgBuild *build, double units_per_em, double em_size,
                                      const FontEngineGlyphRenderOptions *options,
                                      FontEngineGlyphImageInfo *info, unsigned char *rgba,
                                      uint32_t capacity);
OtSvgLayer *fe_ot_svg_add_layer(SvgBuild *build, int operation, double opacity);
int fe_ot_svg_add_viewport_clip(SvgBuild *build, const SvgTransform *transform, double width,
                                 double height, const OtSvgStyle *style);
int fe_ot_svg_add_shape(SvgBuild *build, const SvgXmlToken *token, const SvgTransform *transform,
                         const OtSvgStyle *style, double opacity, int clipping);
int fe_ot_svg_document_walk(SvgBuild *build, uint32_t index, const SvgTransform *parent,
                             OtSvgStyle inherited, uint32_t depth);
int fe_ot_svg_nested_viewport(SvgBuild *build, uint32_t index, const SvgTransform *parent,
                               OtSvgStyle inherited, uint32_t depth, double opacity);
#endif
