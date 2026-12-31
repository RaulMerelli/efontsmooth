#include "fontengine/core/FontEngineSfntSbix.h"
#include "fontengine/core/FontEngineSfntMacBitmap.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include "fontengine/reader/FontEngineImage.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SBIX_TAG 0x73626978u
#define SBIX_MAX_IMAGE_BYTES 268435456u
#define SBIX_MAX_STRIKES 1024u
#define SBIX_DUPE_DEPTH_LIMIT 16u

typedef struct SbixBitmap {
    FontEngineImage image;
    int16_t origin_x;
    int16_t origin_y;
    uint16_t ppem;
    uint16_t flags;
} SbixBitmap;

static uint16_t sbix_u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int16_t sbix_s16(const unsigned char *bytes)
{
    return (int16_t)sbix_u16(bytes);
}

static uint32_t sbix_u32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int sbix_range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

static FontEngineStatus sbix_find_strike(const unsigned char *bytes, uint32_t length, uint32_t glyph_count,
                                            uint32_t glyph_id, double target_ppem, uint32_t *out_strike,
                                            uint16_t *out_ppem, uint16_t *out_flags)
{
    uint32_t strike_count, index, best_strike = 0u;
    uint16_t best_ppem = 0u, best_flags = 0u;
    double best_distance = 1.0e100;
    if (length < 8u || sbix_u16(bytes) != 1u)
        return FONT_ENGINE_INVALID_FONT;
    best_flags = sbix_u16(bytes + 2u);
    if ((best_flags & ~3u) != 0u)
        return FONT_ENGINE_INVALID_FONT;
    strike_count = sbix_u32(bytes + 4u);
    if (strike_count == 0u || strike_count > SBIX_MAX_STRIKES || !sbix_range(length, 8u, strike_count * 4u))
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < strike_count; ++index) {
        uint32_t strike = sbix_u32(bytes + 8u + index * 4u);
        uint32_t offsets_size;
        uint16_t ppem;
        double distance;
        if (!sbix_range(length, strike, 4u))
            return FONT_ENGINE_INVALID_FONT;
        ppem = sbix_u16(bytes + strike);
        if (ppem == 0u)
            return FONT_ENGINE_INVALID_FONT;
        if (glyph_count > (0xffffffffu / 4u) - 1u)
            return FONT_ENGINE_INVALID_FONT;
        offsets_size = (glyph_count + 1u) * 4u;
        if (!sbix_range(length, strike + 4u, offsets_size))
            return FONT_ENGINE_INVALID_FONT;
        {
            uint32_t start = sbix_u32(bytes + strike + 4u + glyph_id * 4u);
            uint32_t end = sbix_u32(bytes + strike + 8u + glyph_id * 4u);
            uint32_t data_start = 4u + offsets_size;
            if (start < data_start || end < start || !sbix_range(length, strike, end))
                return FONT_ENGINE_INVALID_FONT;
            /* A strike may omit individual glyphs. Select among those that contain this glyph. */
            if (start == end)
                continue;
        }
        distance = fabs((double)ppem - target_ppem);
        if (distance < best_distance) {
            best_distance = distance;
            best_strike = strike;
            best_ppem = ppem;
        }
    }
    if (best_ppem == 0u)
        return FONT_ENGINE_NOT_FOUND;
    *out_strike = best_strike;
    *out_ppem = best_ppem;
    *out_flags = best_flags;
    return FONT_ENGINE_OK;
}

