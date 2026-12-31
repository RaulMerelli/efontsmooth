#include "fontengine/core/FontEngineSfntCbdt.h"
#include "fontengine/core/FontEngineSfntCbdtComposite.h"
#include "fontengine/reader/FontEnginePng.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define FE_CBDT_TAG 0x43424454u
#define FE_CBLC_TAG 0x43424c43u
#define FE_CBDT_MAX_STRIKES 1024u
#define FE_CBDT_MAX_IMAGE_BYTES 268435456u

static uint16_t cbdt_u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int32_t cbdt_s8(unsigned char value)
{
    return value < 128u ? (int32_t)value : (int32_t)value - 256;
}

static uint32_t cbdt_u32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
           ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int cbdt_range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

static int cbdt_scaled(double value, int32_t *out_value)
{
    double rounded;
    if (!(value == value) || value < -2147483648.0 || value > 2147483647.0)
        return 0;
    rounded = value >= 0.0 ? floor(value + 0.5) : ceil(value - 0.5);
    if (rounded < -2147483648.0 || rounded > 2147483647.0)
        return 0;
    *out_value = (int32_t)rounded;
    return 1;
}

static int cbdt_index_offsets(const unsigned char *cblc, uint32_t subtable_limit,
                              uint32_t subtable, uint16_t first_glyph, uint16_t last_glyph,
                              uint32_t glyph_id, SbitGlyph *out_glyph)
{
    uint32_t index_format, image_format, image_data_offset;
    uint32_t relative, next_relative, entry_count;
    if (subtable > subtable_limit || !cbdt_range(subtable_limit, subtable, 8u))
        return -1;
    index_format = cbdt_u16(cblc + subtable);
    image_format = cbdt_u16(cblc + subtable + 2u);
    image_data_offset = cbdt_u32(cblc + subtable + 4u);
    if (glyph_id < first_glyph || glyph_id > last_glyph)
        return 0;
    if (index_format == 1u || index_format == 3u) {
        uint32_t unit = index_format == 1u ? 4u : 2u;
        entry_count = (uint32_t)last_glyph - first_glyph + 2u;
        if (entry_count > 32768u || !cbdt_range(subtable_limit, subtable + 8u, entry_count * unit))
            return -1;
        relative = index_format == 1u
                       ? cbdt_u32(cblc + subtable + 8u + (glyph_id - first_glyph) * unit)
                       : cbdt_u16(cblc + subtable + 8u + (glyph_id - first_glyph) * unit);
        next_relative = index_format == 1u
                            ? cbdt_u32(cblc + subtable + 8u + (glyph_id - first_glyph + 1u) * unit)
                            : cbdt_u16(cblc + subtable + 8u + (glyph_id - first_glyph + 1u) * unit);
    } else if (index_format == 2u) {
        if (!cbdt_range(subtable_limit, subtable + 8u, 12u))
            return -1;
        out_glyph->metric_offset = subtable + 12u;
        out_glyph->metric_size = 8u;
        {
            uint64_t image_size = cbdt_u32(cblc + subtable + 8u);
            uint64_t image_start = (uint64_t)(glyph_id - first_glyph) * image_size;
            if (image_start > 0xffffffffu || image_start + image_size > 0xffffffffu)
                return -1;
            relative = (uint32_t)image_start;
            next_relative = (uint32_t)(image_start + image_size);
        }
    } else if (index_format == 4u) {
        uint32_t count, position = 0u;
        if (!cbdt_range(subtable_limit, subtable + 8u, 4u))
            return -1;
        count = cbdt_u32(cblc + subtable + 8u);
        if (count > 65535u || !cbdt_range(subtable_limit, subtable + 12u, (count + 1u) * 4u))
            return -1;
        while (position < count && cbdt_u16(cblc + subtable + 12u + position * 4u) < glyph_id)
            ++position;
        if (position == count || cbdt_u16(cblc + subtable + 12u + position * 4u) != glyph_id)
            return 0;
        relative = cbdt_u16(cblc + subtable + 14u + position * 4u);
        next_relative = cbdt_u16(cblc + subtable + 18u + position * 4u);
    } else if (index_format == 5u) {
        uint32_t count, position;
        if (!cbdt_range(subtable_limit, subtable + 8u, 16u))
            return -1;
        out_glyph->metric_offset = subtable + 12u;
        out_glyph->metric_size = 8u;
        count = cbdt_u32(cblc + subtable + 20u);
        if (count > 65535u || !cbdt_range(subtable_limit, subtable + 24u, count * 2u))
            return -1;
        for (position = 0u; position < count; ++position)
            if (cbdt_u16(cblc + subtable + 24u + position * 2u) == glyph_id)
                break;
        if (position == count)
            return 0;
        {
            uint64_t image_size = cbdt_u32(cblc + subtable + 8u);
            uint64_t image_start = (uint64_t)position * image_size;
            if (image_start > 0xffffffffu || image_start + image_size > 0xffffffffu)
                return -1;
            relative = (uint32_t)image_start;
            next_relative = (uint32_t)(image_start + image_size);
        }
    } else {
        return -1;
    }
    if (next_relative < relative)
        return -1;
    if (relative > 0xffffffffu - image_data_offset)
        return -1;
    out_glyph->image_offset = image_data_offset + relative;
    out_glyph->image_length = next_relative - relative;
    out_glyph->image_format = image_format;
    return out_glyph->image_length == 0u ? 0 : 1;
}

