#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineSfntMacBitmap.h"

#include <math.h>

#define MAC_BITMAP_MAX_OUTPUT_BYTES 268435456u

FontEngineStatus font_engine_sfnt_mac_bitmap_glyph_image(
    const FontEngineFont *font, uint32_t glyph_id, const FontEngineGlyphRenderOptions *options,
    FontEngineGlyphImageInfo *in_out_info, unsigned char *rgba, uint32_t capacity)
{
    FontEngineMacBitmapSfntView view;
    FontEngineMacBitmapGlyph glyph;
    FontEngineStatus status;
    uint32_t foreground;
    uint32_t width;
    uint32_t height;
    uint32_t stride;
    uint32_t bytes;
    double scale;
    uint32_t x;
    uint32_t y;
    if (font == 0 || in_out_info == 0 || (rgba == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = font_engine_mac_bitmap_sfnt_open(font->source_bytes, font->source_byte_count, &view);
    if (status == FONT_ENGINE_OK)
        status = font_engine_mac_bitmap_sfnt_view_glyph(&view, glyph_id, font->em_size, &glyph);
    if (status != FONT_ENGINE_OK)
        return status;
    scale = font->em_size / glyph.ppem;
    if (!(scale > 0.0) || scale > 1000000.0 || !isfinite(scale))
        return FONT_ENGINE_INVALID_ARGUMENT;
    width = glyph.width == 0u ? 0u : (uint32_t)(glyph.width * scale + 0.5);
    height = glyph.height == 0u ? 0u : (uint32_t)(glyph.height * scale + 0.5);
    if (glyph.width != 0u && width == 0u)
        width = 1u;
    if (glyph.height != 0u && height == 0u)
        height = 1u;
    if (width > 0x3fffffffu || height > 0x3fffffffu ||
        (uint64_t)width * height * 4u > MAC_BITMAP_MAX_OUTPUT_BYTES)
        return FONT_ENGINE_INVALID_FONT;
    stride = width * 4u;
    bytes = stride * height;
    in_out_info->width = (int32_t)width;
    in_out_info->height = (int32_t)height;
    in_out_info->stride = (int32_t)stride;
    in_out_info->required_bytes = bytes;
    in_out_info->bearing_x = (int32_t)(glyph.bearing_x * scale + (glyph.bearing_x >= 0 ? 0.5 : -0.5));
    in_out_info->bearing_y = (int32_t)(glyph.bearing_y * scale + (glyph.bearing_y >= 0 ? 0.5 : -0.5));
    in_out_info->pixel_format = FONT_ENGINE_PIXEL_RGBA8;
    if (rgba == 0 && capacity == 0u)
        return FONT_ENGINE_OK;
    if (capacity < bytes)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    foreground = options == 0 ? 0x000000ffu : options->foreground_rgba;
    for (y = 0u; y < height; ++y) {
        uint32_t source_y = (uint32_t)(((uint64_t)y * glyph.height) / height);
        for (x = 0u; x < width; ++x) {
            uint32_t source_x = (uint32_t)(((uint64_t)x * glyph.width) / width);
            uint64_t source_bit = glyph.bit_packed != 0u
                                      ? (uint64_t)source_y * glyph.width + source_x
                                      : (uint64_t)source_y * glyph.row_bytes * 8u + source_x;
            unsigned char mask = (unsigned char)(0x80u >> (source_bit & 7u));
            unsigned char value =
                (glyph.pixels[glyph.pixel_offset + (uint32_t)(source_bit / 8u)] & mask) ? 255u : 0u;
            unsigned char *pixel = rgba + (size_t)y * stride + (size_t)x * 4u;
            uint32_t alpha = ((uint32_t)value * (foreground & 0xffu) + 127u) / 255u;
            pixel[0] = (unsigned char)(foreground >> 24);
            pixel[1] = (unsigned char)(foreground >> 16);
            pixel[2] = (unsigned char)(foreground >> 8);
            pixel[3] = (unsigned char)alpha;
        }
    }
    return FONT_ENGINE_OK;
}