static FontEngineStatus sbix_read_bitmap(const unsigned char *bytes, uint32_t length, uint32_t strike,
                                            uint32_t glyph_count, uint32_t glyph_id, uint16_t ppem,
                                            uint16_t flags, uint32_t depth, SbixBitmap *out_bitmap)
{
    uint32_t array, data_start, start, end;
    const unsigned char *record;
    uint32_t record_length, graphic_type;
    FontEngineStatus status;
    if (depth > SBIX_DUPE_DEPTH_LIMIT || glyph_id >= glyph_count)
        return FONT_ENGINE_INVALID_FONT;
    array = strike + 4u;
    data_start = 4u + (glyph_count + 1u) * 4u;
    start = sbix_u32(bytes + array + glyph_id * 4u);
    end = sbix_u32(bytes + array + (glyph_id + 1u) * 4u);
    if (start < data_start || end < data_start || start > end || !sbix_range(length, strike, start) ||
        !sbix_range(length, strike, end))
        return FONT_ENGINE_INVALID_FONT;
    if (start == end)
        return FONT_ENGINE_NOT_FOUND;
    if (end - start < 8u)
        return FONT_ENGINE_INVALID_FONT;
    record = bytes + strike + start;
    record_length = end - start;
    out_bitmap->origin_x = sbix_s16(record);
    out_bitmap->origin_y = sbix_s16(record + 2u);
    out_bitmap->ppem = ppem;
    out_bitmap->flags = flags;
    graphic_type = sbix_u32(record + 4u);
    if (graphic_type == 0x64757065u) {
        uint16_t duplicate;
        if (record_length != 10u)
            return FONT_ENGINE_INVALID_FONT;
        duplicate = sbix_u16(record + 8u);
        if (duplicate == glyph_id)
            return FONT_ENGINE_INVALID_FONT;
        status = sbix_read_bitmap(bytes, length, strike, glyph_count, duplicate, ppem, flags, depth + 1u,
                                  out_bitmap);
        if (status == FONT_ENGINE_OK) {
            out_bitmap->origin_x = sbix_s16(record);
            out_bitmap->origin_y = sbix_s16(record + 2u);
        }
        return status;
    }
    status = font_engine_image_decode(graphic_type, record + 8u, record_length - 8u, &out_bitmap->image);
    if (status != FONT_ENGINE_OK)
        return status;
    if ((uint64_t)out_bitmap->image.width * out_bitmap->image.height * 4u > SBIX_MAX_IMAGE_BYTES) {
        font_engine_image_release(&out_bitmap->image);
        return FONT_ENGINE_INVALID_FONT;
    }
    return FONT_ENGINE_OK;
}

static int sbix_round(double value, int32_t *out_value)
{
    double rounded = value >= 0.0 ? floor(value + 0.5) : ceil(value - 0.5);
    if (rounded < -2147483648.0 || rounded > 2147483647.0)
        return 0;
    *out_value = (int32_t)rounded;
    return 1;
}

static void sbix_over(unsigned char *destination, const unsigned char *source)
{
    uint32_t source_alpha = source[3];
    uint32_t destination_alpha = destination[3];
    uint32_t output_alpha = source_alpha + (destination_alpha * (255u - source_alpha) + 127u) / 255u;
    uint32_t channel;
    if (output_alpha == 0u) {
        destination[0] = destination[1] = destination[2] = destination[3] = 0u;
        return;
    }
    for (channel = 0u; channel < 3u; ++channel) {
        uint32_t premultiplied =
            (uint32_t)source[channel] * source_alpha +
            ((uint32_t)destination[channel] * destination_alpha * (255u - source_alpha) + 127u) / 255u;
        destination[channel] = (unsigned char)((premultiplied + output_alpha / 2u) / output_alpha);
    }
    destination[3] = (unsigned char)output_alpha;
}

