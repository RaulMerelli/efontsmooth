#include "fontengine/core/FontEngineGlyphImageMac.h"

#include <string.h>

static void write_mask_pixel(unsigned char *rgba, unsigned char coverage, uint32_t foreground)
{
    rgba[0] = (unsigned char)(foreground >> 24);
    rgba[1] = (unsigned char)(foreground >> 16);
    rgba[2] = (unsigned char)(foreground >> 8);
    rgba[3] = (unsigned char)(((uint32_t)coverage * (foreground & 0xffu) + 127u) / 255u);
}

/* Interpolate straight RGBA channels independently, with nearest rounding.
   QuickDraw supplies RGB; alpha is the caller's extension. */
static uint32_t interpolate_color(uint32_t background, uint32_t foreground, uint32_t rank, uint32_t intervals)
{
    uint32_t result = 0u, shift;
    if (intervals == 0u)
        return background;
    for (shift = 0u; shift <= 24u; shift += 8u) {
        uint32_t bg = (background >> shift) & 255u;
        uint32_t fg = (foreground >> shift) & 255u;
        uint32_t channel = (bg * (intervals - rank) + fg * rank + intervals / 2u) / intervals;
        result |= channel << shift;
    }
    return result;
}

void font_engine_mac_nfnt_palette(const FontEngineFont *font, uint32_t foreground, int use_background,
                                      uint32_t background, uint32_t rgba[256])
{
    uint32_t maximum =
        font->mac_nfnt_info.pixel_depth > 8u ? 255u : (1u << font->mac_nfnt_info.pixel_depth) - 1u;
    uint32_t missing = 0u;
    uint32_t value;
    uint32_t rank = 0u;
    for (value = 0u; value <= maximum; ++value) {
        if ((font->mac_nfnt_color_present[value >> 3] & (unsigned char)(1u << (value & 7u))) == 0u)
            ++missing;
    }
    for (value = 0u; value <= maximum; ++value) {
        if ((font->mac_nfnt_color_present[value >> 3] & (unsigned char)(1u << (value & 7u))) == 0u) {
            if (use_background) {
                rgba[value] = interpolate_color(background, foreground, rank, missing - 1u);
            } else {
                uint32_t alpha = missing <= 1u ? 0u : (rank * 255u + (missing - 1u) / 2u) / (missing - 1u);
                rgba[value] = (foreground & 0xffffff00u) | (alpha * (foreground & 0xffu) + 127u) / 255u;
            }
            ++rank;
        } else {
            rgba[value] = font->mac_nfnt_color_rgba[value];
            rgba[value] =
                (rgba[value] & 0xffffff00u) | (((rgba[value] & 0xffu) * (foreground & 0xffu) + 127u) / 255u);
        }
    }
}

void font_engine_write_mac_nfnt_pixel(const FontEngineFont *font, const uint32_t rgba[256],
                                          unsigned char *pixel, unsigned char coverage, uint32_t foreground,
                                          int use_background)
{
    uint32_t maximum;
    uint32_t value;
    if (!use_background && font->mac_nfnt_info.pixel_depth <= 1u && font->mac_nfnt_color_count == 0u &&
        font->mac_nfnt_info.has_color_table == 0u) {
        write_mask_pixel(pixel, coverage, foreground);
        return;
    }
    maximum = (1u << font->mac_nfnt_info.pixel_depth) - 1u;
    value = ((uint32_t)coverage * maximum + 127u) / 255u;
    {
        uint32_t color = rgba[value];
        pixel[0] = (unsigned char)(color >> 24);
        pixel[1] = (unsigned char)(color >> 16);
        pixel[2] = (unsigned char)(color >> 8);
        pixel[3] = (unsigned char)color;
    }
}

int font_engine_bitmap_glyph_has_intrinsic_color(const FontEngineFont *font,
                                                     const FontEngineBitmapGlyph *glyph)
{
    if (font->source_kind == FONT_ENGINE_SOURCE_WINDOWS_FNT && glyph->intrinsic_rgba)
        return 1;
    if (font->source_kind == FONT_ENGINE_SOURCE_BMF)
        return 1;
    if (font->source_kind == FONT_ENGINE_SOURCE_AMIGA_STRIKE && glyph->bmf_palette_size != 0u)
        return 1;
    return font->source_kind == FONT_ENGINE_SOURCE_MAC_NFNT &&
           (font->mac_nfnt_info.has_color_table != 0u || font->mac_nfnt_color_count != 0u);
}
