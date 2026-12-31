#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineGlyphImageMac.h"
#include "fontengine/core/FontEngineGlyphImageBitmapPalette.h"
#include "fontengine/core/FontEngineGlyphImageBitmapFractional.h"
#include "fontengine/core/FontEngineGlyphImageSnf.h"
#include "fontengine/core/FontEngineSfntCbdt.h"
#include "fontengine/core/FontEngineSfntSbix.h"
#include "fontengine/core/FontEngineSfntMacBitmap.h"

#include <stdlib.h>
#include <string.h>

static FontEngineStatus finish_reader_glyph(FontEngineStatus status, uint32_t required)
{
    if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
        return FONT_ENGINE_OK;
    return status;
}

#define DEFINE_BITMAP_LOADER(name, view_type, info_type, view_field, glyph_fn, required_field,               \
                             bearing_y_expression)                                                           \
    static FontEngineStatus name(const FontEngineFont *font, const FontEngineReaderAbi *reader,     \
                                    uint32_t codepoint, int load_samples,                                    \
                                    FontEngineBitmapGlyph *out_glyph)                                     \
    {                                                                                                        \
        view_type *view = font->view_field;                                                                  \
        info_type info;                                                                                      \
        FontEngineStatus status;                                                                          \
        uint32_t required = 0u;                                                                              \
        if (view == 0 || reader->glyph_fn == 0)                                                              \
            return FONT_ENGINE_UNSUPPORTED;                                                              \
        memset(&info, 0, sizeof(info));                                                                      \
        info.struct_size = (uint32_t)sizeof(info);                                                           \
        info.version = FONT_ENGINE_READER_ABI_VERSION;                                                   \
        status = reader->glyph_fn(view, codepoint, &info, 0, 0u, &required);                                 \
        status = finish_reader_glyph(status, required);                                                      \
        if (status != FONT_ENGINE_OK)                                                                    \
            return status;                                                                                   \
        if (info.width < 0 || info.height < 0 ||                                                             \
            (uint64_t)(uint32_t)info.width * (uint64_t)(uint32_t)info.height != required)                    \
            return FONT_ENGINE_INVALID_FONT;                                                             \
        out_glyph->width = info.width;                                                                       \
        out_glyph->height = info.height;                                                                     \
        out_glyph->bearing_x = info.bearing_x;                                                               \
        out_glyph->bearing_y = (bearing_y_expression);                                                       \
        out_glyph->sample_count = required;                                                                  \
        if (required > 67108864u)                                                                            \
            return FONT_ENGINE_INVALID_FONT;                                                             \
        if (required != 0u && load_samples) {                                                                \
            out_glyph->samples = (unsigned char *)malloc(required);                                          \
            if (out_glyph->samples == 0)                                                                     \
                return FONT_ENGINE_OUT_OF_MEMORY;                                                        \
            status = reader->glyph_fn(view, codepoint, &info, out_glyph->samples, required, &required);      \
            if (status != FONT_ENGINE_OK) {                                                              \
                free(out_glyph->samples);                                                                    \
                out_glyph->samples = 0;                                                                      \
                return status;                                                                               \
            }                                                                                                \
        }                                                                                                    \
        return FONT_ENGINE_OK;                                                                           \
    }

DEFINE_BITMAP_LOADER(load_bdf, FontEngineBdfView, FontEngineBdfGlyphInfo, bdf_view, bdf_glyph_at,
                     required_pixel_count, info.bearing_y)