FontEngineStatus font_engine_sfnt_sbix_glyph_image(FontEngine *engine,
                                                          const FontEngineFont *font,
                                                          uint64_t face_identity, uint32_t glyph_id,
                                                          const FontEngineGlyphRenderOptions *options,
                                                          FontEngineGlyphImageInfo *in_out_info,
                                                          unsigned char *rgba, uint32_t capacity)
{
    const SfntTable *table;
    const unsigned char *bytes;
    uint32_t strike, glyph_count, width, height, stride, output_bytes;
    uint16_t ppem, flags;
    double scale, width_value, height_value, left = 0.0, top = 0.0, right = 0.0, bottom = 0.0;
    int32_t bearing_x, bearing_y, bitmap_bearing_x, bitmap_bearing_y;
    uint32_t bitmap_width, bitmap_height;
    uint32_t outline_count = 0u, x, y;
    FontEngineGlyphImageInfo outline_info;
    unsigned char *outline_rgba = 0;
    SbixBitmap bitmap;
    FontEngineStatus status;
    if (font == 0 || font->sfnt_view == 0 || in_out_info == 0 || (rgba == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    table = fe_sfnt_directory_find(&font->sfnt_view->directory, SBIX_TAG);
    if (table == 0) {
        return FONT_ENGINE_NOT_FOUND;
    }
    bytes = font->sfnt_view->directory.bytes + table->offset;
    glyph_count = font->face_info.glyph_count;
    if (glyph_id >= glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    memset(&bitmap, 0, sizeof(bitmap));
    status = sbix_find_strike(bytes, table->length, glyph_count, glyph_id,
                              font->em_size * font->device_pixels_per_unit, &strike, &ppem, &flags);
    if (status != FONT_ENGINE_OK)
        return status;
    status = sbix_read_bitmap(bytes, table->length, strike, glyph_count, glyph_id, ppem, flags, 0u, &bitmap);
    if (status != FONT_ENGINE_OK)
        return status;
    scale = font->em_size / (double)ppem;
    if (!(scale > 0.0) || scale > 1000000.0 || scale != scale) {
        font_engine_image_release(&bitmap.image);
        return FONT_ENGINE_INVALID_ARGUMENT;
    }
    width_value = bitmap.image.width * scale + 0.5;
    height_value = bitmap.image.height * scale + 0.5;
    if (width_value > 32767.0 || height_value > 32767.0) {
        font_engine_image_release(&bitmap.image);
        return FONT_ENGINE_INVALID_FONT;
    }
    width = bitmap.image.width == 0u ? 0u : (uint32_t)width_value;
    height = bitmap.image.height == 0u ? 0u : (uint32_t)height_value;
    if (bitmap.image.width != 0u && width == 0u)
        width = 1u;
    if (bitmap.image.height != 0u && height == 0u)
        height = 1u;
    if ((uint64_t)width * height * 4u > SBIX_MAX_IMAGE_BYTES) {
        font_engine_image_release(&bitmap.image);
        return FONT_ENGINE_INVALID_FONT;
    }
    status = font_engine_glyph_outline(engine, font, face_identity, glyph_id, 0, 0u, &outline_count);
    if (status == FONT_ENGINE_BUFFER_TOO_SMALL && outline_count != 0u) {
        status =
            font_engine_glyph_bounds(engine, font, face_identity, glyph_id, &left, &top, &right, &bottom);
        if (status != FONT_ENGINE_OK) {
            font_engine_image_release(&bitmap.image);
            return status;
        }
    } else if ((status != FONT_ENGINE_OK && status != FONT_ENGINE_UNSUPPORTED &&
                status != FONT_ENGINE_NOT_FOUND) ||
               outline_count != 0u) {
        font_engine_image_release(&bitmap.image);
        return status == FONT_ENGINE_OK ? FONT_ENGINE_INVALID_FONT : status;
    }
    scale = font->em_size / ppem;
    if (outline_count != 0u) {
        if (!sbix_round(left + (double)bitmap.origin_x * scale, &bearing_x) ||
            !sbix_round(bottom + ((double)bitmap.origin_y + bitmap.image.height) * scale, &bearing_y)) {
            font_engine_image_release(&bitmap.image);
            return FONT_ENGINE_INVALID_FONT;
        }
    } else {
        if (!sbix_round((double)bitmap.origin_x * scale, &bearing_x) ||
            !sbix_round(((double)bitmap.origin_y + bitmap.image.height) * scale, &bearing_y)) {
            font_engine_image_release(&bitmap.image);
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    bitmap_bearing_x = bearing_x;
    bitmap_bearing_y = bearing_y;
    bitmap_width = width;
    bitmap_height = height;
    stride = width * 4u;
    output_bytes = stride * height;
    if ((flags & 2u) != 0u) {
        memset(&outline_info, 0, sizeof(outline_info));
        outline_info.struct_size = sizeof(outline_info);
        outline_info.version = FONT_ENGINE_ABI_VERSION;
        status = font_engine_outline_glyph_image(engine, font, face_identity, glyph_id, options,
                                                     &outline_info, 0, 0u);
        if (status != FONT_ENGINE_OK) {
            font_engine_image_release(&bitmap.image);
            return status;
        }
        if (outline_info.width < 0 || outline_info.height < 0 || outline_info.stride < 0 ||
            (int64_t)outline_info.stride < (int64_t)outline_info.width * 4 ||
            (uint64_t)outline_info.width * (uint32_t)outline_info.height * 4u > SBIX_MAX_IMAGE_BYTES ||
            outline_info.required_bytes !=
                (uint32_t)((uint64_t)(uint32_t)outline_info.stride * (uint32_t)outline_info.height)) {
            font_engine_image_release(&bitmap.image);
            return FONT_ENGINE_INVALID_FONT;
        }
        if (outline_info.required_bytes != 0u) {
            outline_rgba = (unsigned char *)malloc(outline_info.required_bytes);
            if (outline_rgba == 0) {
                font_engine_image_release(&bitmap.image);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
            status =
                font_engine_outline_glyph_image(engine, font, face_identity, glyph_id, options,
                                                    &outline_info, outline_rgba, outline_info.required_bytes);
            if (status != FONT_ENGINE_OK) {
                free(outline_rgba);
                font_engine_image_release(&bitmap.image);
                return status;
            }
        }
        if (outline_info.width != 0 && outline_info.height != 0) {
            int64_t bitmap_left = bearing_x;
            int64_t bitmap_top = bearing_y;
            int64_t outline_left = outline_info.bearing_x;
            int64_t outline_top = outline_info.bearing_y;
            int64_t left_edge = bitmap_left < outline_left ? bitmap_left : outline_left;
            int64_t top_edge = bitmap_top > outline_top ? bitmap_top : outline_top;
            int64_t right_edge = bitmap_left + bitmap_width > outline_left + outline_info.width
                                     ? bitmap_left + bitmap_width
                                     : outline_left + outline_info.width;
            int64_t bottom_edge = bitmap_top - bitmap_height < outline_top - outline_info.height
                                      ? bitmap_top - bitmap_height
                                      : outline_top - outline_info.height;
            uint64_t union_width = (uint64_t)(right_edge - left_edge);
            uint64_t union_height = (uint64_t)(top_edge - bottom_edge);
            if (left_edge < (-2147483647L - 1L) || left_edge > 2147483647L ||
                top_edge < (-2147483647L - 1L) || top_edge > 2147483647L || union_width > 32767u ||
                union_height > 32767u || union_width * union_height * 4u > SBIX_MAX_IMAGE_BYTES) {
                free(outline_rgba);
                font_engine_image_release(&bitmap.image);
                return FONT_ENGINE_INVALID_FONT;
            }
            bearing_x = (int32_t)left_edge;
            bearing_y = (int32_t)top_edge;
            width = (uint32_t)union_width;
            height = (uint32_t)union_height;
            stride = width * 4u;
            output_bytes = stride * height;
        }
    }
    in_out_info->width = (int32_t)width;
    in_out_info->height = (int32_t)height;
    in_out_info->stride = (int32_t)stride;
    in_out_info->required_bytes = output_bytes;
    in_out_info->bearing_x = bearing_x;
    in_out_info->bearing_y = bearing_y;
    in_out_info->pixel_format = FONT_ENGINE_PIXEL_RGBA8_COLOR;
    if (rgba == 0 && capacity == 0u) {
        free(outline_rgba);
        font_engine_image_release(&bitmap.image);
        return FONT_ENGINE_OK;
    }
    if (capacity < output_bytes) {
        free(outline_rgba);
        font_engine_image_release(&bitmap.image);
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    if (output_bytes != 0u)
        memset(rgba, 0, output_bytes);
    {
        uint32_t offset_x = (uint32_t)((int64_t)bitmap_bearing_x - bearing_x);
        uint32_t offset_y = (uint32_t)((int64_t)bearing_y - bitmap_bearing_y);
        for (y = 0u; y < bitmap_height; ++y) {
            uint32_t source_y = (uint32_t)(((uint64_t)y * bitmap.image.height) / bitmap_height);
            for (x = 0u; x < bitmap_width; ++x) {
                uint32_t source_x = (uint32_t)(((uint64_t)x * bitmap.image.width) / bitmap_width);
                unsigned char *destination = rgba + (size_t)(y + offset_y) * stride + (x + offset_x) * 4u;
                memcpy(destination,
                       bitmap.image.rgba + ((size_t)source_y * bitmap.image.width + source_x) * 4u, 4u);
            }
        }
    }
    if (outline_rgba != 0) {
        uint32_t offset_x = (uint32_t)((int64_t)outline_info.bearing_x - bearing_x);
        uint32_t offset_y = (uint32_t)((int64_t)bearing_y - outline_info.bearing_y);
        for (y = 0u; y < (uint32_t)outline_info.height; ++y) {
            for (x = 0u; x < (uint32_t)outline_info.width; ++x) {
                unsigned char *destination = rgba + (size_t)(y + offset_y) * stride + (x + offset_x) * 4u;
                const unsigned char *source =
                    outline_rgba + (size_t)y * (uint32_t)outline_info.stride + x * 4u;
                sbix_over(destination, source);
            }
        }
    }
    free(outline_rgba);
    font_engine_image_release(&bitmap.image);
    return FONT_ENGINE_OK;
}
