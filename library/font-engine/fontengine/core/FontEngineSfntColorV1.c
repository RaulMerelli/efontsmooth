#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineGlyphImageTransform.h"
#include "fontengine/core/FontEngineSfntColorClip.h"
#include "fontengine/core/FontEngineSfntColorV1.h"
#include "fontengine/core/FontEngineSfntColorV1Bounds.h"
#include "fontengine/core/FontEngineSfntColorV1Paint.h"
#include "fontengine/core/FontEngineSfntColorV1Render.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"

#include <stdlib.h>
#include <math.h>
#include <string.h>

#define FE_COLR_TAG 0x434f4c52u
#define FE_CPAL_TAG 0x4350414cu
#define FE_COLR_V1_IMAGE_LIMIT 268435456u
#define FE_COLR_V1_EXTENT_LIMIT 32767u
#define FE_COLR_V1_LAYER_LIMIT 4096u
static uint16_t colr_v1_u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int colr_v1_range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

static void colr_v1_release_layers(ColrV1Layer *layers, uint32_t layer_count)
{
    uint32_t index;
    if (layers == 0)
        return;
    for (index = 0u; index < layer_count; ++index)
        font_engine_colr_gradient_free(layers[index].gradient);
    free(layers);
}

static void colr_v1_scaled_transform(const ColrV1Layer *layer, double scale, double output[6])
{
    uint32_t index;
    for (index = 0u; index < 6u; ++index)
        output[index] = layer->transform[index];
    output[4] *= scale;
    output[5] *= scale;
}

