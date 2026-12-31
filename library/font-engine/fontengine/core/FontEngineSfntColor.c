#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineSfntColorV1.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"

#include <stdlib.h>
#include <string.h>

#define FE_COLR_TAG 0x434f4c52u
#define FE_CPAL_TAG 0x4350414cu
#define FE_COLOR_IMAGE_LIMIT 268435456u
#define FE_COLOR_EXTENT_LIMIT 32767

typedef struct SfntColorLayer {
    uint16_t glyph_id;
    uint16_t palette_entry;
    FontEngineGlyphImageInfo image;
} SfntColorLayer;

static uint16_t color_u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t color_u32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int color_range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

static void color_over(unsigned char *destination, const unsigned char *source)
{
    uint32_t source_alpha = source[3], destination_alpha = destination[3];
    uint32_t remaining = 255u - source_alpha;
    uint32_t output_alpha = source_alpha + (destination_alpha * remaining + 127u) / 255u;
    uint32_t channel;
    if (output_alpha == 0u) {
        memset(destination, 0, 4u);
        return;
    }
    for (channel = 0u; channel < 3u; ++channel) {
        uint32_t premultiplied = (uint32_t)source[channel] * source_alpha * 255u +
                                 (uint32_t)destination[channel] * destination_alpha * remaining;
        destination[channel] = (unsigned char)((premultiplied + output_alpha * 127u) / (output_alpha * 255u));
    }
    destination[3] = (unsigned char)output_alpha;
}

