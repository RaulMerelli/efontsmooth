#ifndef FONT_ENGINE_RASTERIZE_H
#define FONT_ENGINE_RASTERIZE_H

#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_rasterize_outline_commands(
    const FontEngineOutlineCommand *commands, uint32_t command_count, double device_scale,
    int origin_x, int origin_y, unsigned char *coverage, int width, int height,
    int stride, uint32_t option_flags);
FontEngineStatus font_engine_rasterize_outline_commands_phase(
    const FontEngineOutlineCommand *commands, uint32_t command_count, double device_scale,
    int origin_x, int origin_y, double subpixel_x, double subpixel_y, unsigned char *coverage,
    int width, int height, int stride, uint32_t option_flags);
FontEngineStatus font_engine_rasterize_clipped_commands(
    const FontEngineOutlineCommand *commands, const uint32_t *ends, const uint32_t *even_odd,
    uint32_t group_count, double device_scale, int origin_x, int origin_y, double subpixel_x,
    double subpixel_y, unsigned char *coverage, int width, int height, int stride, uint32_t flags);
FontEngineStatus font_engine_rasterize_glyph(
    FontEngine *engine, const FontEngineFont *font, uint64_t face_identity,
    uint32_t glyph_id, double device_scale, double subpixel_x, double subpixel_y,
    const FontEngineGlyphRenderOptions *options, unsigned char *coverage,
    int width, int height, int stride, int *out_origin_x, int *out_origin_y);

#endif
