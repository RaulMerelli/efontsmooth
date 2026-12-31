#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineRasterize.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define FE_SFN_IMAGE_MAX_BYTES 268435456u
#define FE_SFN_IMAGE_MAX_EXTENT 32767

static FontEngineStatus sfn_image_get_layer(const FontEngineReaderAbi *reader,
                                               const FontEngineFont *font, uint32_t glyph_id,
                                               uint32_t index, FontEngineSfnLayerInfo *layer,
                                               FontEngineSfnFragmentInfo *fragment)
{
    FontEngineStatus status;
    memset(layer, 0, sizeof(*layer));
    layer->struct_size = (uint32_t)sizeof(*layer);
    layer->version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.sfn.layer(font->sfn_view, glyph_id, index, layer);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(fragment, 0, sizeof(*fragment));
    fragment->struct_size = (uint32_t)sizeof(*fragment);
    fragment->version = FONT_ENGINE_READER_ABI_VERSION;
    return reader->specialized.sfn.fragment_info(font->sfn_view, layer->fragment_id, fragment);
}

static FontEngineStatus sfn_image_layer_color(const FontEngineReaderAbi *reader,
                                                 const FontEngineFont *font,
                                                 const FontEngineSfnLayerInfo *layer, uint32_t foreground,
                                                 unsigned char color[4])
{
    FontEngineSfnColor value;
    FontEngineStatus status;
    if (layer->color_index < 0) {
        color[0] = (unsigned char)(foreground >> 24);
        color[1] = (unsigned char)(foreground >> 16);
        color[2] = (unsigned char)(foreground >> 8);
        color[3] = (unsigned char)foreground;
        return FONT_ENGINE_OK;
    }
    if ((uint32_t)layer->color_index >= font->sfn_info.color_count)
        return FONT_ENGINE_INVALID_FONT;
    memset(&value, 0, sizeof(value));
    status = reader->specialized.sfn.color(font->sfn_view, (uint32_t)layer->color_index, &value);
    if (status != FONT_ENGINE_OK)
        return status;
    color[0] = value.red;
    color[1] = value.green;
    color[2] = value.blue;
    color[3] = value.alpha;
    return FONT_ENGINE_OK;
}

static void sfn_image_blend(unsigned char *destination, const unsigned char source[4], unsigned coverage)
{
    unsigned source_alpha = ((unsigned)source[3] * coverage + 127u) / 255u;
    unsigned destination_alpha = destination[3];
    unsigned output_alpha = source_alpha + (destination_alpha * (255u - source_alpha) + 127u) / 255u;
    unsigned channel;
    if (output_alpha == 0u) {
        memset(destination, 0, 4u);
        return;
    }
    for (channel = 0u; channel < 3u; ++channel) {
        unsigned numerator =
            (unsigned)source[channel] * source_alpha +
            ((unsigned)destination[channel] * destination_alpha * (255u - source_alpha) + 127u) / 255u;
        destination[channel] = (unsigned char)((numerator + output_alpha / 2u) / output_alpha);
    }
    destination[3] = (unsigned char)output_alpha;
}