static FontEngineStatus sbit_at_record(const unsigned char *cblc, uint32_t cblc_length,
                                         uint32_t glyph_id, uint32_t strike, SbitGlyph *out_glyph)
{
    uint32_t list_offset, list_size, count, index;
    int status;
    memset(out_glyph, 0, sizeof(*out_glyph));
    list_offset = cbdt_u32(cblc + strike);
    list_size = cbdt_u32(cblc + strike + 4u);
    count = cbdt_u32(cblc + strike + 8u);
    if (count > 65535u || count * 8u > list_size || !cbdt_range(cblc_length, list_offset, list_size) ||
        !cbdt_range(cblc_length, list_offset, count * 8u))
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < count; ++index) {
        uint32_t record = list_offset + index * 8u;
        uint16_t first = cbdt_u16(cblc + record);
        uint16_t last = cbdt_u16(cblc + record + 2u);
        uint32_t subtable;
        if (last < first)
            return FONT_ENGINE_INVALID_FONT;
        if (glyph_id < first || glyph_id > last)
            continue;
        {
            uint32_t subtable_relative = cbdt_u32(cblc + record + 4u);
            uint32_t subtable_start = list_offset + count * 8u;
            uint32_t list_end = list_offset + list_size;
            if (subtable_relative > list_size || list_offset > 0xffffffffu - subtable_relative)
                return FONT_ENGINE_INVALID_FONT;
            subtable = list_offset + subtable_relative;
            if (subtable < subtable_start || subtable >= list_end)
                return FONT_ENGINE_INVALID_FONT;
            status = cbdt_index_offsets(cblc, list_end, subtable,
                                       first, last, glyph_id, out_glyph);
        }
        if (status < 0)
            return FONT_ENGINE_INVALID_FONT;
        if (status == 0)
            return FONT_ENGINE_NOT_FOUND;
        out_glyph->ppem_x = cblc[strike + 44u];
        out_glyph->ppem_y = cblc[strike + 45u];
        out_glyph->bit_depth = cblc[strike + 46u];
        out_glyph->flags = cblc[strike + 47u];
        return FONT_ENGINE_OK;
    }
    return FONT_ENGINE_NOT_FOUND;
}

