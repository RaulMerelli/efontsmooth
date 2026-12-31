#include "fontengine/core/FontEngineGlyphImageBitmapFractional.h"

#include <stdlib.h>
#include <string.h>

static FontEngineStatus finish_reader_glyph(FontEngineStatus status, uint32_t required)
{
    if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
        return FONT_ENGINE_OK;
    return status;
}

FontEngineStatus font_engine_load_windows_fnt_bitmap(
    const FontEngineFont *font, const FontEngineReaderAbi *reader, uint32_t codepoint,
    int load_samples, FontEngineBitmapGlyph *out_glyph)
{
    FontEngineWindowsFntGlyphInfo info;
    FontEngineStatus status;
    uint32_t required = 0u;
    if (font->windows_fnt_view == 0 || reader->windows_fnt_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->windows_fnt_glyph(font->windows_fnt_view, codepoint, &info, 0, 0u, &required);
    status = finish_reader_glyph(status, required);
    if (status != FONT_ENGINE_OK)
        return status;
    if (info.width < 0 || info.height < 0 ||
        (uint64_t)(uint32_t)info.width * (uint64_t)(uint32_t)info.height != required ||
        required > 67108864u)
        return FONT_ENGINE_INVALID_FONT;
    out_glyph->width = info.width;
    out_glyph->height = info.height;
    out_glyph->bearing_x = info.bearing_x;
    out_glyph->bearing_x_exact = info.bearing_x_exact;
    out_glyph->has_exact_bearing_x = info.bearing_x_exact != (double)info.bearing_x;
    out_glyph->bearing_y = info.bearing_y;
    out_glyph->sample_count = required;
    out_glyph->intrinsic_rgba = font->windows_fnt_info.color_depth > 1u ||
                               (font->windows_fnt_info.color_depth == 1u && font->windows_fnt_info.has_color_table);
    if (required == 0u || !load_samples)
        return FONT_ENGINE_OK;
    if (out_glyph->intrinsic_rgba && (required > 16777216u || reader->windows_fnt_glyph_rgba == 0))
        return FONT_ENGINE_UNSUPPORTED;
    if (out_glyph->intrinsic_rgba)
        required *= 4u;
    out_glyph->samples = (unsigned char *)malloc(required);
    if (out_glyph->samples == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    if (out_glyph->intrinsic_rgba)
        status = reader->windows_fnt_glyph_rgba(font->windows_fnt_view, codepoint, &info,
                                                out_glyph->samples, required, &required);
    else
        status = reader->windows_fnt_glyph(font->windows_fnt_view, codepoint, &info,
                                           out_glyph->samples, required, &required);
    if (status != FONT_ENGINE_OK) {
        free(out_glyph->samples);
        out_glyph->samples = 0;
        return status;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_bitmap_bearing_x(const FontEngineBitmapGlyph *glyph, double scale,
                                                     int32_t *out_bearing, double *out_phase)
{
    double bearing;
    int32_t whole;
    if (glyph == 0 || out_bearing == 0 || out_phase == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    bearing = (glyph->has_exact_bearing_x ? glyph->bearing_x_exact : glyph->bearing_x) * scale;
    if (bearing != bearing || bearing < -2147483648.0 || bearing > 2147483647.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_phase = 0.0;
    if (!glyph->has_exact_bearing_x) {
        *out_bearing = (int32_t)(bearing + (bearing >= 0.0 ? 0.5 : -0.5));
        return FONT_ENGINE_OK;
    }
    whole = (int32_t)bearing;
    if ((double)whole > bearing)
        --whole;
    *out_bearing = whole;
    *out_phase = bearing - (double)whole;
    return FONT_ENGINE_OK;
}

unsigned char font_engine_shifted_bitmap_sample(const FontEngineBitmapGlyph *glyph, uint32_t row,
                                                    uint32_t base_width, uint32_t output_x, double phase)
{
    double position = (double)output_x - phase;
    int32_t left = (int32_t)position;
    double fraction;
    uint32_t left_x, right_x;
    unsigned int left_value = 0u, right_value = 0u;
    if ((double)left > position)
        --left;
    fraction = position - (double)left;
    if (left >= 0 && (uint32_t)left < base_width) {
        left_x = (uint32_t)(((uint64_t)(uint32_t)left * (uint32_t)glyph->width) / base_width);
        if (left_x < (uint32_t)glyph->width)
            left_value = glyph->samples[(size_t)row * (uint32_t)glyph->width + left_x];
    }
    if (left < 0)
        right_x = 0u;
    else
        right_x = (uint32_t)left + 1u;
    if (right_x < base_width) {
        uint32_t source_x = (uint32_t)(((uint64_t)right_x * (uint32_t)glyph->width) / base_width);
        if (source_x < (uint32_t)glyph->width)
            right_value = glyph->samples[(size_t)row * (uint32_t)glyph->width + source_x];
    }
    return (unsigned char)(left_value * (1.0 - fraction) + right_value * fraction + 0.5);
}

void font_engine_write_windows_fnt_pixel(const FontEngineBitmapGlyph *glyph, uint32_t row,
                                            uint32_t base_width, uint32_t x, double phase,
                                            uint32_t foreground, unsigned char *pixel)
{
    double position = (double)x - phase;
    uint32_t source_x, index;
    if (position < 0.0 || position >= (double)base_width) {
        memset(pixel, 0, 4u);
        return;
    }
    source_x = (uint32_t)(position * glyph->width / base_width);
    index = row * (uint32_t)glyph->width + source_x;
    memcpy(pixel, glyph->samples + (size_t)index * 4u, 4u);
    pixel[3] = (unsigned char)(((uint32_t)pixel[3] * (foreground & 0xffu) + 127u) / 255u);
}