FontEngineStatus font_engine_sfnt_color_v1_glyph_image(FontEngine *engine,
                                                              const FontEngineFont *font,
                                                              uint64_t face_identity, uint32_t glyph_id,
                                                              const FontEngineGlyphRenderOptions *options,
                                                              FontEngineGlyphImageInfo *out_info,
                                                              unsigned char *rgba, uint32_t capacity)
{
    const SfntTable *colr;
    const SfntTable *cpal;
    const unsigned char *colr_bytes;
    const unsigned char *cpal_bytes;
    ColrV1Layer *layers;
    SfntHvar *variation_store = 0;
    FontEngineColorClipBox clip_box;
    uint32_t colr_length;
    uint32_t cpal_length;
    uint32_t palette_index;
    uint32_t foreground;
    uint32_t variation_store_offset;
    double *default_axes = 0;
    uint32_t layer_count;
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;
    int32_t clip_left;
    int32_t clip_top;
    int32_t clip_right;
    int32_t clip_bottom;
    double clip_scale;
    double edge;
    uint32_t width;
    uint32_t height;
    uint32_t stride;
    uint32_t required;
    uint32_t unbounded;
    FontEngineStatus status;
    if (font == 0 || font->sfnt_view == 0 || out_info == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    colr = fe_sfnt_directory_find(&font->sfnt_view->directory, FE_COLR_TAG);
    cpal = fe_sfnt_directory_find(&font->sfnt_view->directory, FE_CPAL_TAG);
    if (colr == 0 || cpal == 0)
        return FONT_ENGINE_NOT_FOUND;
    colr_bytes = font->sfnt_view->directory.bytes + colr->offset;
    cpal_bytes = font->sfnt_view->directory.bytes + cpal->offset;
    colr_length = colr->length;
    cpal_length = cpal->length;
    if (!colr_v1_range(colr_length, 0u, 34u) || colr_v1_u16(colr_bytes) != 1u)
        return FONT_ENGINE_INVALID_FONT;
    variation_store_offset = ((uint32_t)colr_bytes[30] << 24) | ((uint32_t)colr_bytes[31] << 16) |
                             ((uint32_t)colr_bytes[32] << 8) | colr_bytes[33];
    if (variation_store_offset != 0u) {
        const double *coordinates = font->sfnt_view->normalized_axes;
        uint16_t axis_count = font->sfnt_view->normalized_axis_count;
        if (axis_count == 0u) {
            const SfntTable *fvar = fe_sfnt_directory_find(&font->sfnt_view->directory, 0x66766172u);
            uint16_t axes_offset;
            uint16_t axis_size;
            if (fvar == 0 || fvar->length < 16u)
                return FONT_ENGINE_INVALID_FONT;
            axes_offset = colr_v1_u16(font->sfnt_view->directory.bytes + fvar->offset + 4u);
            axis_count = colr_v1_u16(font->sfnt_view->directory.bytes + fvar->offset + 8u);
            axis_size = colr_v1_u16(font->sfnt_view->directory.bytes + fvar->offset + 10u);
            if (axis_count == 0u || axis_count > 256u || axis_size < 20u || axes_offset < 16u ||
                axes_offset > fvar->length || axis_count > (fvar->length - axes_offset) / axis_size)
                return FONT_ENGINE_INVALID_FONT;
            default_axes = (double *)calloc(axis_count, sizeof(*default_axes));
            if (default_axes == 0)
                return FONT_ENGINE_OUT_OF_MEMORY;
            coordinates = default_axes;
        }
        status = fe_sfnt_item_variation_store_open(colr_bytes, colr_length, variation_store_offset,
                                                    coordinates, axis_count, &variation_store);
        free(default_axes);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    status =
        font_engine_colr_clip_box_parse(colr_bytes, colr_length, variation_store, glyph_id, &clip_box);
    if (status != FONT_ENGINE_OK) {
        fe_sfnt_hvar_close(variation_store);
        return status;
    }
    palette_index = options == 0 || options->palette_index == 0xffffffffu ? 0u : options->palette_index;
    foreground = options == 0 ? 0x000000ffu : options->foreground_rgba;
    layer_count = 0u;
    status = font_engine_colr_v1_collect(colr_bytes, colr_length, cpal_bytes, cpal_length,
                                             variation_store, glyph_id, palette_index, foreground, 0,
                                             FE_COLR_V1_LAYER_LIMIT, &layer_count);
    if (status != FONT_ENGINE_OK) {
        fe_sfnt_hvar_close(variation_store);
        return status;
    }
    layers = (ColrV1Layer *)calloc(layer_count, sizeof(*layers));
    if (layers == 0) {
        fe_sfnt_hvar_close(variation_store);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    layer_count = 0u;
    status = font_engine_colr_v1_collect(colr_bytes, colr_length, cpal_bytes, cpal_length,
                                             variation_store, glyph_id, palette_index, foreground, layers,
                                             FE_COLR_V1_LAYER_LIMIT, &layer_count);
    fe_sfnt_hvar_close(variation_store);
    if (status != FONT_ENGINE_OK) {
        colr_v1_release_layers(layers, layer_count);
        return status;
    }
    {
        uint32_t layer_index;
        for (layer_index = 0u; layer_index < layer_count; ++layer_index) {
            FontEngineGlyphImageInfo *image = &layers[layer_index].image;
            FontEngineGlyphRenderOptions layer_options;
            double transform[6];
            if (layers[layer_index].operation != FE_COLR_V1_OPERATION_GLYPH &&
                layers[layer_index].operation != FE_COLR_V1_OPERATION_BEGIN_MASK)
                continue;
            layer_options.struct_size = (uint32_t)sizeof(layer_options);
            layer_options.version = FONT_ENGINE_ABI_VERSION;
            layer_options.flags = options == 0 ? 0u : options->flags;
            layer_options.palette_index = 0xffffffffu;
            layer_options.subpixel_x = FONT_ENGINE_RENDER_SUBPIXEL_X(options);
            layer_options.subpixel_y = FONT_ENGINE_RENDER_SUBPIXEL_Y(options);
            layer_options.foreground_rgba =
                layers[layer_index].operation == FE_COLR_V1_OPERATION_BEGIN_MASK
                    ? 0xffffffffu
                    : (layers[layer_index].gradient == 0 ? layers[layer_index].rgba : 0xffffffffu);
            colr_v1_scaled_transform(&layers[layer_index], font->em_size / font->face_info.units_per_em,
                                     transform);
            image->struct_size = (uint32_t)sizeof(*image);
            image->version = FONT_ENGINE_ABI_VERSION;
            status = font_engine_outline_glyph_image_transform(engine, font, face_identity,
                                                                   layers[layer_index].glyph_id,
                                                                   &layer_options, transform, image, 0, 0u);
            if (status != FONT_ENGINE_OK) {
                colr_v1_release_layers(layers, layer_count);
                return status;
            }
        }
    }
    status = font_engine_colr_v1_bounds(layers, layer_count, &left, &top, &right, &bottom, &unbounded);
    if (status != FONT_ENGINE_OK) {
        colr_v1_release_layers(layers, layer_count);
        return status;
    }
    if (unbounded && !clip_box.present) {
        colr_v1_release_layers(layers, layer_count);
        return FONT_ENGINE_INVALID_FONT;
    }
    if (clip_box.present) {
        clip_scale = font->em_size / font->face_info.units_per_em;
        edge = floor((double)clip_box.x_min * clip_scale);
        if (edge < -2147483648.0 || edge > 2147483647.0) {
            colr_v1_release_layers(layers, layer_count);
            return FONT_ENGINE_INVALID_FONT;
        }
        clip_left = (int32_t)edge;
        edge = floor((double)-clip_box.y_max * clip_scale);
        if (edge < -2147483648.0 || edge > 2147483647.0) {
            colr_v1_release_layers(layers, layer_count);
            return FONT_ENGINE_INVALID_FONT;
        }
        clip_top = (int32_t)edge;
        edge = ceil((double)clip_box.x_max * clip_scale);
        if (edge < -2147483648.0 || edge > 2147483647.0) {
            colr_v1_release_layers(layers, layer_count);
            return FONT_ENGINE_INVALID_FONT;
        }
        clip_right = (int32_t)edge;
        edge = ceil((double)-clip_box.y_min * clip_scale);
        if (edge < -2147483648.0 || edge > 2147483647.0) {
            colr_v1_release_layers(layers, layer_count);
            return FONT_ENGINE_INVALID_FONT;
        }
        clip_bottom = (int32_t)edge;
        if (unbounded) {
            left = clip_left;
            top = clip_top;
            right = clip_right;
            bottom = clip_bottom;
        } else {
            if (clip_left > left)
                left = clip_left;
            if (clip_top > top)
                top = clip_top;
            if (clip_right < right)
                right = clip_right;
            if (clip_bottom < bottom)
                bottom = clip_bottom;
        }
        if (left >= right || top >= bottom)
            left = top = right = bottom = 0;
    }
    width = right > left ? (uint32_t)(right - left) : 0u;
    height = bottom > top ? (uint32_t)(bottom - top) : 0u;
    if (width > FE_COLR_V1_EXTENT_LIMIT || height > FE_COLR_V1_EXTENT_LIMIT ||
        (uint64_t)width * height * 4u > FE_COLR_V1_IMAGE_LIMIT) {
        colr_v1_release_layers(layers, layer_count);
        return FONT_ENGINE_INVALID_FONT;
    }
    stride = width * 4u;
    required = stride * height;
    out_info->width = (int32_t)width;
    out_info->height = (int32_t)height;
    out_info->stride = (int32_t)stride;
    out_info->required_bytes = required;
    out_info->bearing_x = (int32_t)left;
    out_info->bearing_y = -(int32_t)top;
    out_info->pixel_format = FONT_ENGINE_PIXEL_RGBA8_COLOR;
    if ((rgba == 0 && capacity == 0u) || required == 0u) {
        colr_v1_release_layers(layers, layer_count);
        return FONT_ENGINE_OK;
    }
    if (capacity < required) {
        colr_v1_release_layers(layers, layer_count);
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    memset(rgba, 0, required);
    status = font_engine_sfnt_color_v1_render(engine, font, face_identity, options, layers, layer_count,
                                                  left, top, width, height, rgba);
    colr_v1_release_layers(layers, layer_count);
    return status;
}