static FontEngineStatus sbit_find(const unsigned char *data, uint32_t length, uint32_t glyph_id,
                                     double size, uint32_t requested_x, uint32_t requested_y,
                                     uint32_t version, SbitGlyph *out)
{
    uint32_t count, i;
    double best = 1.0e100;
    int found = 0;
    if (length < 8u || cbdt_u32(data) != version) return FONT_ENGINE_INVALID_FONT;
    count = cbdt_u32(data + 4u);
    if (!count || count > FE_CBDT_MAX_STRIKES || !cbdt_range(length, 8u, count * 48u))
        return FONT_ENGINE_INVALID_FONT;
    for (i = 0u; i < count; ++i) {
        uint32_t record = 8u + i * 48u, x = data[record + 44u], y = data[record + 45u];
        SbitGlyph candidate;
        FontEngineStatus status;
        double distance;
        if (!x || !y) return FONT_ENGINE_INVALID_FONT;
        if (requested_x && (x != requested_x || y != requested_y)) continue;
        if (glyph_id < cbdt_u16(data + record + 40u) || glyph_id > cbdt_u16(data + record + 42u)) continue;
        distance = fabs((double)y - size);
        if (distance >= best) continue;
        status = sbit_at_record(data, length, glyph_id, record, &candidate);
        if (status == FONT_ENGINE_NOT_FOUND) continue;
        if (status != FONT_ENGINE_OK) return status;
        *out = candidate;
        best = distance;
        found = 1;
    }
    return found ? FONT_ENGINE_OK : FONT_ENGINE_NOT_FOUND;
}

FontEngineStatus font_engine_sfnt_sbit_find(const unsigned char *location, uint32_t length,
                                                   uint32_t glyph_id, double em_size, uint32_t version,
                                                   SbitGlyph *out_glyph)
{
    return sbit_find(location, length, glyph_id, em_size, 0u, 0u, version, out_glyph);
}

FontEngineStatus font_engine_sfnt_sbit_find_at(const unsigned char *location, uint32_t length,
                                                      uint32_t glyph_id, uint32_t ppem_x, uint32_t ppem_y,
                                                      uint32_t version, SbitGlyph *out_glyph)
{
    if (!ppem_x || !ppem_y) return FONT_ENGINE_INVALID_ARGUMENT;
    return sbit_find(location, length, glyph_id, (double)ppem_y, ppem_x, ppem_y, version, out_glyph);
}

typedef struct CbdtDecodeContext {
    const unsigned char *cbdt;
    uint32_t cbdt_length;
    const unsigned char *cblc;
    uint32_t cblc_length;
    uint32_t depth, ppem_x, ppem_y;
} CbdtDecodeContext;

static FontEngineStatus cbdt_decode(const unsigned char *cbdt, uint32_t cbdt_length,
                                       const unsigned char *cblc, uint32_t cblc_length,
                                       SbitGlyph *glyph, uint32_t depth,
                                       FontEnginePngImage *out_image,
                                       int32_t *out_bearing_x, int32_t *out_bearing_y);

static FontEngineStatus cbdt_decode_component(void *opaque, uint32_t glyph_id,
                                                 FontEnginePngImage *out_image)
{
    CbdtDecodeContext *context = (CbdtDecodeContext *)opaque;
    SbitGlyph glyph;
    int32_t bearing_x, bearing_y;
    FontEngineStatus status;
    if (context == 0 || out_image == 0 || context->depth >= 16u)
        return FONT_ENGINE_INVALID_FONT;
    status = font_engine_sfnt_sbit_find_at(context->cblc, context->cblc_length, glyph_id,
                                               context->ppem_x, context->ppem_y, 0x00030000u, &glyph);
    if (status != FONT_ENGINE_OK)
        return status;
    if ((glyph.flags & ~3u) != 0u || glyph.bit_depth != 32u)
        return FONT_ENGINE_UNSUPPORTED;
    status = cbdt_decode(context->cbdt, context->cbdt_length, context->cblc,
                         context->cblc_length, &glyph, context->depth + 1u,
                         out_image, &bearing_x, &bearing_y);
    if (status != FONT_ENGINE_OK)
        font_engine_png_release(out_image);
    return status;
}

