#include "fontengine/core/FontEngineInternal.h"

#include <stdlib.h>

FontEngineStatus font_engine_amiga_anim_glyph_image(const FontEngineFont *font,
                                                           const FontEngineReaderAbi *reader,
                                                           uint32_t glyph_id,
                                                           const FontEngineGlyphRenderOptions *options,
                                                           FontEngineGlyphImageInfo *in_out_info,
                                                           unsigned char *rgba, uint32_t capacity)
{
    FontEngineAmigaAnimFrameInfo frame;
    FontEngineStatus status;
    unsigned char *indices, *coverage, *intrinsic = 0;
    uint32_t pixel_count, required, output_width, output_height, output_stride, output_bytes;
    uint32_t x, y, palette_override;
    double scale;
    if (font == 0 || reader == 0 || font->amiga_anim_view == 0 ||
        reader->specialized.amiga.animation.frame_info == 0 ||
        reader->specialized.amiga.animation.frame_pixels == 0 || in_out_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (glyph_id >= font->amiga_anim_info.frame_count || font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_NOT_FOUND;
    memset(&frame, 0, sizeof(frame));
    frame.struct_size = (uint32_t)sizeof(frame);
    frame.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.amiga.animation.frame_info(font->amiga_anim_view, glyph_id, &frame);
    if (status != FONT_ENGINE_OK)
        return status;
    if (frame.palette_count == 0u || frame.palette_count > 256u)
        return FONT_ENGINE_INVALID_FONT;
    scale = font->em_size / font->face_info.units_per_em;
    if (!(scale > 0.0) || scale > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (font->amiga_anim_info.width != 0u && font->amiga_anim_info.width * scale > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (font->amiga_anim_info.height != 0u && font->amiga_anim_info.height * scale > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    output_width = (uint32_t)(font->amiga_anim_info.width * scale + 0.5);
    output_height = (uint32_t)(font->amiga_anim_info.height * scale + 0.5);
    if (output_width == 0u)
        output_width = 1u;
    if (output_height == 0u)
        output_height = 1u;
    if (output_width > 0x3fffffffu || output_height > 0x3fffffffu ||
        (uint64_t)output_width * output_height * 4u > 268435456u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    output_stride = output_width * 4u;
    output_bytes = output_stride * output_height;
    in_out_info->width = (int32_t)output_width;
    in_out_info->height = (int32_t)output_height;
    in_out_info->stride = (int32_t)output_stride;
    in_out_info->bearing_x = 0;
    in_out_info->bearing_y = (int32_t)(font->amiga_anim_info.height * scale + 0.5);
    in_out_info->required_bytes = output_bytes;
    if (rgba == 0 && capacity == 0u)
        return FONT_ENGINE_OK;
    if (capacity < output_bytes)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    if ((uint64_t)font->amiga_anim_info.width * font->amiga_anim_info.height > 16777216u)
        return FONT_ENGINE_INVALID_FONT;
    pixel_count = font->amiga_anim_info.width * font->amiga_anim_info.height;
    palette_override = options == 0 ? 0xffffffffu : options->palette_index;
    if (palette_override != 0xffffffffu && palette_override >= frame.palette_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (palette_override == 0xffffffffu && reader->amiga_anim_frame_rgba != 0) {
        status = reader->amiga_anim_frame_rgba(font->amiga_anim_view, glyph_id, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL) {
            if (required != pixel_count * 4u)
                return FONT_ENGINE_INVALID_FONT;
            intrinsic = (unsigned char *)malloc(required);
            if (intrinsic == 0)
                return FONT_ENGINE_OUT_OF_MEMORY;
            status = reader->amiga_anim_frame_rgba(font->amiga_anim_view, glyph_id, intrinsic, required,
                                                   &required);
            if (status != FONT_ENGINE_OK || required != pixel_count * 4u) {
                free(intrinsic);
                return status == FONT_ENGINE_OK ? FONT_ENGINE_INVALID_FONT : status;
            }
        } else if (status != FONT_ENGINE_UNSUPPORTED) {
            return status == FONT_ENGINE_OK ? FONT_ENGINE_INVALID_FONT : status;
        }
    }
    if (intrinsic != 0) {
        for (y = 0u; y < output_height; ++y) {
            uint32_t sy = (uint32_t)(((uint64_t)y * font->amiga_anim_info.height) / output_height);
            for (x = 0u; x < output_width; ++x) {
                uint32_t sx = (uint32_t)(((uint64_t)x * font->amiga_anim_info.width) / output_width);
                uint32_t i = sy * font->amiga_anim_info.width + sx;
                memcpy(rgba + (size_t)y * output_stride + (size_t)x * 4u, intrinsic + i * 4u, 4u);
            }
        }
        free(intrinsic);
        return FONT_ENGINE_OK;
    }
    indices = (unsigned char *)malloc(pixel_count);
    coverage = (unsigned char *)malloc(pixel_count);
    if (indices == 0 || coverage == 0) {
        free(indices);
        free(coverage);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    status = reader->specialized.amiga.animation.frame_pixels(font->amiga_anim_view, glyph_id, indices,
                                                              pixel_count, coverage, pixel_count, &required);
    if (status != FONT_ENGINE_OK || required != pixel_count) {
        free(indices);
        free(coverage);
        return status == FONT_ENGINE_OK ? FONT_ENGINE_INVALID_FONT : status;
    }
    for (y = 0u; y < output_height; ++y) {
        uint32_t source_y = (uint32_t)(((uint64_t)y * font->amiga_anim_info.height) / output_height);
        for (x = 0u; x < output_width; ++x) {
            uint32_t source_x = (uint32_t)(((uint64_t)x * font->amiga_anim_info.width) / output_width);
            uint32_t source_index = source_y * font->amiga_anim_info.width + source_x;
            uint32_t palette_index =
                palette_override == 0xffffffffu ? indices[source_index] : palette_override;
            uint32_t color;
            unsigned char *pixel = rgba + (size_t)y * output_stride + (size_t)x * 4u;
            if (coverage[source_index] == 0u) {
                pixel[0] = pixel[1] = pixel[2] = pixel[3] = 0u;
                continue;
            }
            if (palette_index >= frame.palette_count) {
                free(indices);
                free(coverage);
                return FONT_ENGINE_INVALID_FONT;
            }
            color = frame.palette[palette_index];
            pixel[0] = (unsigned char)(color >> 16);
            pixel[1] = (unsigned char)(color >> 8);
            pixel[2] = (unsigned char)color;
            pixel[3] = coverage[source_index];
        }
    }
    free(indices);
    free(coverage);
    return FONT_ENGINE_OK;
}
