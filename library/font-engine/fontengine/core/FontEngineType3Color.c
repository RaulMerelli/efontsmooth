#include "fontengine/core/FontEngineType3Color.h"

#include <math.h>
#include <string.h>

FontEngineStatus font_engine_type3_color_image(
    FontEngine *engine, const FontEngineFont *font, uint64_t face_identity, uint32_t glyph_id,
    const FontEngineGlyphRenderOptions *options, FontEngineGlyphImageInfo *info,
    unsigned char *rgba, uint32_t capacity)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineType3GlyphInfo glyph;
    FontEngineStatus status;
    double left, top, right, bottom, px, py, ox, oy, w, h;
    uint64_t bytes;
    uint32_t foreground = options ? options->foreground_rgba : 0x000000ffu;
    if (!reader || !reader->type3.glyph) return FONT_ENGINE_UNSUPPORTED;
    memset(&glyph, 0, sizeof(glyph));
    glyph.struct_size = (uint32_t)sizeof(glyph);
    glyph.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->type3.glyph(font->type3_view, glyph_id, &glyph);
    if (status != FONT_ENGINE_OK) return status;
    if (!glyph.has_color) return FONT_ENGINE_NOT_FOUND;
    if (glyph.text_run_count) return FONT_ENGINE_UNSUPPORTED;
    px = FONT_ENGINE_RENDER_SUBPIXEL_X(options);
    py = FONT_ENGINE_RENDER_SUBPIXEL_Y(options);
    if (!(px >= 0.0 && px < 1.0 && py >= 0.0 && py < 1.0)) return FONT_ENGINE_INVALID_ARGUMENT;
    status = font_engine_type3_bounds(engine, font, face_identity, glyph_id, &left, &top, &right, &bottom);
    if (status != FONT_ENGINE_OK) return status;
    ox = floor(left + px); oy = floor(-top + py);
    w = ceil(right + px) - ox; h = ceil(-bottom + py) - oy;
    if (!(ox >= -2147483648.0 && ox <= 2147483647.0 && oy >= -2147483647.0 && oy <= 2147483647.0 &&
          w >= 0.0 && w <= 32767.0 && h >= 0.0 && h <= 32767.0)) return FONT_ENGINE_INVALID_FONT;
    bytes = (uint64_t)(uint32_t)w * (uint32_t)h * 4u;
    if (bytes > 268435456u) return FONT_ENGINE_INVALID_FONT;
    info->width = (int32_t)w; info->height = (int32_t)h; info->stride = (int32_t)w * 4;
    info->bearing_x = (int32_t)ox; info->bearing_y = -(int32_t)oy;
    info->required_bytes = (uint32_t)bytes;
    info->pixel_format = px || py ? FONT_ENGINE_PIXEL_RGBA8_COLOR_PHASED : FONT_ENGINE_PIXEL_RGBA8_COLOR;
    if (!rgba && !capacity) return FONT_ENGINE_OK;
    if (capacity < bytes) return FONT_ENGINE_BUFFER_TOO_SMALL;
    if (!bytes) return FONT_ENGINE_OK;
    memset(rgba, 0, (size_t)bytes);
    return font_engine_type3_render(engine, font, face_identity, glyph_id, 1.0, px, py,
        (int)ox, (int)oy, 0, (int)w, (int)h, (int)w * 4,
        options ? options->flags : 0u, rgba, foreground);
}