static FontEngineStatus cbdt_decode(const unsigned char *cbdt, uint32_t cbdt_length,
                                       const unsigned char *cblc, uint32_t cblc_length,
                                       SbitGlyph *glyph, uint32_t depth,
                                       FontEnginePngImage *out_image,
                                       int32_t *out_bearing_x, int32_t *out_bearing_y)
{
    const unsigned char *record;
    uint32_t metrics_size, data_length, data_offset;
    uint16_t image_format;
    FontEngineStatus status;
    if (cbdt_length < 4u || cbdt_u32(cbdt) != 0x00030000u ||
        !cbdt_range(cbdt_length, glyph->image_offset, glyph->image_length))
        return FONT_ENGINE_INVALID_FONT;
    image_format = (uint16_t)glyph->image_format;
    record = cbdt + glyph->image_offset;
    metrics_size = image_format == 1u || image_format == 2u || image_format == 8u || image_format == 17u
                       ? 5u
                       : image_format == 6u || image_format == 7u || image_format == 9u || image_format == 18u
                             ? 8u
                             : 0u;
    if (image_format != 1u && image_format != 2u && image_format != 5u &&
        image_format != 6u && image_format != 7u && image_format != 8u &&
        image_format != 9u && image_format != 17u && image_format != 18u &&
        image_format != 19u)
        return FONT_ENGINE_UNSUPPORTED;
    if (image_format == 5u || image_format == 19u) {
        if (glyph->metric_size != 8u || !cbdt_range(cblc_length, glyph->metric_offset, 8u))
            return FONT_ENGINE_INVALID_FONT;
        record = cbdt + glyph->image_offset;
        metrics_size = 0u;
    } else if (glyph->metric_size != 0u) {
        return FONT_ENGINE_INVALID_FONT;
    }
    if (image_format == 1u || image_format == 2u || image_format == 8u || image_format == 17u) {
        if (glyph->image_length < 5u)
            return FONT_ENGINE_INVALID_FONT;
        glyph->bitmap_height = record[0];
        glyph->bitmap_width = record[1];
        *out_bearing_x = cbdt_s8(record[2]);
        *out_bearing_y = cbdt_s8(record[3]);
    } else if (image_format == 6u || image_format == 7u || image_format == 9u ||
               image_format == 18u) {
        if (glyph->image_length < 8u)
            return FONT_ENGINE_INVALID_FONT;
        glyph->bitmap_height = record[0];
        glyph->bitmap_width = record[1];
        *out_bearing_x = cbdt_s8(record[2]);
        *out_bearing_y = cbdt_s8(record[3]);
    } else if (image_format == 5u || image_format == 19u) {
        const unsigned char *metrics = cblc + glyph->metric_offset;
        glyph->bitmap_height = metrics[0];
        glyph->bitmap_width = metrics[1];
        *out_bearing_x = cbdt_s8(metrics[2]);
        *out_bearing_y = cbdt_s8(metrics[3]);
    }
    if (image_format == 8u || image_format == 9u) {
        CbdtDecodeContext context;
        if (glyph->bit_depth != 32u || depth >= 16u)
            return FONT_ENGINE_UNSUPPORTED;
        context.cbdt = cbdt;
        context.cbdt_length = cbdt_length;
        context.cblc = cblc;
        context.cblc_length = cblc_length;
        context.ppem_x = glyph->ppem_x;
        context.ppem_y = glyph->ppem_y;
        context.depth = depth;
        return font_engine_sfnt_cbdt_composite_decode(
            record, glyph->image_length, image_format, &context, cbdt_decode_component,
            out_image, out_bearing_x, out_bearing_y);
    }
    if (image_format == 1u || image_format == 2u || image_format == 5u ||
        image_format == 6u || image_format == 7u) {
        uint64_t expected = (uint64_t)glyph->bitmap_width * glyph->bitmap_height * 4u;
        uint32_t pixel;
        if (glyph->bit_depth != 32u || expected == 0u || expected > FE_CBDT_MAX_IMAGE_BYTES ||
            expected != glyph->image_length - metrics_size)
            return FONT_ENGINE_INVALID_FONT;
        out_image->width = glyph->bitmap_width;
        out_image->height = glyph->bitmap_height;
        out_image->rgba = (unsigned char *)malloc((size_t)expected);
        if (out_image->rgba == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        for (pixel = 0u; pixel < (uint32_t)(expected / 4u); ++pixel) {
            const unsigned char *source = record + metrics_size + pixel * 4u;
            unsigned char *destination = out_image->rgba + pixel * 4u;
            unsigned int alpha = source[3];
            unsigned int red = alpha == 0u ? 0u : ((unsigned int)source[2] * 255u + alpha / 2u) / alpha;
            unsigned int green = alpha == 0u ? 0u : ((unsigned int)source[1] * 255u + alpha / 2u) / alpha;
            unsigned int blue = alpha == 0u ? 0u : ((unsigned int)source[0] * 255u + alpha / 2u) / alpha;
            destination[0] = (unsigned char)(red > 255u ? 255u : red);
            destination[1] = (unsigned char)(green > 255u ? 255u : green);
            destination[2] = (unsigned char)(blue > 255u ? 255u : blue);
            destination[3] = (unsigned char)alpha;
        }
        return FONT_ENGINE_OK;
    }
    if (glyph->image_length < metrics_size + 4u)
        return FONT_ENGINE_INVALID_FONT;
    if (image_format == 19u) {
        const unsigned char *metrics;
        if (!cbdt_range(cblc_length, glyph->metric_offset, glyph->metric_size))
            return FONT_ENGINE_INVALID_FONT;
        metrics = cblc + glyph->metric_offset;
        glyph->bitmap_height = metrics[0];
        glyph->bitmap_width = metrics[1];
        *out_bearing_x = cbdt_s8(metrics[2]);
        *out_bearing_y = cbdt_s8(metrics[3]);
    }
    data_length = cbdt_u32(record + metrics_size);
    data_offset = glyph->image_offset + metrics_size + 4u;
    if (data_length == 0u || data_length != glyph->image_length - metrics_size - 4u ||
        !cbdt_range(cbdt_length, data_offset, data_length))
        return FONT_ENGINE_INVALID_FONT;
    status = font_engine_png_decode(cbdt + data_offset, data_length, out_image);
    if (status == FONT_ENGINE_OK &&
        (out_image->width != glyph->bitmap_width || out_image->height != glyph->bitmap_height)) {
        font_engine_png_release(out_image);
        return FONT_ENGINE_INVALID_FONT;
    }
    return status;
}

FontEngineStatus font_engine_sfnt_cbdt_glyph_image(
    const FontEngineFont *font, uint64_t face_identity, uint32_t glyph_id,
    FontEngineGlyphImageInfo *in_out_info, unsigned char *rgba, uint32_t capacity)
{
    const SfntTable *cblc_table, *cbdt_table;
    const unsigned char *cblc, *cbdt;
    SbitGlyph glyph;
    FontEnginePngImage image;
    FontEngineStatus status;
    uint32_t width, height, stride, output_bytes, x, y;
    int32_t bearing_x, bearing_y;
    double scale_x, scale_y, scaled_width, scaled_height, bx, by;
    if (font == 0 || font->sfnt_view == 0 || in_out_info == 0 ||
        (rgba == 0 && capacity != 0u) || face_identity != font->face_identity)
        return FONT_ENGINE_INVALID_ARGUMENT;
    cblc_table = fe_sfnt_directory_find(&font->sfnt_view->directory, FE_CBLC_TAG);
    cbdt_table = fe_sfnt_directory_find(&font->sfnt_view->directory, FE_CBDT_TAG);
    if (cblc_table == 0 && cbdt_table == 0)
        return FONT_ENGINE_NOT_FOUND;
    if (cblc_table == 0 || cbdt_table == 0)
        return FONT_ENGINE_INVALID_FONT;
    cblc = font->sfnt_view->directory.bytes + cblc_table->offset;
    cbdt = font->sfnt_view->directory.bytes + cbdt_table->offset;
    status = font_engine_sfnt_sbit_find(cblc, cblc_table->length, glyph_id,
                                           font->em_size * font->device_pixels_per_unit, 0x00030000u, &glyph);
    if (status != FONT_ENGINE_OK)
        return status;
    if ((glyph.flags & ~3u) != 0u)
        return FONT_ENGINE_INVALID_FONT;
    if (glyph.bit_depth != 32u)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&image, 0, sizeof(image));
    status = cbdt_decode(cbdt, cbdt_table->length, cblc, cblc_table->length, &glyph,
                         0u, &image, &bearing_x, &bearing_y);
    if (status != FONT_ENGINE_OK)
        return status;
    bx = bearing_x;
    by = bearing_y;
    status = font_engine_sfnt_sbit_bearings(font, glyph_id, &glyph, &bx, &by);
    if (status != FONT_ENGINE_OK) {
        font_engine_png_release(&image);
        return status;
    }
    scale_x = font->em_size / glyph.ppem_x;
    scale_y = font->em_size / glyph.ppem_y;
    scaled_width = (double)image.width * scale_x + 0.5;
    scaled_height = (double)image.height * scale_y + 0.5;
    if (!(scale_x > 0.0) || !(scale_y > 0.0) || scale_x > 1000000.0 ||
        scale_y > 1000000.0 || scaled_width > 32767.0 || scaled_height > 32767.0 ||
        !cbdt_scaled(bx * scale_x, &bearing_x) ||
        !cbdt_scaled(by * scale_y, &bearing_y)) {
        font_engine_png_release(&image);
        return FONT_ENGINE_INVALID_FONT;
    }
    width = image.width == 0u ? 0u : (uint32_t)scaled_width;
    height = image.height == 0u ? 0u : (uint32_t)scaled_height;
    if (image.width != 0u && width == 0u)
        width = 1u;
    if (image.height != 0u && height == 0u)
        height = 1u;
    stride = width * 4u;
    if ((uint64_t)stride * height > FE_CBDT_MAX_IMAGE_BYTES) {
        font_engine_png_release(&image);
        return FONT_ENGINE_INVALID_FONT;
    }
    output_bytes = stride * height;
    in_out_info->width = (int32_t)width;
    in_out_info->height = (int32_t)height;
    in_out_info->stride = (int32_t)stride;
    in_out_info->required_bytes = output_bytes;
    in_out_info->bearing_x = bearing_x;
    in_out_info->bearing_y = bearing_y;
    in_out_info->pixel_format = FONT_ENGINE_PIXEL_RGBA8_COLOR;
    if (rgba == 0 && capacity == 0u) {
        font_engine_png_release(&image);
        return FONT_ENGINE_OK;
    }
    if (capacity < output_bytes) {
        font_engine_png_release(&image);
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    for (y = 0u; y < height; ++y) {
        uint32_t source_y = (uint32_t)(((uint64_t)y * image.height) / height);
        for (x = 0u; x < width; ++x) {
            uint32_t source_x = (uint32_t)(((uint64_t)x * image.width) / width);
            memcpy(rgba + (size_t)y * stride + x * 4u,
                   image.rgba + ((size_t)source_y * image.width + source_x) * 4u, 4u);
        }
    }
    font_engine_png_release(&image);
    return FONT_ENGINE_OK;
}