FontEngineStatus font_engine_sfnt_color_palette_entry(const unsigned char *bytes, uint32_t length,
                                                             uint32_t palette_index, uint16_t palette_entry,
                                                             uint32_t foreground, uint32_t *out_rgba)
{
    uint16_t palette_entries, palettes, colors, version;
    uint32_t records, first, index, extension, palette_types, palette_labels, entry_labels;
    if (!color_range(length, 0u, 12u))
        return FONT_ENGINE_INVALID_FONT;
    version = color_u16(bytes);
    if (version > 1u)
        return FONT_ENGINE_UNSUPPORTED;
    palette_entries = color_u16(bytes + 2u);
    palettes = color_u16(bytes + 4u);
    colors = color_u16(bytes + 6u);
    records = color_u32(bytes + 8u);
    if (palette_entries == 0u || palettes == 0u || palettes > (length - 12u) / 2u ||
        !color_range(length, records, (uint32_t)colors * 4u))
        return FONT_ENGINE_INVALID_FONT;
    extension = 12u + (uint32_t)palettes * 2u;
    if (version == 1u) {
        if (!color_range(length, extension, 12u))
            return FONT_ENGINE_INVALID_FONT;
        palette_types = color_u32(bytes + extension);
        palette_labels = color_u32(bytes + extension + 4u);
        entry_labels = color_u32(bytes + extension + 8u);
        if ((palette_types != 0u && !color_range(length, palette_types, (uint32_t)palettes * 4u)) ||
            (palette_labels != 0u && !color_range(length, palette_labels, (uint32_t)palettes * 2u)) ||
            (entry_labels != 0u && !color_range(length, entry_labels, (uint32_t)palette_entries * 2u)))
            return FONT_ENGINE_INVALID_FONT;
    }
    if (palette_index >= palettes)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (palette_entry == 0xffffu) {
        *out_rgba = foreground;
        return FONT_ENGINE_OK;
    }
    if (palette_entry >= palette_entries)
        return FONT_ENGINE_INVALID_FONT;
    first = color_u16(bytes + 12u + palette_index * 2u);
    index = first + palette_entry;
    if (index >= colors)
        return FONT_ENGINE_INVALID_FONT;
    {
        const unsigned char *color = bytes + records + index * 4u;
        *out_rgba =
            ((uint32_t)color[2] << 24) | ((uint32_t)color[1] << 16) | ((uint32_t)color[0] << 8) | color[3];
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfnt_color_glyph_image(FontEngine *engine,
                                                           const FontEngineFont *font,
                                                           uint64_t face_identity, uint32_t glyph_id,
                                                           const FontEngineGlyphRenderOptions *options,
                                                           FontEngineGlyphImageInfo *out_info,
                                                           unsigned char *rgba, uint32_t capacity)
{
    const SfntTable *colr, *cpal;
    const unsigned char *colr_bytes, *cpal_bytes;
    SfntColorLayer *layers;
    uint32_t colr_length, cpal_length, base_count, base_records, layer_records, layer_total;
    uint32_t base_index, layer_index, palette_index, foreground;
    int32_t left, top, right, bottom;
    uint32_t width, height, stride, required;
    uint16_t layer_count, first_layer, layer_number;
    if (font == 0 || font->sfnt_view == 0 || out_info == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if ((font->face_info.flags & FONT_ENGINE_FACE_INFO_COLOR) == 0u)
        return FONT_ENGINE_NOT_FOUND;
    colr = fe_sfnt_directory_find(&font->sfnt_view->directory, FE_COLR_TAG);
    cpal = fe_sfnt_directory_find(&font->sfnt_view->directory, FE_CPAL_TAG);
    if (colr == 0 || cpal == 0)
        return FONT_ENGINE_NOT_FOUND;
    colr_bytes = font->sfnt_view->directory.bytes + colr->offset;
    cpal_bytes = font->sfnt_view->directory.bytes + cpal->offset;
    colr_length = colr->length;
    cpal_length = cpal->length;
    if (!color_range(colr_length, 0u, 14u))
        return FONT_ENGINE_INVALID_FONT;
    if (color_u16(colr_bytes) == 1u) {
        FontEngineStatus v1_status;
        v1_status = font_engine_sfnt_color_v1_glyph_image(engine, font, face_identity, glyph_id, options,
                                                              out_info, rgba, capacity);
        if (v1_status != FONT_ENGINE_NOT_FOUND)
            return v1_status;
    } else if (color_u16(colr_bytes) != 0u) {
        return FONT_ENGINE_UNSUPPORTED;
    }
    base_count = color_u16(colr_bytes + 2u);
    base_records = color_u32(colr_bytes + 4u);
    layer_records = color_u32(colr_bytes + 8u);
    layer_total = color_u16(colr_bytes + 12u);
    if (!color_range(colr_length, base_records, base_count * 6u) ||
        !color_range(colr_length, layer_records, layer_total * 4u))
        return FONT_ENGINE_INVALID_FONT;
    {
        uint32_t low = 0u, high = base_count;
        base_index = base_count;
        while (low < high) {
            uint32_t middle = low + (high - low) / 2u;
            const unsigned char *record = colr_bytes + base_records + middle * 6u;
            uint16_t candidate = color_u16(record);
            if (candidate == glyph_id) {
                base_index = middle;
                break;
            }
            if (candidate < glyph_id)
                low = middle + 1u;
            else
                high = middle;
        }
    }
    if (base_index == base_count)
        return FONT_ENGINE_NOT_FOUND;
    first_layer = color_u16(colr_bytes + base_records + base_index * 6u + 2u);
    layer_count = color_u16(colr_bytes + base_records + base_index * 6u + 4u);
    if (layer_count == 0u || first_layer > layer_total || layer_count > layer_total - first_layer)
        return FONT_ENGINE_INVALID_FONT;
    if (layer_count > 4096u)
        return FONT_ENGINE_INVALID_FONT;
    layers = (SfntColorLayer *)calloc(layer_count, sizeof(*layers));
    if (layers == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    palette_index = options == 0 || options->palette_index == 0xffffffffu ? 0u : options->palette_index;
    foreground = options == 0 ? 0x000000ffu : options->foreground_rgba;
    left = 2147483647;
    top = 2147483647;
    right = (-2147483647 - 1);
    bottom = (-2147483647 - 1);
    for (layer_index = 0u; layer_index < layer_count; ++layer_index) {
        const unsigned char *record = colr_bytes + layer_records + (first_layer + layer_index) * 4u;
        FontEngineGlyphImageInfo *image = &layers[layer_index].image;
        FontEngineGlyphRenderOptions layer_options;
        uint32_t color;
        int32_t image_left, image_top, image_right, image_bottom;
        FontEngineStatus status;
        layers[layer_index].glyph_id = color_u16(record);
        layers[layer_index].palette_entry = color_u16(record + 2u);
        status = font_engine_sfnt_color_palette_entry(
            cpal_bytes, cpal_length, palette_index, layers[layer_index].palette_entry, foreground, &color);
        if (status != FONT_ENGINE_OK) {
            free(layers);
            return status;
        }
        layer_options.struct_size = (uint32_t)sizeof(layer_options);
        layer_options.version = FONT_ENGINE_ABI_VERSION;
        layer_options.flags = options == 0 ? 0u : options->flags;
        layer_options.palette_index = 0xffffffffu;
        layer_options.foreground_rgba = color;
        layer_options.subpixel_x = FONT_ENGINE_RENDER_SUBPIXEL_X(options);
        layer_options.subpixel_y = FONT_ENGINE_RENDER_SUBPIXEL_Y(options);
        image->struct_size = (uint32_t)sizeof(*image);
        image->version = FONT_ENGINE_ABI_VERSION;
        status = font_engine_outline_glyph_image(
            engine, font, face_identity, layers[layer_index].glyph_id, &layer_options, image, 0, 0u);
        if (status != FONT_ENGINE_OK) {
            free(layers);
            return status;
        }
        image_left = image->bearing_x;
        image_top = -image->bearing_y;
        image_right = image_left + image->width;
        image_bottom = image_top + image->height;
        if (image_left < left)
            left = image_left;
        if (image_top < top)
            top = image_top;
        if (image_right > right)
            right = image_right;
        if (image_bottom > bottom)
            bottom = image_bottom;
    }
    width = right > left ? (uint32_t)(right - left) : 0u;
    height = bottom > top ? (uint32_t)(bottom - top) : 0u;
    if (width > FE_COLOR_EXTENT_LIMIT || height > FE_COLOR_EXTENT_LIMIT ||
        (uint64_t)width * height * 4u > FE_COLOR_IMAGE_LIMIT) {
        free(layers);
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
    if (rgba == 0 && capacity == 0u) {
        free(layers);
        return FONT_ENGINE_OK;
    }
    if (required == 0u) {
        free(layers);
        return FONT_ENGINE_OK;
    }
    if (capacity < required) {
        free(layers);
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    memset(rgba, 0, required);
    for (layer_number = 0u; layer_number < layer_count; ++layer_number) {
        FontEngineGlyphImageInfo *image = &layers[layer_number].image;
        FontEngineGlyphRenderOptions layer_options;
        unsigned char *pixels;
        uint32_t color, row, column;
        FontEngineStatus status;
        status = font_engine_sfnt_color_palette_entry(
            cpal_bytes, cpal_length, palette_index, layers[layer_number].palette_entry, foreground, &color);
        if (status != FONT_ENGINE_OK) {
            free(layers);
            return status;
        }
        layer_options.struct_size = (uint32_t)sizeof(layer_options);
        layer_options.version = FONT_ENGINE_ABI_VERSION;
        layer_options.flags = options == 0 ? 0u : options->flags;
        layer_options.palette_index = 0xffffffffu;
        layer_options.foreground_rgba = color;
        layer_options.subpixel_x = FONT_ENGINE_RENDER_SUBPIXEL_X(options);
        layer_options.subpixel_y = FONT_ENGINE_RENDER_SUBPIXEL_Y(options);
        pixels = image->required_bytes == 0u ? 0 : (unsigned char *)malloc(image->required_bytes);
        if (image->required_bytes != 0u && pixels == 0) {
            free(layers);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        status =
            font_engine_outline_glyph_image(engine, font, face_identity, layers[layer_number].glyph_id,
                                                &layer_options, image, pixels, image->required_bytes);
        if (status != FONT_ENGINE_OK) {
            free(pixels);
            free(layers);
            return status;
        }
        for (row = 0u; row < (uint32_t)image->height; ++row) {
            uint32_t output_y = (uint32_t)(-image->bearing_y - (int32_t)top) + row;
            for (column = 0u; column < (uint32_t)image->width; ++column) {
                uint32_t output_x = (uint32_t)(image->bearing_x - (int32_t)left) + column;
                unsigned char *destination = rgba + (size_t)output_y * stride + (size_t)output_x * 4u;
                const unsigned char *source = pixels + (size_t)row * (uint32_t)image->stride + column * 4u;
                color_over(destination, source);
            }
        }
        free(pixels);
    }
    free(layers);
    return FONT_ENGINE_OK;
}
