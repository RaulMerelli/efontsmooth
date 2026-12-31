#ifndef FONT_ENGINE_TYPE3_COLOR_H
#define FONT_ENGINE_TYPE3_COLOR_H

#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_type3_render(
    FontEngine *engine, const FontEngineFont *font, uint64_t face_identity, uint32_t glyph_id,
    double device_scale, double subpixel_x, double subpixel_y, int origin_x, int origin_y,
    unsigned char *coverage, int width, int height, int stride, uint32_t flags,
    unsigned char *rgba, uint32_t foreground);
FontEngineStatus font_engine_type3_color_image(
    FontEngine *engine, const FontEngineFont *font, uint64_t face_identity, uint32_t glyph_id,
    const FontEngineGlyphRenderOptions *options, FontEngineGlyphImageInfo *info,
    unsigned char *rgba, uint32_t capacity);

#endif
