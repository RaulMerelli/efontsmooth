#include "fontengine/core/FontEngineGlyphImageBitmapPalette.h"

#include <string.h>

FontEngineStatus font_engine_write_bmf_pixel(const FontEngineBitmapGlyph *glyph, uint32_t index,
                                           uint32_t palette_variant, uint32_t foreground, unsigned char *rgba)
{
    uint32_t value = glyph->samples[index];
    uint32_t palette_entry;
    uint32_t alpha = 255u;
    uint32_t color;

    if (glyph->bmf_palette_variant_count == 0u ||
        glyph->bmf_palette_colors_per_variant > glyph->bmf_palette_size)
        return FONT_ENGINE_INVALID_FONT;
    if (palette_variant == 0xffffffffu)
        palette_variant = 0u;
    if (palette_variant >= glyph->bmf_palette_variant_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (glyph->bmf_alpha_bits == 8u) {
        alpha = value;
        if (alpha == 0u) {
            memset(rgba, 0, 4u);
            return FONT_ENGINE_OK;
        }
        rgba[0] = (unsigned char)(foreground >> 24);
        rgba[1] = (unsigned char)(foreground >> 16);
        rgba[2] = (unsigned char)(foreground >> 8);
        rgba[3] = (unsigned char)alpha;
        return FONT_ENGINE_OK;
    }
    if (glyph->bmf_alpha_bits == 0u) {
        if (value == 0u) {
            memset(rgba, 0, 4u);
            return FONT_ENGINE_OK;
        }
        palette_entry = value - 1u;
    } else {
        uint32_t index_bits = 8u - glyph->bmf_alpha_bits;
        uint32_t alpha_max = (1u << glyph->bmf_alpha_bits) - 1u;
        uint32_t color_attribute = value & ((1u << index_bits) - 1u);
        uint32_t gd_coverage;
        if (color_attribute == 0u) {
            memset(rgba, 0, 4u);
            return FONT_ENGINE_OK;
        }
        palette_entry = color_attribute - 1u;
        gd_coverage = ((value >> index_bits) * 127u + alpha_max / 2u) / alpha_max;
        alpha = (gd_coverage * 255u + 63u) / 127u;
    }
    if (palette_entry >= glyph->bmf_palette_colors_per_variant)
        return FONT_ENGINE_INVALID_FONT;
    palette_entry += palette_variant * glyph->bmf_palette_colors_per_variant;
    if (palette_entry >= glyph->bmf_palette_size)
        return FONT_ENGINE_INVALID_FONT;
    color = glyph->bmf_palette[palette_entry];
    rgba[0] = (unsigned char)(color >> 16);
    rgba[1] = (unsigned char)(color >> 8);
    rgba[2] = (unsigned char)color;
    rgba[3] = (unsigned char)((((color >> 24) & 0xffu) * alpha + 127u) / 255u);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_write_amiga_pixel(const FontEngineBitmapGlyph *glyph, uint32_t index,
                                             uint32_t palette_override, unsigned char *rgba)
{
    uint32_t palette_index = glyph->samples[index];
    uint32_t color;
    if (palette_override != 0xffffffffu)
        palette_index = palette_override;
    if (palette_index >= glyph->bmf_palette_size)
        return FONT_ENGINE_INVALID_FONT;
    color = glyph->bmf_palette[palette_index];
    rgba[0] = (unsigned char)(color >> 16);
    rgba[1] = (unsigned char)(color >> 8);
    rgba[2] = (unsigned char)color;
    rgba[3] = 0xffu;
    return FONT_ENGINE_OK;
}

