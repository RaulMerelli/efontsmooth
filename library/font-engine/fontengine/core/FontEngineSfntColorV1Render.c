#include "fontengine/core/FontEngineSfntColorV1Render.h"
#include "fontengine/core/FontEngineGlyphImageTransform.h"
#include "fontengine/core/FontEngineSfntColorComposite.h"
#include "fontengine/core/FontEngineSfntColorGradient.h"

#include <stdlib.h>
#include <string.h>

#define FE_COLR_V1_GROUP_LIMIT 32u
#define FE_COLR_V1_VALUE_LIMIT 64u
#define FE_COLR_V1_SCRATCH_LIMIT 268435456u

static void colr_render_release_surfaces(unsigned char **groups, uint32_t group_count, unsigned char **values,
                                         uint32_t value_count)
{
    uint32_t index;
    for (index = 0u; index < group_count; ++index)
        free(groups[index]);
    for (index = 0u; index < value_count; ++index)
        free(values[index]);
}

static void colr_render_over(unsigned char *destination, const unsigned char *source)
{
    unsigned char result[4];
    memcpy(result, source, sizeof(result));
    font_engine_sfnt_color_composite(result, destination, 3u);
    memcpy(destination, result, sizeof(result));
}

static void colr_render_scaled_transform(const ColrV1Layer *layer, double scale, double output[6])
{
    uint32_t index;
    for (index = 0u; index < 6u; ++index)
        output[index] = layer->transform[index];
    output[4] *= scale;
    output[5] *= scale;
}

static void colr_render_inverse_point(const double transform[6], double *x, double *y)
{
    double determinant = transform[0] * transform[3] - transform[1] * transform[2];
    double translated_x = *x - transform[4];
    double translated_y = *y - transform[5];
    double source_x = (transform[3] * translated_x - transform[2] * translated_y) / determinant;
    double source_y = (-transform[1] * translated_x + transform[0] * translated_y) / determinant;
    *x = source_x;
    *y = source_y;
}