static FontEngineStatus load_psf(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                    uint32_t glyph_index, int load_samples,
                                    FontEngineBitmapGlyph *out_glyph)
{
    FontEnginePsfGlyphInfo info;
    FontEngineStatus status;
    uint32_t required = 0u;
    if (font->psf_view == 0 || reader->psf_glyph_index == 0)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->psf_glyph_index(font->psf_view, glyph_index, &info, 0, 0u, &required);
    status = finish_reader_glyph(status, required);
    if (status != FONT_ENGINE_OK)
        return status;
    if (info.width < 0 || info.height < 0 ||
        (uint64_t)(uint32_t)info.width * (uint64_t)(uint32_t)info.height != required || required > 67108864u)
        return FONT_ENGINE_INVALID_FONT;
    out_glyph->width = info.width;
    out_glyph->height = info.height;
    out_glyph->bearing_x = info.bearing_x;
    out_glyph->bearing_y = info.bearing_y;
    out_glyph->sample_count = required;
    if (required == 0u || !load_samples)
        return FONT_ENGINE_OK;
    out_glyph->samples = (unsigned char *)malloc(required);
    if (out_glyph->samples == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    status =
        reader->psf_glyph_index(font->psf_view, glyph_index, &info, out_glyph->samples, required, &required);
    if (status != FONT_ENGINE_OK) {
        free(out_glyph->samples);
        out_glyph->samples = 0;
        return status;
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus load_bmf(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                    uint32_t codepoint, int load_samples, FontEngineBitmapGlyph *out_glyph)
{
    FontEngineBmfView *view = font->bmf_view;
    FontEngineBmfInfo font_info;
    FontEngineBmfGlyphInfo info;
    FontEngineStatus status;
    uint32_t required = 0u;

    if (view == 0 || reader->bmf_info == 0 || reader->bmf_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&font_info, 0, sizeof(font_info));
    font_info.struct_size = (uint32_t)sizeof(font_info);
    font_info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->bmf_info(view, &font_info);
    if (status != FONT_ENGINE_OK) {
        return status;
    }
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->bmf_glyph(view, codepoint, &info, 0, 0u, &required);
    status = finish_reader_glyph(status, required);
    if (status != FONT_ENGINE_OK) {
        return status;
    }
    if (info.width < 0 || info.height < 0 ||
        (uint64_t)(uint32_t)info.width * (uint64_t)(uint32_t)info.height != required ||
        font_info.palette_size > 256u || font_info.alpha_bits > 8u) {
        return FONT_ENGINE_INVALID_FONT;
    }
    out_glyph->width = info.width;
    out_glyph->height = info.height;
    out_glyph->bearing_x = info.bearing_x;
    out_glyph->bearing_y = info.bearing_y;
    out_glyph->sample_count = required;
    out_glyph->bmf_alpha_bits = font_info.alpha_bits;
    out_glyph->bmf_palette_size = font_info.palette_size;
    out_glyph->bmf_palette_variant_count = font_info.palette_variant_count;
    out_glyph->bmf_palette_colors_per_variant = font_info.palette_colors_per_variant;
    memcpy(out_glyph->bmf_palette, font_info.palette_argb,
           (size_t)font_info.palette_size * sizeof(font_info.palette_argb[0]));
    if (required > 67108864u) {
        return FONT_ENGINE_INVALID_FONT;
    }
    if (required != 0u && load_samples) {
        out_glyph->samples = (unsigned char *)malloc(required);
        if (out_glyph->samples == 0) {
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        status = reader->bmf_glyph(view, codepoint, &info, out_glyph->samples, required, &required);
        if (status != FONT_ENGINE_OK) {
            free(out_glyph->samples);
            out_glyph->samples = 0;
            return status;
        }
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus load_os2(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                    uint32_t codepoint, int load_samples, FontEngineBitmapGlyph *out_glyph)
{
    FontEngineOs2View *view = font->os2_view;
    const FontEngineOs2Info *font_info = &font->os2_info;
    FontEngineOs2GlyphInfo info;
    FontEngineStatus status;
    uint32_t required = 0u;
    uint32_t index;

    if (view == 0 || reader->os2_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if ((font_info->definition_flags & 1u) != 0u) {
        return FONT_ENGINE_UNSUPPORTED;
    }
    if (codepoint < font_info->first_character || codepoint > font_info->last_character) {
        return FONT_ENGINE_NOT_FOUND;
    }
    index = codepoint - font_info->first_character;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->os2_glyph(view, index, &info, 0, 0u, &required);
    status = finish_reader_glyph(status, required);
    if (status != FONT_ENGINE_OK) {
        return status;
    }
    if (info.width < 0 || info.height < 0 ||
        (uint64_t)(uint32_t)info.width * (uint64_t)(uint32_t)info.height != required) {
        return FONT_ENGINE_INVALID_FONT;
    }
    out_glyph->width = info.width;
    out_glyph->height = info.height;
    out_glyph->bearing_x = info.bearing_x;
    out_glyph->bearing_y = info.height;
    out_glyph->sample_count = required;
    if (required > 67108864u) {
        return FONT_ENGINE_INVALID_FONT;
    }
    if (required != 0u && load_samples) {
        out_glyph->samples = (unsigned char *)malloc(required);
        if (out_glyph->samples == 0) {
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        status = reader->os2_glyph(view, index, &info, out_glyph->samples, required, &required);
        if (status != FONT_ENGINE_OK) {
            free(out_glyph->samples);
            out_glyph->samples = 0;
            return status;
        }
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus load_amiga_strike(const FontEngineFont *font,
                                             const FontEngineReaderAbi *reader, uint32_t glyph_index,
                                             int load_samples, FontEngineBitmapGlyph *out_glyph)
{
    FontEngineAmigaGlyphInfo info;
    FontEngineStatus status;
    uint32_t required = 0u;
    if (font->amiga_view == 0 || reader->specialized.amiga.strike.glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.amiga.strike.glyph(font->amiga_view, glyph_index, &info, 0, 0u, &required);
    if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
        status = FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        return status;
    if (info.width < 0 || info.height < 0 ||
        (uint64_t)(uint32_t)info.width * (uint64_t)(uint32_t)info.height != required ||
        required > 67108864u || font->amiga_info.palette_count > 256u)
        return FONT_ENGINE_INVALID_FONT;
    out_glyph->width = info.width;
    out_glyph->height = info.height;
    out_glyph->bearing_x = info.bearing_x;
    out_glyph->bearing_y = info.bearing_y;
    out_glyph->sample_count = required;
    out_glyph->bmf_palette_size = font->amiga_info.palette_count;
    memcpy(out_glyph->bmf_palette, font->amiga_info.palette,
           (size_t)out_glyph->bmf_palette_size * sizeof(out_glyph->bmf_palette[0]));
    if (required != 0u && load_samples) {
        out_glyph->samples = (unsigned char *)malloc(required);
        if (out_glyph->samples == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        status = reader->specialized.amiga.strike.glyph(font->amiga_view, glyph_index, &info,
                                                        out_glyph->samples, required, &required);
        if (status != FONT_ENGINE_OK) {
            free(out_glyph->samples);
            out_glyph->samples = 0;
            return status;
        }
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus read_bitmap_glyph(const FontEngineFont *font,
                                             const FontEngineReaderAbi *reader, uint32_t codepoint,
                                             int load_samples, FontEngineBitmapGlyph *out_glyph)
{
    memset(out_glyph, 0, sizeof(*out_glyph));
    switch (font->source_kind) {
    case FONT_ENGINE_SOURCE_BDF:
        return codepoint == 0u ? FONT_ENGINE_NOT_FOUND
                               : load_bdf(font, reader, codepoint - 1u, load_samples, out_glyph);
    case FONT_ENGINE_SOURCE_PSF:
        return load_psf(font, reader, codepoint, load_samples, out_glyph);
    case FONT_ENGINE_SOURCE_MAC_NFNT:
        return font_engine_load_indexed_bitmap(font, reader, codepoint, load_samples, out_glyph);
    case FONT_ENGINE_SOURCE_PCF:
        return font_engine_load_indexed_bitmap(font, reader, codepoint, load_samples, out_glyph);
    case FONT_ENGINE_SOURCE_SNF:
        return font_engine_load_snf_bitmap(font, reader, codepoint, load_samples, out_glyph);
    case FONT_ENGINE_SOURCE_VFONT:
        return font_engine_load_indexed_bitmap(font, reader, codepoint, load_samples, out_glyph);
    case FONT_ENGINE_SOURCE_BMF:
        return load_bmf(font, reader, codepoint, load_samples, out_glyph);
    case FONT_ENGINE_SOURCE_FZX:
    case FONT_ENGINE_SOURCE_PK:
        return font_engine_load_indexed_bitmap(font, reader, codepoint, load_samples, out_glyph);
    case FONT_ENGINE_SOURCE_WINDOWS_FNT:
        return font_engine_load_windows_fnt_bitmap(font, reader, codepoint, load_samples, out_glyph);
    case FONT_ENGINE_SOURCE_OS2_FNT:
        return load_os2(font, reader, codepoint, load_samples, out_glyph);
    case FONT_ENGINE_SOURCE_AMIGA_STRIKE:
        return load_amiga_strike(font, reader, codepoint, load_samples, out_glyph);
    case FONT_ENGINE_SOURCE_SUN_NEWS:
    case FONT_ENGINE_SOURCE_DWF:
        return font_engine_load_indexed_bitmap(font, reader, codepoint, load_samples, out_glyph);
    default:
        return FONT_ENGINE_UNSUPPORTED;
    }
}

static void write_mask_pixel(unsigned char *rgba, unsigned char coverage, uint32_t foreground)
{
    unsigned char red = (unsigned char)(foreground >> 24);
    unsigned char green = (unsigned char)(foreground >> 16);
    unsigned char blue = (unsigned char)(foreground >> 8);
    unsigned char alpha = (unsigned char)foreground;
    rgba[0] = red;
    rgba[1] = green;
    rgba[2] = blue;
    rgba[3] = (unsigned char)(((uint32_t)coverage * alpha + 127u) / 255u);
}

FontEngineStatus font_engine_bitmap_glyph_image(const FontEngineFont *font,
                                                       const FontEngineReaderAbi *reader,
                                                       uint32_t glyph_id,
                                                       const FontEngineGlyphRenderOptions *options,
                                                       FontEngineGlyphImageInfo *in_out_info,
                                                       unsigned char *rgba, uint32_t capacity)
{
    FontEngineBitmapGlyph glyph;
    FontEngineStatus status;
    uint32_t foreground, palette_index;
    uint32_t mac_nfnt_palette[256];
    uint32_t output_width, base_output_width, output_height, output_stride, output_bytes;
    uint32_t x, y;
    double scale, bearing_phase = 0.0;

    status = read_bitmap_glyph(font, reader, glyph_id, rgba != 0, &glyph);
    if (status != FONT_ENGINE_OK)
        return status;
    if (font->face_info.units_per_em > 0.0)
        scale = font->em_size / font->face_info.units_per_em;
    else if ((font->face_info.flags & FONT_ENGINE_FACE_INFO_BITMAP) != 0u)
        scale = 1.0;
    else {
        free(glyph.samples);
        return FONT_ENGINE_INVALID_ARGUMENT;
    }
    if (scale <= 0.0 || scale > 1000000.0 || glyph.bearing_x * scale < -2147483648.0 ||
        glyph.bearing_x * scale > 2147483647.0 || glyph.bearing_y * scale < -2147483648.0 ||
        glyph.bearing_y * scale > 2147483647.0) {
        free(glyph.samples);
        return FONT_ENGINE_INVALID_ARGUMENT;
    }
    if (glyph.width != 0 && glyph.width * scale > 1000000.0) {
        free(glyph.samples);
        return FONT_ENGINE_INVALID_ARGUMENT;
    }
    if (glyph.height != 0 && glyph.height * scale > 1000000.0) {
        free(glyph.samples);
        return FONT_ENGINE_INVALID_ARGUMENT;
    }
    output_width = glyph.width == 0 ? 0u : (uint32_t)(glyph.width * scale + 0.5);
    output_height = glyph.height == 0 ? 0u : (uint32_t)(glyph.height * scale + 0.5);
    if (glyph.width > 0 && output_width == 0u)
        output_width = 1u;
    if (glyph.height > 0 && output_height == 0u)
        output_height = 1u;
    base_output_width = output_width;
    status = font_engine_bitmap_bearing_x(&glyph, scale, &in_out_info->bearing_x, &bearing_phase);
    if (status != FONT_ENGINE_OK) {
        free(glyph.samples);
        return status;
    }
    if (bearing_phase > 0.0 && output_width != 0u)
        ++output_width;
    if (output_width > 0x3fffffffu || output_height > 0x3fffffffu ||
        (uint64_t)output_width * output_height * 4u > 268435456u) {
        free(glyph.samples);
        return FONT_ENGINE_INVALID_ARGUMENT;
    }
    output_stride = output_width * 4u;
    output_bytes = output_stride * output_height;
    in_out_info->width = (int32_t)output_width;
    in_out_info->height = (int32_t)output_height;
    in_out_info->stride = (int32_t)output_stride;
    in_out_info->required_bytes = output_bytes;
    in_out_info->bearing_y = (int32_t)(glyph.bearing_y * scale + (glyph.bearing_y >= 0 ? 0.5 : -0.5));
    if (font_engine_bitmap_glyph_has_intrinsic_color(font, &glyph) ||
        (font->source_kind == FONT_ENGINE_SOURCE_MAC_NFNT && options != 0 &&
         (options->flags & FONT_ENGINE_RENDER_MAC_NFNT_BACKGROUND) != 0u))
        in_out_info->pixel_format = FONT_ENGINE_PIXEL_RGBA8_COLOR;
    if (rgba == 0 && capacity == 0u) {
        free(glyph.samples);
        return FONT_ENGINE_OK;
    }
    if (capacity < output_bytes) {
        free(glyph.samples);
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    foreground = options == 0 ? 0x000000ffu : options->foreground_rgba;
    palette_index = options == 0 ? 0xffffffffu : options->palette_index;
    if (font->source_kind == FONT_ENGINE_SOURCE_MAC_NFNT)
        font_engine_mac_nfnt_palette(
            font, foreground,
            options != 0 && (options->flags & FONT_ENGINE_RENDER_MAC_NFNT_BACKGROUND) != 0u,
            FONT_ENGINE_RENDER_MAC_NFNT_BACKGROUND_VALUE(options), mac_nfnt_palette);
    for (y = 0u; y < output_height; ++y) {
        uint32_t source_y =
            output_height == 0u ? 0u : (uint32_t)(((uint64_t)y * glyph.height) / output_height);
        for (x = 0u; x < output_width; ++x) {
            uint32_t source_x =
                base_output_width == 0u ? 0u : (uint32_t)(((uint64_t)x * glyph.width) / base_output_width);
            uint32_t source_index = source_y * (uint32_t)glyph.width + source_x;
            unsigned char coverage;
            unsigned char *pixel = rgba + (size_t)y * output_stride + (size_t)x * 4u;
            if (font->source_kind == FONT_ENGINE_SOURCE_BMF)
                status =
                    font_engine_write_bmf_pixel(&glyph, source_index, palette_index, foreground, pixel);
            else if (font->source_kind == FONT_ENGINE_SOURCE_AMIGA_STRIKE && glyph.bmf_palette_size != 0u)
                status = font_engine_write_amiga_pixel(&glyph, source_index, palette_index, pixel);
            else if (font->source_kind == FONT_ENGINE_SOURCE_MAC_NFNT)
                font_engine_write_mac_nfnt_pixel(
                    font, mac_nfnt_palette, pixel, glyph.samples[source_index], foreground,
                    options != 0 && (options->flags & FONT_ENGINE_RENDER_MAC_NFNT_BACKGROUND) != 0u);
            else if (font->source_kind == FONT_ENGINE_SOURCE_WINDOWS_FNT && glyph.intrinsic_rgba) {
                font_engine_write_windows_fnt_pixel(&glyph, source_y, base_output_width, x, bearing_phase,
                                                        foreground, pixel);
                status = FONT_ENGINE_OK;
            } else {
                coverage = glyph.has_exact_bearing_x
                               ? font_engine_shifted_bitmap_sample(&glyph, source_y, base_output_width, x,
                                                                       bearing_phase)
                               : glyph.samples[source_index];
                write_mask_pixel(pixel, coverage, foreground);
                status = FONT_ENGINE_OK;
            }
            if (status != FONT_ENGINE_OK) {
                free(glyph.samples);
                return status;
            }
        }
    }
    free(glyph.samples);
    return FONT_ENGINE_OK;
}