static FontEngineStatus sfn_image_outline(const FontEngineReaderAbi *reader,
                                             const FontEngineFont *font, uint32_t glyph_id,
                                             uint32_t first_layer, uint32_t layer_count,
                                             uint32_t *out_next_layer, double scale, int origin_x,
                                             int origin_y, int width, int height, unsigned char *rgba,
                                             const unsigned char color[4], uint32_t option_flags)
{
    FontEngineOutlineCommand *commands;
    unsigned char *coverage;
    FontEngineSfnLayerInfo first;
    FontEngineSfnFragmentInfo first_fragment;
    uint32_t index, next_layer, total_commands = 0u, output = 0u;
    FontEngineStatus status = FONT_ENGINE_OK;
    status = sfn_image_get_layer(reader, font, glyph_id, first_layer, &first, &first_fragment);
    if (status != FONT_ENGINE_OK)
        return status;
    if (first_fragment.type != FONT_ENGINE_SFN_FRAGMENT_CONTOUR)
        return FONT_ENGINE_INVALID_FONT;
    next_layer = first_layer;
    while (next_layer < layer_count) {
        FontEngineSfnLayerInfo layer;
        FontEngineSfnFragmentInfo fragment;
        status = sfn_image_get_layer(reader, font, glyph_id, next_layer, &layer, &fragment);
        if (status != FONT_ENGINE_OK)
            return status;
        if (fragment.type != FONT_ENGINE_SFN_FRAGMENT_CONTOUR || layer.color_index != first.color_index)
            break;
        if (total_commands >= 1048576u || fragment.command_count > 1048576u - total_commands - 1u)
            return FONT_ENGINE_INVALID_FONT;
        total_commands += fragment.command_count + 1u;
        ++next_layer;
    }
    *out_next_layer = next_layer;
    if (total_commands == 0u)
        return FONT_ENGINE_OK;
    commands = (FontEngineOutlineCommand *)calloc(total_commands, sizeof(*commands));
    if (commands == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (index = first_layer; index < next_layer; ++index) {
        FontEngineSfnLayerInfo layer;
        FontEngineSfnFragmentInfo fragment;
        uint32_t command_index;
        status = sfn_image_get_layer(reader, font, glyph_id, index, &layer, &fragment);
        if (status != FONT_ENGINE_OK)
            break;
        for (command_index = 0u; command_index < fragment.command_count; ++command_index) {
            FontEngineSfnContourCommand source;
            FontEngineOutlineCommand *target = &commands[output++];
            memset(&source, 0, sizeof(source));
            status = reader->specialized.sfn.fragment_command(font->sfn_view, layer.fragment_id,
                                                              command_index, &source);
            if (status != FONT_ENGINE_OK)
                break;
            if (source.type > FONT_ENGINE_SFN_CONTOUR_CUBIC) {
                status = FONT_ENGINE_INVALID_FONT;
                break;
            }
            target->opcode = (FontEngineOutlineOpcode)source.type;
            target->x1 = ((double)source.end_x + layer.x) * scale;
            target->y1 = -((double)source.end_y + layer.y) * scale;
            if (source.type == FONT_ENGINE_SFN_CONTOUR_QUADRATIC ||
                source.type == FONT_ENGINE_SFN_CONTOUR_CUBIC) {
                target->x1 = ((double)source.control1_x + layer.x) * scale;
                target->y1 = -((double)source.control1_y + layer.y) * scale;
                target->x2 = ((double)source.end_x + layer.x) * scale;
                target->y2 = -((double)source.end_y + layer.y) * scale;
            }
            if (source.type == FONT_ENGINE_SFN_CONTOUR_CUBIC) {
                target->x2 = ((double)source.control2_x + layer.x) * scale;
                target->y2 = -((double)source.control2_y + layer.y) * scale;
                target->x3 = ((double)source.end_x + layer.x) * scale;
                target->y3 = -((double)source.end_y + layer.y) * scale;
            }
        }
        if (status != FONT_ENGINE_OK)
            break;
        commands[output++].opcode = FONT_ENGINE_OUTLINE_CLOSE;
    }
    if (status != FONT_ENGINE_OK) {
        free(commands);
        return status;
    }
    coverage = (unsigned char *)malloc((size_t)width * (size_t)height);
    if (coverage == 0) {
        free(commands);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    status = font_engine_rasterize_outline_commands(
        commands, output, 1.0, origin_x, origin_y, coverage, width, height, width,
        option_flags | FONT_ENGINE_INTERNAL_FILL_EVEN_ODD);
    if (status == FONT_ENGINE_OK) {
        int y, x;
        for (y = 0; y < height; ++y)
            for (x = 0; x < width; ++x) {
                unsigned char amount = coverage[(size_t)y * (size_t)width + (size_t)x];
                if (amount != 0u)
                    sfn_image_blend(rgba + ((size_t)y * (size_t)width + (size_t)x) * 4u, color, amount);
            }
    }
    free(coverage);
    free(commands);
    return status;
}

static FontEngineStatus sfn_image_bitmap(const FontEngineReaderAbi *reader,
                                            const FontEngineFont *font,
                                            const FontEngineSfnLayerInfo *layer,
                                            const FontEngineSfnFragmentInfo *fragment, double scale,
                                            int origin_x, int origin_y, int width, int height,
                                            unsigned char *rgba, uint32_t foreground)
{
    unsigned char *pixels;
    uint32_t required = 0u, row_bytes, index;
    int left, top, right, bottom, x, y;
    FontEngineStatus status;
    unsigned char layer_color[4];
    if (fragment->width == 0u || fragment->height == 0u)
        return FONT_ENGINE_OK;
    if (fragment->width > 32767u || fragment->height > 32767u ||
        (uint64_t)fragment->width * fragment->height > FE_SFN_IMAGE_MAX_BYTES)
        return FONT_ENGINE_INVALID_FONT;
    if (fragment->type == FONT_ENGINE_SFN_FRAGMENT_BITMAP) {
        row_bytes = (fragment->width + 7u) / 8u;
        required = row_bytes * fragment->height;
    } else {
        required = fragment->width * fragment->height;
    }
    if (fragment->pixel_data_size != required || required > FE_SFN_IMAGE_MAX_BYTES)
        return FONT_ENGINE_INVALID_FONT;
    pixels = (unsigned char *)malloc(required);
    if (pixels == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    status = reader->specialized.sfn.fragment_pixels(font->sfn_view, layer->fragment_id, pixels, required,
                                                     &required);
    if (status != FONT_ENGINE_OK) {
        free(pixels);
        return status;
    }
    status = sfn_image_layer_color(reader, font, layer, foreground, layer_color);
    if (status != FONT_ENGINE_OK) {
        free(pixels);
        return status;
    }
    left = (int)floor((double)layer->x * scale) - origin_x;
    top = (int)floor((double)layer->y * scale) - origin_y;
    right = (int)ceil(((double)layer->x + fragment->width) * scale) - origin_x;
    bottom = (int)ceil(((double)layer->y + fragment->height) * scale) - origin_y;
    for (y = top; y < bottom; ++y) {
        uint32_t source_y;
        if (y < 0 || y >= height)
            continue;
        source_y = (uint32_t)(((double)(y + origin_y) + 0.5) / scale - layer->y);
        if (source_y >= fragment->height)
            source_y = fragment->height - 1u;
        for (x = left; x < right; ++x) {
            uint32_t source_x;
            unsigned char color[4];
            unsigned coverage = 255u;
            if (x < 0 || x >= width)
                continue;
            source_x = (uint32_t)(((double)(x + origin_x) + 0.5) / scale - layer->x);
            if (source_x >= fragment->width)
                source_x = fragment->width - 1u;
            if (fragment->type == FONT_ENGINE_SFN_FRAGMENT_BITMAP) {
                if ((pixels[(size_t)source_y * row_bytes + source_x / 8u] & (1u << (source_x & 7u))) == 0u)
                    continue;
                memcpy(color, layer_color, 4u);
            } else {
                index = pixels[(size_t)source_y * fragment->width + source_x];
                if (index == 254u) {
                    memcpy(color, layer_color, 4u);
                } else if (index < 254u) {
                    FontEngineSfnColor value;
                    if (index >= font->sfn_info.color_count) {
                        free(pixels);
                        return FONT_ENGINE_INVALID_FONT;
                    }
                    status = reader->specialized.sfn.color(font->sfn_view, index, &value);
                    if (status != FONT_ENGINE_OK) {
                        free(pixels);
                        return status;
                    }
                    color[0] = value.red;
                    color[1] = value.green;
                    color[2] = value.blue;
                    color[3] = value.alpha;
                } else {
                    continue;
                }
            }
            sfn_image_blend(rgba + ((size_t)y * (size_t)width + (size_t)x) * 4u, color, coverage);
        }
    }
    free(pixels);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfn_glyph_image(const FontEngineFont *font,
                                                    const FontEngineReaderAbi *reader, uint32_t glyph_id,
                                                    const FontEngineGlyphRenderOptions *options,
                                                    FontEngineGlyphImageInfo *in_out_info,
                                                    unsigned char *rgba, uint32_t capacity)
{
    FontEngineSfnGlyphInfo glyph;
    FontEngineStatus status;
    double scale, left = 0.0, top = 0.0, right, bottom;
    int origin_x, origin_y, width, height;
    uint32_t layer_index, foreground, option_flags = 0u, output_bytes;
    int has_explicit_color = 0;
    if (font == 0 || reader == 0 || font->sfn_view == 0 || in_out_info == 0 ||
        reader->specialized.sfn.glyph == 0 || reader->specialized.sfn.layer == 0 ||
        reader->specialized.sfn.fragment_info == 0 || reader->specialized.sfn.fragment_pixels == 0 ||
        reader->specialized.sfn.fragment_command == 0 || reader->specialized.sfn.color == 0 ||
        (rgba == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (options != 0) {
        if (options->struct_size < FONT_ENGINE_GLYPH_RENDER_OPTIONS_BASE_SIZE ||
            options->version != FONT_ENGINE_ABI_VERSION ||
            (options->flags & ~(FONT_ENGINE_RENDER_HINTED | FONT_ENGINE_RENDER_MONOCHROME |
                                FONT_ENGINE_RENDER_NO_ANTIALIAS |
                                FONT_ENGINE_RENDER_GRAYSCALE |
                                FONT_ENGINE_RENDER_NO_HINTING)) != 0u)
            return FONT_ENGINE_INVALID_ARGUMENT;
        if ((options->flags & FONT_ENGINE_RENDER_HINTED) != 0u)
            return FONT_ENGINE_UNSUPPORTED;
        option_flags = options->flags;
    }
    if (font->face_info.units_per_em <= 0.0 || font->em_size <= 0.0 || font->em_size > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    scale = font->em_size / font->face_info.units_per_em;
    if (!(scale > 0.0) || scale > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&glyph, 0, sizeof(glyph));
    glyph.struct_size = (uint32_t)sizeof(glyph);
    glyph.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.sfn.glyph(font->sfn_view, glyph_id, &glyph);
    if (status != FONT_ENGINE_OK)
        return status;
    right = (double)(glyph.width != 0u ? glyph.width : font->sfn_info.width) * scale;
    bottom = (double)(glyph.height != 0u ? glyph.height : font->sfn_info.height) * scale;
    for (layer_index = 0u; layer_index < glyph.layer_count; ++layer_index) {
        FontEngineSfnLayerInfo layer;
        FontEngineSfnFragmentInfo fragment;
        status = sfn_image_get_layer(reader, font, glyph_id, layer_index, &layer, &fragment);
        if (status != FONT_ENGINE_OK)
            return status;
        if (layer.color_index >= 0)
            has_explicit_color = 1;
        if (fragment.type == FONT_ENGINE_SFN_FRAGMENT_CONTOUR && fragment.command_count != 0u) {
            FontEngineOutlineCommand *commands =
                (FontEngineOutlineCommand *)calloc((size_t)fragment.command_count + 1u, sizeof(*commands));
            double l, t, r, b;
            uint32_t index;
            if (commands == 0)
                return FONT_ENGINE_OUT_OF_MEMORY;
            for (index = 0u; index < fragment.command_count; ++index) {
                FontEngineSfnContourCommand source;
                FontEngineOutlineCommand *target = &commands[index];
                memset(&source, 0, sizeof(source));
                status = reader->specialized.sfn.fragment_command(font->sfn_view, layer.fragment_id, index,
                                                                  &source);
                if (status != FONT_ENGINE_OK)
                    break;
                target->opcode = (FontEngineOutlineOpcode)source.type;
                target->x1 = ((double)source.end_x + layer.x) * scale;
                target->y1 = ((double)source.end_y + layer.y) * scale;
                if (source.type == FONT_ENGINE_SFN_CONTOUR_QUADRATIC ||
                    source.type == FONT_ENGINE_SFN_CONTOUR_CUBIC) {
                    target->x1 = ((double)source.control1_x + layer.x) * scale;
                    target->y1 = ((double)source.control1_y + layer.y) * scale;
                    target->x2 = ((double)source.end_x + layer.x) * scale;
                    target->y2 = ((double)source.end_y + layer.y) * scale;
                }
                if (source.type == FONT_ENGINE_SFN_CONTOUR_CUBIC) {
                    target->x2 = ((double)source.control2_x + layer.x) * scale;
                    target->y2 = ((double)source.control2_y + layer.y) * scale;
                    target->x3 = ((double)source.end_x + layer.x) * scale;
                    target->y3 = ((double)source.end_y + layer.y) * scale;
                }
            }
            if (status == FONT_ENGINE_OK) {
                commands[fragment.command_count].opcode = FONT_ENGINE_OUTLINE_CLOSE;
                status =
                    font_engine_measure_outline(commands, fragment.command_count + 1u, &l, &t, &r, &b);
            }
            free(commands);
            if (status != FONT_ENGINE_OK)
                return status;
            if (l < left)
                left = l;
            if (t < top)
                top = t;
            if (r > right)
                right = r;
            if (b > bottom)
                bottom = b;
        } else if (fragment.type == FONT_ENGINE_SFN_FRAGMENT_BITMAP ||
                   fragment.type == FONT_ENGINE_SFN_FRAGMENT_PIXMAP) {
            double layer_left = (double)layer.x * scale;
            double layer_top = (double)layer.y * scale;
            double layer_right = ((double)layer.x + fragment.width) * scale;
            double layer_bottom = ((double)layer.y + fragment.height) * scale;
            if (layer_left < left)
                left = layer_left;
            if (layer_top < top)
                top = layer_top;
            if (layer_right > right)
                right = layer_right;
            if (layer_bottom > bottom)
                bottom = layer_bottom;
        }
    }
    origin_x = (int)floor(left);
    origin_y = (int)floor(top);
    width = (int)ceil(right) - origin_x;
    height = (int)ceil(bottom) - origin_y;
    if (width < 0 || height < 0 || width > FE_SFN_IMAGE_MAX_EXTENT || height > FE_SFN_IMAGE_MAX_EXTENT ||
        (uint64_t)(uint32_t)width * (uint32_t)height * 4u > FE_SFN_IMAGE_MAX_BYTES)
        return FONT_ENGINE_INVALID_FONT;
    output_bytes = (uint32_t)width * (uint32_t)height * 4u;
    in_out_info->width = width;
    in_out_info->height = height;
    in_out_info->stride = width * 4;
    in_out_info->required_bytes = output_bytes;
    in_out_info->bearing_x = origin_x;
    in_out_info->bearing_y = (int)floor((double)font->sfn_info.baseline * scale) - origin_y;
    in_out_info->pixel_format = has_explicit_color ? FONT_ENGINE_PIXEL_RGBA8_COLOR
                                                   : FONT_ENGINE_PIXEL_RGBA8;
    if (rgba == 0 && capacity == 0u)
        return FONT_ENGINE_OK;
    if (capacity < output_bytes)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    memset(rgba, 0, output_bytes);
    foreground = options == 0 ? 0x000000ffu : options->foreground_rgba;
    layer_index = 0u;
    while (layer_index < glyph.layer_count) {
        FontEngineSfnLayerInfo layer;
        FontEngineSfnFragmentInfo fragment;
        unsigned char color[4];
        status = sfn_image_get_layer(reader, font, glyph_id, layer_index, &layer, &fragment);
        if (status != FONT_ENGINE_OK)
            return status;
        if (fragment.type == FONT_ENGINE_SFN_FRAGMENT_CONTOUR) {
            uint32_t next_layer = layer_index + 1u;
            status = sfn_image_layer_color(reader, font, &layer, foreground, color);
            if (status == FONT_ENGINE_OK)
                status =
                    sfn_image_outline(reader, font, glyph_id, layer_index, glyph.layer_count, &next_layer,
                                      scale, origin_x, origin_y, width, height, rgba, color, option_flags);
            layer_index = next_layer;
        } else if (fragment.type == FONT_ENGINE_SFN_FRAGMENT_BITMAP ||
                   fragment.type == FONT_ENGINE_SFN_FRAGMENT_PIXMAP) {
            status = sfn_image_bitmap(reader, font, &layer, &fragment, scale, origin_x, origin_y, width,
                                      height, rgba, foreground);
            ++layer_index;
        } else {
            status = FONT_ENGINE_OK;
            ++layer_index;
        }
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}
