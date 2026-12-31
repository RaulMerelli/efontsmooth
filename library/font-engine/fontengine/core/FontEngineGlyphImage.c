#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineGlyphImageTransform.h"
#include "fontengine/core/FontEngineType3Color.h"
#include "fontengine/core/FontEngineAmigaAnimFont.h"
#include "fontengine/core/FontEngineGlyphImageSnf.h"
#include "fontengine/core/FontEngineSfntCbdt.h"
#include "fontengine/core/FontEngineSfntSvg.h"
#include "fontengine/core/FontEngineSfntSvgBuild.h"
#include "fontengine/core/FontEngineSfntSbix.h"
#include "fontengine/core/FontEngineSfntMacBitmap.h"
#include "fontengine/core/FontEngineGlyphImageTransform.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"

#include <stdlib.h>
#include <string.h>

static void copy_render_options(FontEngineGlyphRenderOptions *destination,
                                const FontEngineGlyphRenderOptions *source)
{
    size_t size = source->struct_size < sizeof(*destination) ? source->struct_size : sizeof(*destination);
    memset(destination, 0, sizeof(*destination));
    memcpy(destination, source, size);
    destination->struct_size = (uint32_t)size;
}

void font_engine_glyph_image_filter_lcd_row(const unsigned char *samples, int sample_width,
                                                int pixel_width, unsigned char *output)
{
    /* Skia keeps the 272-sum filter gain to increase LCD ink spread. */
    static const unsigned char coefficients[3][12] = {
        {0x03, 0x0b, 0x1c, 0x33, 0x40, 0x39, 0x24, 0x10, 0x05, 0x01, 0x00, 0x00},
        {0x00, 0x02, 0x08, 0x16, 0x2b, 0x3d, 0x3d, 0x2b, 0x16, 0x08, 0x02, 0x00},
        {0x00, 0x00, 0x01, 0x05, 0x10, 0x24, 0x39, 0x40, 0x33, 0x1c, 0x0b, 0x03},
    };
    int x, channel;
    for (x = 0; x < pixel_width; ++x) {
        const int sample_x = x * 4 - 4;
        int first_sample = sample_x - 4;
        int end_sample = sample_x + 8;
        if (first_sample >= 0 && end_sample <= sample_width) {
            const unsigned char *p = samples + first_sample;
            unsigned int red = 3u * p[0] + 11u * p[1] + 28u * p[2] + 51u * p[3] + 64u * p[4] + 57u * p[5] +
                               36u * p[6] + 16u * p[7] + 5u * p[8] + p[9];
            unsigned int green = 2u * (p[1] + p[10]) + 8u * (p[2] + p[9]) + 22u * (p[3] + p[8]) +
                                 43u * (p[4] + p[7]) + 61u * (p[5] + p[6]);
            unsigned int blue = 3u * p[11] + 11u * p[10] + 28u * p[9] + 51u * p[8] + 64u * p[7] + 57u * p[6] +
                                36u * p[5] + 16u * p[4] + 5u * p[3] + p[2];
            red >>= 8;
            green >>= 8;
            blue >>= 8;
            output[(size_t)x * 3u] = (unsigned char)(red > 255u ? 255u : red);
            output[(size_t)x * 3u + 1u] = (unsigned char)(green > 255u ? 255u : green);
            output[(size_t)x * 3u + 2u] = (unsigned char)(blue > 255u ? 255u : blue);
            continue;
        }
        if (first_sample < 0)
            first_sample = 0;
        if (end_sample > sample_width)
            end_sample = sample_width;
        for (channel = 0; channel < 3; ++channel) {
            int sample, coefficient_index = first_sample - (sample_x - 4);
            unsigned long sum = 0ul;
            for (sample = first_sample; sample < end_sample; ++sample, ++coefficient_index)
                sum += (unsigned long)coefficients[channel][coefficient_index] * samples[sample];
            sum /= 256ul;
            output[(size_t)x * 3u + (size_t)channel] = (unsigned char)(sum > 255ul ? 255ul : sum);
        }
    }
}

static void initialize_glyph_info(FontEngineGlyphImageInfo *info)
{
    uint32_t size = info->struct_size;
    uint32_t version = info->version;
    memset(info, 0, sizeof(*info));
    info->struct_size = size;
    info->version = version;
    info->pixel_format = FONT_ENGINE_PIXEL_RGBA8;
}