static FontEngineStatus colr_render_mask(FontEngine *engine, const FontEngineFont *font,
                                            uint64_t face_identity,
                                            const FontEngineGlyphRenderOptions *options,
                                            const ColrV1Layer *layer, int32_t left, int32_t top,
                                            uint32_t width, uint32_t height, uint32_t stride,
                                            unsigned char *surface, unsigned char *target)
{
    FontEngineGlyphImageInfo mask_image = layer->image;
    FontEngineGlyphRenderOptions mask_options;
    unsigned char *mask_pixels;
    double transform[6];
    uint32_t row;
    FontEngineStatus status;
    mask_options.struct_size = (uint32_t)sizeof(mask_options);
    mask_options.version = FONT_ENGINE_ABI_VERSION;
    mask_options.flags = options == 0 ? 0u : options->flags;
    mask_options.palette_index = 0xffffffffu;
    mask_options.foreground_rgba = 0xffffffffu;
    mask_options.subpixel_x = FONT_ENGINE_RENDER_SUBPIXEL_X(options);
    mask_options.subpixel_y = FONT_ENGINE_RENDER_SUBPIXEL_Y(options);
    colr_render_scaled_transform(layer, font->em_size / font->face_info.units_per_em, transform);
    mask_pixels = mask_image.required_bytes == 0u ? 0 : (unsigned char *)malloc(mask_image.required_bytes);
    if (mask_image.required_bytes != 0u && mask_pixels == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    status = font_engine_outline_glyph_image_transform(engine, font, face_identity, layer->glyph_id,
                                                           &mask_options, transform, &mask_image, mask_pixels,
                                                           mask_image.required_bytes);
    if (status != FONT_ENGINE_OK) {
        free(mask_pixels);
        return status;
    }
    for (row = 0u; row < height; ++row) {
        int32_t screen_y = top + (int32_t)row;
        int32_t mask_y = screen_y + mask_image.bearing_y;
        uint32_t column;
        if (mask_y < 0 || mask_y >= mask_image.height)
            continue;
        for (column = 0u; column < width; ++column) {
            int32_t screen_x = left + (int32_t)column;
            int32_t mask_x = screen_x - mask_image.bearing_x;
            size_t output_offset;
            unsigned char *source;
            unsigned char mask_alpha;
            if (mask_x < 0 || mask_x >= mask_image.width)
                continue;
            output_offset = (size_t)row * stride + (size_t)column * 4u;
            source = surface + output_offset;
            mask_alpha = mask_pixels[(size_t)mask_y * (uint32_t)mask_image.stride + (size_t)mask_x * 4u + 3u];
            source[3] = (unsigned char)(((uint32_t)source[3] * mask_alpha + 127u) / 255u);
            if (source[3] != 0u)
                colr_render_over(target + output_offset, source);
        }
    }
    free(mask_pixels);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfnt_color_v1_render(FontEngine *engine, const FontEngineFont *font,
                                                         uint64_t face_identity,
                                                         const FontEngineGlyphRenderOptions *options,
                                                         ColrV1Layer *layers, uint32_t layer_count,
                                                         int32_t left, int32_t top, uint32_t width,
                                                         uint32_t height, unsigned char *rgba)
{
    unsigned char *group_surfaces[FE_COLR_V1_GROUP_LIMIT];
    unsigned char *value_surfaces[FE_COLR_V1_VALUE_LIMIT];
    uint32_t mask_entries[FE_COLR_V1_GROUP_LIMIT];
    unsigned char group_is_mask[FE_COLR_V1_GROUP_LIMIT];
    uint32_t stride = width * 4u;
    uint32_t required = stride * height;
    uint32_t surface_bytes = required == 0u ? 1u : required;
    uint32_t group_depth = 0u;
    uint32_t value_count = 0u;
    uint32_t scratch_bytes = 0u;
    uint32_t layer_index;
    FontEngineStatus status = FONT_ENGINE_OK;
    memset(group_surfaces, 0, sizeof(group_surfaces));
    memset(value_surfaces, 0, sizeof(value_surfaces));
    memset(group_is_mask, 0, sizeof(group_is_mask));
    for (layer_index = 0u; layer_index < layer_count; ++layer_index) {
        ColrV1Layer *layer = &layers[layer_index];
        if (layer->operation == FE_COLR_V1_OPERATION_BEGIN_GROUP ||
            layer->operation == FE_COLR_V1_OPERATION_BEGIN_MASK) {
            if (group_depth >= FE_COLR_V1_GROUP_LIMIT ||
                scratch_bytes > FE_COLR_V1_SCRATCH_LIMIT - surface_bytes) {
                status = FONT_ENGINE_OUT_OF_MEMORY;
                break;
            }
            group_surfaces[group_depth] = (unsigned char *)calloc(surface_bytes, 1u);
            if (group_surfaces[group_depth] == 0) {
                status = FONT_ENGINE_OUT_OF_MEMORY;
                break;
            }
            group_is_mask[group_depth] = layer->operation == FE_COLR_V1_OPERATION_BEGIN_MASK ? 1u : 0u;
            if (group_is_mask[group_depth] != 0u)
                mask_entries[group_depth] = layer_index;
            ++group_depth;
            scratch_bytes += surface_bytes;
            continue;
        }
        if (layer->operation == FE_COLR_V1_OPERATION_END_GROUP) {
            if (group_depth == 0u || group_is_mask[group_depth - 1u] != 0u ||
                value_count >= FE_COLR_V1_VALUE_LIMIT) {
                status = FONT_ENGINE_INVALID_FONT;
                break;
            }
            value_surfaces[value_count++] = group_surfaces[--group_depth];
            group_surfaces[group_depth] = 0;
            continue;
        }
        if (layer->operation == FE_COLR_V1_OPERATION_END_MASK) {
            unsigned char *surface;
            unsigned char *target;
            const ColrV1Layer *mask_layer;
            if (group_depth == 0u || group_is_mask[group_depth - 1u] == 0u) {
                status = FONT_ENGINE_INVALID_FONT;
                break;
            }
            mask_layer = &layers[mask_entries[group_depth - 1u]];
            surface = group_surfaces[--group_depth];
            group_surfaces[group_depth] = 0;
            target = group_depth == 0u ? rgba : group_surfaces[group_depth - 1u];
            status = colr_render_mask(engine, font, face_identity, options, mask_layer, left, top, width,
                                      height, stride, surface, target);
            free(surface);
            scratch_bytes -= surface_bytes;
            if (status != FONT_ENGINE_OK)
                break;
            continue;
        }
        if (layer->operation == FE_COLR_V1_OPERATION_COMPOSITE) {
            unsigned char *source_group;
            unsigned char *backdrop_group;
            unsigned char *target;
            uint32_t offset;
            if (value_count < 2u || scratch_bytes < surface_bytes * 2u) {
                status = FONT_ENGINE_INVALID_FONT;
                break;
            }
            source_group = value_surfaces[--value_count];
            backdrop_group = value_surfaces[--value_count];
            target = group_depth == 0u ? rgba : group_surfaces[group_depth - 1u];
            for (offset = 0u; offset + 3u < required; offset += 4u) {
                font_engine_sfnt_color_composite(source_group + offset, backdrop_group + offset,
                                                     layer->composite_mode);
                colr_render_over(target + offset, source_group + offset);
            }
            free(source_group);
            free(backdrop_group);
            scratch_bytes -= surface_bytes * 2u;
            continue;
        }
        if (layer->operation == FE_COLR_V1_OPERATION_FILL) {
            uint32_t row;
            for (row = 0u; row < height; ++row) {
                uint32_t column;
                for (column = 0u; column < width; ++column) {
                    unsigned char fill[4];
                    unsigned char *target = group_depth == 0u ? rgba : group_surfaces[group_depth - 1u];
                    size_t offset = (size_t)row * stride + (size_t)column * 4u;
                    if (layer->gradient != 0) {
                        double scale = font->face_info.units_per_em / font->em_size;
                        double sample_x = ((double)left + column + 0.5 - FONT_ENGINE_RENDER_SUBPIXEL_X(options)) * scale;
                        double sample_y = -((double)top + row + 0.5 - FONT_ENGINE_RENDER_SUBPIXEL_Y(options)) * scale;
                        if (layer->transform[0] * layer->transform[3] -
                                layer->transform[1] * layer->transform[2] ==
                            0.0) {
                            status = FONT_ENGINE_INVALID_FONT;
                            break;
                        }
                        colr_render_inverse_point(layer->transform, &sample_x, &sample_y);
                        font_engine_colr_gradient_sample(layer->gradient, sample_x, sample_y, fill);
                    } else {
                        fill[0] = (unsigned char)(layer->rgba >> 24);
                        fill[1] = (unsigned char)(layer->rgba >> 16);
                        fill[2] = (unsigned char)(layer->rgba >> 8);
                        fill[3] = (unsigned char)layer->rgba;
                    }
                    colr_render_over(target + offset, fill);
                }
                if (status != FONT_ENGINE_OK)
                    break;
            }
            if (status != FONT_ENGINE_OK)
                break;
            continue;
        }
        if (layer->operation == FE_COLR_V1_OPERATION_GLYPH) {
            FontEngineGlyphImageInfo image = layer->image;
            FontEngineGlyphRenderOptions layer_options;
            double transform[6];
            unsigned char *pixels =
                image.required_bytes == 0u ? 0 : (unsigned char *)malloc(image.required_bytes);
            uint32_t row;
            if (image.required_bytes != 0u && pixels == 0) {
                status = FONT_ENGINE_OUT_OF_MEMORY;
                break;
            }
            layer_options.struct_size = (uint32_t)sizeof(layer_options);
            layer_options.version = FONT_ENGINE_ABI_VERSION;
            layer_options.flags = options == 0 ? 0u : options->flags;
            layer_options.palette_index = 0xffffffffu;
            layer_options.foreground_rgba = layer->gradient == 0 ? layer->rgba : 0xffffffffu;
            layer_options.subpixel_x = FONT_ENGINE_RENDER_SUBPIXEL_X(options);
            layer_options.subpixel_y = FONT_ENGINE_RENDER_SUBPIXEL_Y(options);
            colr_render_scaled_transform(layer, font->em_size / font->face_info.units_per_em, transform);
            status = font_engine_outline_glyph_image_transform(engine, font, face_identity,
                                                                   layer->glyph_id, &layer_options, transform,
                                                                   &image, pixels, image.required_bytes);
            if (status != FONT_ENGINE_OK) {
                free(pixels);
                break;
            }
            if (layer->gradient != 0 &&
                layer->transform[0] * layer->transform[3] - layer->transform[1] * layer->transform[2] ==
                    0.0) {
                free(pixels);
                status = FONT_ENGINE_INVALID_FONT;
                break;
            }
            for (row = 0u; row < (uint32_t)image.height; ++row) {
                int32_t target_y = -image.bearing_y + (int32_t)row;
                uint32_t output_y;
                uint32_t column;
                if (target_y < top || target_y >= top + (int32_t)height)
                    continue;
                output_y = (uint32_t)(target_y - top);
                for (column = 0u; column < (uint32_t)image.width; ++column) {
                    int32_t target_x = image.bearing_x + (int32_t)column;
                    uint32_t output_x;
                    unsigned char *source;
                    unsigned char *target = group_depth == 0u ? rgba : group_surfaces[group_depth - 1u];
                    if (target_x < left || target_x >= left + (int32_t)width)
                        continue;
                    output_x = (uint32_t)(target_x - left);
                    source = pixels + (size_t)row * (uint32_t)image.stride + (size_t)column * 4u;
                    if (layer->gradient != 0) {
                        unsigned char gradient[4];
                        double scale = font->face_info.units_per_em / font->em_size;
                        double sample_x = ((double)image.bearing_x + column + 0.5 - FONT_ENGINE_RENDER_SUBPIXEL_X(options)) * scale;
                        double sample_y = ((double)image.bearing_y - row - 0.5 + FONT_ENGINE_RENDER_SUBPIXEL_Y(options)) * scale;
                        colr_render_inverse_point(layer->transform, &sample_x, &sample_y);
                        font_engine_colr_gradient_sample(layer->gradient, sample_x, sample_y, gradient);
                        source[0] = gradient[0];
                        source[1] = gradient[1];
                        source[2] = gradient[2];
                        source[3] = (unsigned char)(((uint32_t)source[3] * gradient[3] + 127u) / 255u);
                    }
                    colr_render_over(target + (size_t)output_y * stride + (size_t)output_x * 4u, source);
                }
            }
            free(pixels);
            continue;
        }
        status = FONT_ENGINE_INVALID_FONT;
        break;
    }
    if (status == FONT_ENGINE_OK && (group_depth != 0u || value_count != 0u))
        status = FONT_ENGINE_INVALID_FONT;
    if (status != FONT_ENGINE_OK)
        colr_render_release_surfaces(group_surfaces, group_depth, value_surfaces, value_count);
    return status;
}
