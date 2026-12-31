#include "fontengine/core/FontEngineSfntCbdt.h"
#include "fontengine/core/FontEngineSfntCbdtComposite.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include "fontengine/reader/SfntOutline.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define EBDT_TAG 0x45424454u
#define EBLC_TAG 0x45424c43u
#define EBSC_TAG 0x45425343u
#define EBDT_VERSION 0x00020000u

typedef struct EbdtContext {
    const unsigned char *data, *location;
    uint32_t data_length, location_length, depth, ppem_x, ppem_y, *budget;
    double size;
} EbdtContext;

static uint32_t u16(const unsigned char *p) { return ((uint32_t)p[0] << 8) | p[1]; }
static uint32_t u32(const unsigned char *p) { return (u16(p) << 16) | u16(p + 2); }
static int s8(unsigned char n) { return n < 128 ? (int)n : (int)n - 256; }
static int range(uint32_t length, uint32_t offset, uint32_t count)
{
    return offset <= length && count <= length - offset;
}

FontEngineStatus font_engine_sfnt_sbit_bearings(const FontEngineFont *font, uint32_t glyph_id,
                                                       const SbitGlyph *glyph, double *x, double *y)
{
    const FontEngineReaderAbi *reader;
    FontEngineStatus status;
    double advance, origin_y, units;
    int small = glyph->image_format == 1u || glyph->image_format == 2u ||
                glyph->image_format == 8u || glyph->image_format == 17u;
    if ((glyph->flags & ~3u) != 0u || (small && (glyph->flags & 3u) == 0u))
        return FONT_ENGINE_INVALID_FONT;
    if (!small || (glyph->flags & 1u) != 0u) return FONT_ENGINE_OK;
    /* Small vertical metrics store the top bearing first, then the left bearing.
       Convert from the vertical pen to the horizontal outline origin. */
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    units = font->face_info.units_per_em;
    if (!reader || !reader->sfnt_vertical_origin_y || !(units > 0.0))
        return FONT_ENGINE_UNSUPPORTED;
    status = font_engine_sfnt_view_glyph_advance(font->sfnt_view, glyph_id, &advance);
    if (status != FONT_ENGINE_OK) return status;
    status = reader->sfnt_vertical_origin_y(font->sfnt_view, glyph_id, &origin_y);
    if (status == FONT_ENGINE_UNSUPPORTED || status == FONT_ENGINE_NOT_FOUND)
        origin_y = font->face_info.ascent;
    else if (status != FONT_ENGINE_OK) return status;
    {
        double top = *x, left = *y;
        *x = left + advance * 0.5 * glyph->ppem_x / units;
        *y = top + origin_y * glyph->ppem_y / units;
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus decode(EbdtContext *context, SbitGlyph *glyph,
                                   FontEnginePngImage *out, int32_t *bx, int32_t *by);

static FontEngineStatus component(void *opaque, uint32_t id, FontEnginePngImage *out)
{
    EbdtContext *context = (EbdtContext *)opaque, child;
    SbitGlyph glyph;
    int32_t bx, by;
    FontEngineStatus status;
    if (context->depth >= 16u || *context->budget == 0u)
        return FONT_ENGINE_INVALID_FONT;
    status = font_engine_sfnt_sbit_find_at(context->location, context->location_length, id,
                                              context->ppem_x, context->ppem_y, EBDT_VERSION, &glyph);
    if (status != FONT_ENGINE_OK) return status;
    child = *context;
    ++child.depth;
    return decode(&child, &glyph, out, &bx, &by);
}

/* EBSC maps a requested device size to a particular, possibly non-square, strike. */
static FontEngineStatus scaled_strike(const SfntDirectory *dir, EbdtContext *context,
                                       uint32_t glyph_id, SbitGlyph *glyph)
{
    const SfntTable *table = fe_sfnt_directory_find(dir, EBSC_TAG);
    const unsigned char *bytes;
    uint32_t count, i, size;
    if (!table || context->size < 0.5 || context->size > 255.49) return FONT_ENGINE_NOT_FOUND;
    if (table->length < 8u) return FONT_ENGINE_INVALID_FONT;
    bytes = dir->bytes + table->offset;
    if (u32(bytes) != EBDT_VERSION) return FONT_ENGINE_INVALID_FONT;
    count = u32(bytes + 4u);
    if (count > (table->length - 8u) / 28u) return FONT_ENGINE_INVALID_FONT;
    size = (uint32_t)floor(context->size + 0.5);
    for (i = 0u; i < count; ++i) {
        const unsigned char *record = bytes + 8u + i * 28u;
        if (record[24] == size && record[25] == size) {
            if (!record[26] || !record[27]) return FONT_ENGINE_INVALID_FONT;
            return font_engine_sfnt_sbit_find_at(context->location, context->location_length,
                                                      glyph_id, record[26], record[27], EBDT_VERSION, glyph);
        }
    }
    return FONT_ENGINE_NOT_FOUND;
}

static FontEngineStatus decode(EbdtContext *context, SbitGlyph *glyph,
                                   FontEnginePngImage *out, int32_t *bx, int32_t *by)
{
    const unsigned char *record, *metrics, *bits;
    uint32_t format = glyph->image_format, metric_size, width, height, depth, x, y;
    uint32_t bit_count, row_bits, required, mask;
    FontEngineStatus status;
    if (*context->budget == 0u) return FONT_ENGINE_INVALID_FONT;
    --*context->budget;
    if (!range(context->data_length, glyph->image_offset, glyph->image_length))
        return FONT_ENGINE_INVALID_FONT;
    if ((glyph->flags & ~3u) != 0u ||
        (glyph->bit_depth != 1u && glyph->bit_depth != 2u && glyph->bit_depth != 4u && glyph->bit_depth != 8u))
        return FONT_ENGINE_UNSUPPORTED;
    if (format != 1u && format != 2u && format != 5u && format != 6u && format != 7u &&
        format != 8u && format != 9u) return FONT_ENGINE_UNSUPPORTED;
    record = context->data + glyph->image_offset;
    metric_size = format == 5u ? 0u : (format == 1u || format == 2u || format == 8u ? 5u : 8u);
    if (format == 5u) {
        if (glyph->metric_size != 8u || !range(context->location_length, glyph->metric_offset, 8u))
            return FONT_ENGINE_INVALID_FONT;
        metrics = context->location + glyph->metric_offset;
    } else {
        if (glyph->metric_size != 0u || glyph->image_length < metric_size)
            return FONT_ENGINE_INVALID_FONT;
        metrics = record;
    }
    width = metrics[1]; height = metrics[0]; depth = glyph->bit_depth;
    *bx = s8(metrics[2]); *by = s8(metrics[3]);
    if (format == 8u || format == 9u)
        return font_engine_sfnt_cbdt_composite_decode(record, glyph->image_length, (uint16_t)format,
                                                         context, component, out, bx, by);
    row_bits = width * depth;
    if (format == 1u || format == 6u) row_bits = (row_bits + 7u) & ~7u;
    bit_count = row_bits * height;
    required = (bit_count + 7u) / 8u;
    if (required > glyph->image_length - metric_size) return FONT_ENGINE_INVALID_FONT;
    out->width = width; out->height = height; out->rgba = 0;
    if (width == 0u || height == 0u) return FONT_ENGINE_OK;
    out->rgba = (unsigned char *)calloc((size_t)width * height, 4u);
    if (out->rgba == 0) return FONT_ENGINE_OUT_OF_MEMORY;
    bits = record + metric_size;
    mask = (1u << depth) - 1u;
    for (y = 0u; y < height; ++y) for (x = 0u; x < width; ++x) {
        uint32_t bit = y * row_bits + x * depth;
        uint32_t value = (bits[bit / 8u] >> (8u - depth - bit % 8u)) & mask;
        out->rgba[((size_t)y * width + x) * 4u + 3u] = (unsigned char)(value * 255u / mask);
    }
    status = FONT_ENGINE_OK;
    return status;
}

FontEngineStatus font_engine_sfnt_ebdt_glyph_image(
    const FontEngineFont *font, uint32_t glyph_id, const FontEngineGlyphRenderOptions *options,
    FontEngineGlyphImageInfo *info, unsigned char *rgba, uint32_t capacity)
{
    const SfntDirectory *dir;
    const SfntTable *data, *location;
    EbdtContext context;
    SbitGlyph glyph;
    FontEnginePngImage image;
    FontEngineStatus status;
    uint32_t width, height, x, y, budget = 65536u;
    int32_t bx, by;
    uint32_t foreground = options ? options->foreground_rgba : 0x000000ffu;
    double sx, sy, w, h, ox, oy, bearing_x, bearing_y;
    if (!font || !font->sfnt_view || !info || (!rgba && capacity)) return FONT_ENGINE_INVALID_ARGUMENT;
    dir = &font->sfnt_view->directory;
    data = fe_sfnt_directory_find(dir, EBDT_TAG);
    location = fe_sfnt_directory_find(dir, EBLC_TAG);
    if (!data && !location) return FONT_ENGINE_NOT_FOUND;
    if (!data || !location || data->length < 4u || u32(dir->bytes + data->offset) != EBDT_VERSION)
        return FONT_ENGINE_INVALID_FONT;
    context.data = dir->bytes + data->offset; context.data_length = data->length;
    context.location = dir->bytes + location->offset; context.location_length = location->length;
    context.depth = 0u; context.budget = &budget; context.size = font->em_size * font->device_pixels_per_unit;
    status = font_engine_sfnt_sbit_find(context.location, context.location_length, glyph_id,
                                           context.size, EBDT_VERSION, &glyph);
    if (status != FONT_ENGINE_OK && status != FONT_ENGINE_NOT_FOUND) return status;
    if (status != FONT_ENGINE_OK || glyph.ppem_x != context.size || glyph.ppem_y != context.size) {
        SbitGlyph scaled;
        FontEngineStatus scale_status = scaled_strike(dir, &context, glyph_id, &scaled);
        if (scale_status == FONT_ENGINE_OK) { glyph = scaled; status = FONT_ENGINE_OK; }
        else if (scale_status != FONT_ENGINE_NOT_FOUND) return scale_status;
    }
    if (status != FONT_ENGINE_OK) return status;
    context.ppem_x = glyph.ppem_x; context.ppem_y = glyph.ppem_y;
    memset(&image, 0, sizeof(image));
    status = decode(&context, &glyph, &image, &bx, &by);
    if (status != FONT_ENGINE_OK) { font_engine_png_release(&image); return status; }
    bearing_x = bx; bearing_y = by;
    status = font_engine_sfnt_sbit_bearings(font, glyph_id, &glyph, &bearing_x, &bearing_y);
    if (status != FONT_ENGINE_OK) { font_engine_png_release(&image); return status; }
    /* Select the strike in device pixels, but return the image in client units. */
    sx = font->em_size / glyph.ppem_x; sy = font->em_size / glyph.ppem_y;
    w = image.width * sx; h = image.height * sy; ox = bearing_x * sx; oy = bearing_y * sy;
    if (!(w >= 0 && w <= 32767 && h >= 0 && h <= 32767 && ox >= -2147483647.0 && ox <= 2147483647.0 &&
          oy >= -2147483647.0 && oy <= 2147483647.0)) {
        font_engine_png_release(&image); return FONT_ENGINE_INVALID_FONT;
    }
    width = image.width ? (uint32_t)floor(w + .5) : 0u;
    height = image.height ? (uint32_t)floor(h + .5) : 0u;
    if (image.width && !width) width = 1u;
    if (image.height && !height) height = 1u;
    if ((uint64_t)width * height * 4u > 268435456u) {
        font_engine_png_release(&image); return FONT_ENGINE_INVALID_FONT;
    }
    info->width = (int32_t)width; info->height = (int32_t)height; info->stride = (int32_t)(width * 4u);
    info->required_bytes = width * height * 4u; info->pixel_format = FONT_ENGINE_PIXEL_RGBA8;
    info->bearing_x = (int32_t)(ox < 0 ? ceil(ox - .5) : floor(ox + .5));
    info->bearing_y = (int32_t)(oy < 0 ? ceil(oy - .5) : floor(oy + .5));
    if (rgba && capacity < info->required_bytes) status = FONT_ENGINE_BUFFER_TOO_SMALL;
    else if (rgba) for (y = 0u; y < height; ++y) for (x = 0u; x < width; ++x) {
        uint32_t ix = (uint32_t)((uint64_t)x * image.width / width);
        uint32_t iy = (uint32_t)((uint64_t)y * image.height / height);
        uint32_t alpha = image.rgba[((size_t)iy * image.width + ix) * 4u + 3u];
        unsigned char *p = rgba + ((size_t)y * width + x) * 4u;
        if (options && (options->flags & (FONT_ENGINE_RENDER_MONOCHROME | FONT_ENGINE_RENDER_NO_ANTIALIAS)))
            alpha = alpha >= 128u ? 255u : 0u;
        p[0] = (unsigned char)(foreground >> 24); p[1] = (unsigned char)(foreground >> 16);
        p[2] = (unsigned char)(foreground >> 8); p[3] = (unsigned char)((alpha * (foreground & 255u) + 127u) / 255u);
    }
    font_engine_png_release(&image);
    return status;
}