FontEngineStatus font_engine_glyph_image_uncached(FontEngine *engine, const FontEngineFont *font,
                                                         uint64_t face_identity, uint32_t glyph_id,
                                                         const FontEngineGlyphRenderOptions *options,
                                                         FontEngineGlyphImageInfo *in_out_info,
                                                         unsigned char *rgba, uint32_t capacity)
{
    const FontEngineReaderAbi *reader;
    FontEngineStatus status;
    FontEngineGlyphRenderOptions sanitized_options;
    const FontEngineGlyphRenderOptions *reader_options = options;
    uint32_t info_size, info_version;

    if (engine == 0 || font == 0 || in_out_info == 0 || (rgba == 0 && capacity != 0u) ||
        in_out_info->struct_size < sizeof(*in_out_info) ||
        in_out_info->version != FONT_ENGINE_ABI_VERSION)
        return FONT_ENGINE_INVALID_ARGUMENT;
    info_size = in_out_info->struct_size;
    info_version = in_out_info->version;
    initialize_glyph_info(in_out_info);
    in_out_info->struct_size = info_size;
    in_out_info->version = info_version;
    if (face_identity == 0u || face_identity != font->face_identity)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (options != 0 && (options->struct_size < FONT_ENGINE_GLYPH_RENDER_OPTIONS_BASE_SIZE ||
                         options->version != FONT_ENGINE_ABI_VERSION))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (options != 0 && (options->flags & FONT_ENGINE_RENDER_MAC_NFNT_BACKGROUND) != 0u) {
        if (options->struct_size < FONT_ENGINE_GLYPH_RENDER_OPTIONS_BACKGROUND_SIZE)
            return FONT_ENGINE_INVALID_ARGUMENT;
        if (font->source_kind != FONT_ENGINE_SOURCE_MAC_NFNT)
            return FONT_ENGINE_UNSUPPORTED;
    }
    if (options != 0 && (options->flags & FONT_ENGINE_RENDER_COVERAGE_A8) != 0u) {
        copy_render_options(&sanitized_options, options);
        sanitized_options.flags &= ~FONT_ENGINE_RENDER_COVERAGE_A8;
        reader_options = &sanitized_options;
    }
    /* Glyph IDs are font indices, not Unicode scalar values. */
    if (font->em_size <= 0.0 || font->em_size > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    if (reader == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (options != 0 && (options->flags & FONT_ENGINE_RENDER_SHP_VERTICAL) != 0u &&
        font->source_kind != FONT_ENGINE_SOURCE_SHP)
        return FONT_ENGINE_UNSUPPORTED;
    if (options != 0 && (options->flags & FONT_ENGINE_RENDER_LCD) != 0u &&
        font->source_kind != FONT_ENGINE_SOURCE_SFNT &&
        !(font->source_kind == FONT_ENGINE_SOURCE_TYPE1 && font->type1_paint_type == 0u))
        return FONT_ENGINE_UNSUPPORTED;
    if (font->source_kind == FONT_ENGINE_SOURCE_AMIGA_ANIM) {
        status = font_engine_amiga_anim_glyph_image(font, reader, glyph_id, reader_options, in_out_info,
                                                        rgba, capacity);
        if (status == FONT_ENGINE_OK || status == FONT_ENGINE_BUFFER_TOO_SMALL)
            in_out_info->pixel_format = FONT_ENGINE_PIXEL_RGBA8_COLOR;
        return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_AMIGA_ANIMFONT)
        return font_engine_amiga_animfont_glyph_image(engine, font, glyph_id, reader_options, in_out_info,
                                                          rgba, capacity);
    if (font->source_kind == FONT_ENGINE_SOURCE_SFN)
        return font_engine_sfn_glyph_image(font, reader, glyph_id, reader_options, in_out_info, rgba,
                                               capacity);
    if (font->source_kind == FONT_ENGINE_SOURCE_MAC_BITMAP_SFNT)
        return font_engine_sfnt_mac_bitmap_glyph_image(font, glyph_id, reader_options, in_out_info, rgba,
                                                           capacity);
    if (font->source_kind == FONT_ENGINE_SOURCE_WINDOWS_FNT) {
        status = font_engine_windows_vector_glyph_image(engine, font, face_identity, glyph_id,
                                                            reader_options, in_out_info, rgba, capacity);
        if (status != FONT_ENGINE_UNSUPPORTED)
            return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_SFNT) {
        uint32_t tables;
        if (font->sfnt_view == 0)
            return FONT_ENGINE_INVALID_FONT;
        tables = font->sfnt_view->directory.glyph_image_tables;
        /* Color glyphs use their own colors and grayscale layer coverage. */
        if (options != 0 && (options->flags & FONT_ENGINE_RENDER_LCD) != 0u) {
            copy_render_options(&sanitized_options, options);
            sanitized_options.flags &=
                ~(FONT_ENGINE_RENDER_LCD | FONT_ENGINE_RENDER_LCD_BGR |
                  FONT_ENGINE_RENDER_LCD_VERTICAL | FONT_ENGINE_RENDER_CLEARTYPE |
                  FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING);
            if ((options->flags &
                 (FONT_ENGINE_RENDER_CLEARTYPE | FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING)) != 0u &&
                (options->flags & FONT_ENGINE_RENDER_NO_HINTING) == 0u)
                sanitized_options.flags |= FONT_ENGINE_RENDER_HINTED;
            sanitized_options.flags |= FONT_ENGINE_RENDER_GRAYSCALE;
            reader_options = &sanitized_options;
        }
        if ((tables & FE_SFNT_IMAGE_COLR) != 0u) {
            status = font_engine_sfnt_color_glyph_image(engine, font, face_identity, glyph_id,
                                                            reader_options, in_out_info, rgba, capacity);
            if (status != FONT_ENGINE_NOT_FOUND) {
                if (status == FONT_ENGINE_OK && (FONT_ENGINE_RENDER_SUBPIXEL_X(options) != 0.0 ||
                                                     FONT_ENGINE_RENDER_SUBPIXEL_Y(options) != 0.0))
                    in_out_info->pixel_format = FONT_ENGINE_PIXEL_RGBA8_COLOR_PHASED;
                return status;
            }
        }
        if ((tables & FE_SFNT_IMAGE_CBDT) != 0u) {
            status = font_engine_sfnt_cbdt_glyph_image(font, face_identity, glyph_id, in_out_info, rgba,
                                                           capacity);
            if (status != FONT_ENGINE_NOT_FOUND)
                return status;
        }
        if ((tables & FE_SFNT_IMAGE_EBDT) != 0u) {
            status = font_engine_sfnt_ebdt_glyph_image(font, glyph_id, reader_options, in_out_info, rgba,
                                                           capacity);
            if (status != FONT_ENGINE_NOT_FOUND)
                return status;
        }
        if ((tables & FE_SFNT_IMAGE_SBIX) != 0u) {
            status = font_engine_sfnt_sbix_glyph_image(engine, font, face_identity, glyph_id,
                                                           reader_options, in_out_info, rgba, capacity);
            if (status != FONT_ENGINE_NOT_FOUND)
                return status;
        }
        if ((tables & FE_SFNT_IMAGE_MAC) != 0u) {
            status = font_engine_sfnt_mac_bitmap_glyph_image(font, glyph_id, reader_options, in_out_info,
                                                                 rgba, capacity);
            if (status != FONT_ENGINE_NOT_FOUND)
                return status;
        }
        if ((tables & FE_SFNT_IMAGE_SVG) != 0u) {
            status = font_engine_sfnt_svg_glyph_image(font, glyph_id, reader_options, in_out_info, rgba,
                                                          capacity);
            if (status != FONT_ENGINE_NOT_FOUND)
                return status;
        }
        return font_engine_outline_glyph_image(engine, font, face_identity, glyph_id, options,
                                                   in_out_info, rgba, capacity);
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_SVG_FONT) {
        status = font_engine_svg_glyph_image((FontEngineFont *)font, glyph_id, reader_options,
                                                 in_out_info, rgba, capacity);
        if (status != FONT_ENGINE_NOT_FOUND)
            return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_TYPE3) {
        status = font_engine_type3_color_image(engine, font, face_identity, glyph_id, reader_options,
                                                   in_out_info, rgba, capacity);
        if (status != FONT_ENGINE_NOT_FOUND)
            return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_TYPE1 ||
        font->source_kind == FONT_ENGINE_SOURCE_TYPE3 ||
        font->source_kind == FONT_ENGINE_SOURCE_SVG_FONT ||
        font->source_kind == FONT_ENGINE_SOURCE_SHP ||
        (font->source_kind == FONT_ENGINE_SOURCE_OS2_FNT && (font->os2_info.definition_flags & 1u) != 0u))
        return font_engine_outline_glyph_image(engine, font, face_identity, glyph_id, options,
                                                   in_out_info, rgba, capacity);
    return font_engine_bitmap_glyph_image(font, reader, glyph_id, reader_options, in_out_info, rgba,
                                              capacity);
}

FontEngineStatus font_engine_validate_outline_options(const FontEngineFont *font,
                                                             const FontEngineGlyphRenderOptions *options)
{
    if (options == 0)
        return FONT_ENGINE_OK;
    if (options != 0 &&
        (options->struct_size < FONT_ENGINE_GLYPH_RENDER_OPTIONS_BASE_SIZE ||
         options->version != FONT_ENGINE_ABI_VERSION ||
         (options->flags &
          ~(FONT_ENGINE_RENDER_HINTED | FONT_ENGINE_RENDER_MONOCHROME |
            FONT_ENGINE_RENDER_NO_ANTIALIAS | FONT_ENGINE_RENDER_LCD |
            FONT_ENGINE_RENDER_LCD_BGR | FONT_ENGINE_RENDER_LCD_VERTICAL |
            FONT_ENGINE_RENDER_GRAYSCALE | FONT_ENGINE_RENDER_COVERAGE_A8 |
            FONT_ENGINE_RENDER_NO_HINTING | FONT_ENGINE_RENDER_CLEARTYPE |
            FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING | FONT_ENGINE_RENDER_SHP_VERTICAL)) != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if ((options->flags & FONT_ENGINE_RENDER_SHP_VERTICAL) != 0u &&
        font->source_kind != FONT_ENGINE_SOURCE_SHP)
        return FONT_ENGINE_UNSUPPORTED;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_outline_glyph_image(FontEngine *engine, const FontEngineFont *font,
                                                        uint64_t face_identity, uint32_t glyph_id,
                                                        const FontEngineGlyphRenderOptions *options,
                                                        FontEngineGlyphImageInfo *in_out_info,
                                                        unsigned char *rgba, uint32_t capacity)
{
    return font_engine_outline_glyph_image_transform(engine, font, face_identity, glyph_id, options, 0,
                                                         in_out_info, rgba, capacity);
}

/* Convert legacy LCD sample planes to the public RGB coverage image. */
void font_engine_glyph_image_finish_lcd(const unsigned char *coverage, int raster_width, int width,
                                            int height, int lcd_vertical, int lcd_bgr,
                                            int lcd_horizontal_filter, int cleartype, unsigned char *rgba)
{
    uint32_t y, x;
    for (y = 0u; y < (uint32_t)height; ++y) {
        if (lcd_horizontal_filter) {
            const unsigned char *row = coverage + (size_t)y * (size_t)raster_width;
            unsigned char *output = rgba + (size_t)y * (size_t)width * 3u;
            font_engine_glyph_image_filter_lcd_row(row, raster_width, width, output);
            if (lcd_bgr) {
                for (x = 0u; x < (uint32_t)width; ++x) {
                    unsigned char first = output[(size_t)x * 3u];
                    output[(size_t)x * 3u] = output[(size_t)x * 3u + 2u];
                    output[(size_t)x * 3u + 2u] = first;
                }
            }
            continue;
        }
        for (x = 0u; x < (uint32_t)width; ++x) {
            unsigned char *pixel = rgba + ((size_t)y * (size_t)width + x) * 3u;
            unsigned char first, middle, last;
            if (lcd_vertical) {
                first = coverage[(size_t)(y * 3u) * (size_t)width + x];
                middle = coverage[(size_t)(y * 3u + 1u) * (size_t)width + x];
                last = coverage[(size_t)(y * 3u + 2u) * (size_t)width + x];
            } else {
                const size_t offset = ((size_t)y * (size_t)raster_width) + (size_t)x * 3u;
                first = coverage[offset];
                middle = coverage[offset + 1u];
                last = coverage[offset + 2u];
            }
            if (cleartype) {
                /* Each stripe samples a pixel-wide window centered on the stripe. */
                const unsigned char *row = coverage + (size_t)y * (size_t)raster_width;
                int offset = (int)x * 3;
                unsigned int a = offset > 0 ? row[offset - 1] : 0u;
                unsigned int b = row[offset], c = row[offset + 1], d = row[offset + 2];
                unsigned int e = offset + 3 < raster_width ? row[offset + 3] : 0u;
                first = (unsigned char)((a + b + c + 1u) / 3u);
                middle = (unsigned char)((b + c + d + 1u) / 3u);
                last = (unsigned char)((c + d + e + 1u) / 3u);
                /* Quantize each horizontal stripe to sixths of coverage. */
                first = (unsigned char)((((uint32_t)first * 6u + 127u) / 255u * 255u + 3u) / 6u);
                middle = (unsigned char)((((uint32_t)middle * 6u + 127u) / 255u * 255u + 3u) / 6u);
                last = (unsigned char)((((uint32_t)last * 6u + 127u) / 255u * 255u + 3u) / 6u);
            }
            if (lcd_bgr) {
                pixel[0] = last;
                pixel[1] = middle;
                pixel[2] = first;
            } else {
                pixel[0] = first;
                pixel[1] = middle;
                pixel[2] = last;
            }
        }
    }
}
