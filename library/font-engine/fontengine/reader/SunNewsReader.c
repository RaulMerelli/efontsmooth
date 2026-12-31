#include "fontengine/reader/SunNewsReader.h"
#include "fontengine/reader/SunNewsReaderInternal.h"

#include <stdlib.h>
#include <string.h>

#define SUN_NEWS_MAGIC 0x8c000003u
#define SUN_NEWS_X11_MAGIC 0xbc000000u
#define SUN_NEWS_NEWS11_MAGIC 0x137a2944u
#define SUN_NEWS_VERSION 0x00010000u
#define SUN_NEWS_HEADER_SIZE 80u
#define SUN_NEWS_EXTENDED_HEADER_SIZE 88u
#define SUN_NEWS_GLYPH_RECORD_SIZE 16u
#define SUN_NEWS_GLYPH_HEADER_SIZE 8u
#define SUN_NEWS_MAX_BYTES (64u * 1024u * 1024u)
#define SUN_NEWS_MAX_DIMENSION 4096u
#define SUN_NEWS_MAX_GLYPHS 65536u
#define SUN_NEWS_MAX_STRING_BYTES 1024u

static uint16_t read_be16(const unsigned char *bytes, uint32_t offset)
{
    return (uint16_t)(((uint16_t)bytes[offset] << 8) | bytes[offset + 1u]);
}

static int16_t read_signed_be16(const unsigned char *bytes, uint32_t offset)
{
    const uint16_t value = read_be16(bytes, offset);
    return value < 0x8000u ? (int16_t)value : (int16_t)((int32_t)value - 0x10000);
}

static uint32_t read_be32(const unsigned char *bytes, uint32_t offset)
{
    return ((uint32_t)bytes[offset] << 24) | ((uint32_t)bytes[offset + 1u] << 16) |
           ((uint32_t)bytes[offset + 2u] << 8) | bytes[offset + 3u];
}

static int range_fits(uint64_t offset, uint64_t length, uint32_t byte_count)
{
    return offset <= byte_count && length <= (uint64_t)byte_count - offset;
}

static int compare_u32(const void *left, const void *right)
{
    const uint32_t a = *(const uint32_t *)left;
    const uint32_t b = *(const uint32_t *)right;
    return a < b ? -1 : a > b ? 1 : 0;
}

static int read_string(const unsigned char *bytes, uint32_t byte_count, uint32_t offset,
                       unsigned char *destination, uint32_t capacity, uint32_t *out_length, uint32_t *out_end)
{
    uint32_t end = offset;
    uint32_t length;
    if (offset >= byte_count)
        return 0;
    while (end < byte_count && end - offset <= SUN_NEWS_MAX_STRING_BYTES && bytes[end] != 0u)
        ++end;
    if (end >= byte_count || end - offset > SUN_NEWS_MAX_STRING_BYTES)
        return 0;
    length = end - offset;
    if (length > capacity)
        length = capacity;
    if (length != 0u)
        memcpy(destination, bytes + offset, length);
    *out_length = length;
    *out_end = end + 1u;
    return 1;
}

static void destroy_view(FontEngineSunNewsView *view)
{
    if (view != 0) {
        free(view->glyphs);
        free(view);
    }
}

FontEngineStatus font_engine_open_sun_news(const unsigned char *bytes, uint32_t byte_count,
                                                  FontEngineSunNewsView **out_view)
{
    FontEngineSunNewsView *view;
    uint32_t extended_count = 0u;
    uint32_t name_offset, copyright_offset, table_start, glyph_count, table_end;
    uint32_t metadata_end, record_index, glyphs_found = 0u, unique_count = 0u;
    uint32_t *image_offsets;
    uint64_t extended_table_end = 0u;
    int extended = 0;
    uint64_t total_decoded_bytes = 0u;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count < 4u || byte_count > SUN_NEWS_MAX_BYTES)
        return FONT_ENGINE_INVALID_FONT;
    if (read_be32(bytes, 0u) == SUN_NEWS_NEWS11_MAGIC)
        return font_engine_open_sun_news_11(bytes, byte_count, out_view);
    if (byte_count < SUN_NEWS_HEADER_SIZE)
        return FONT_ENGINE_INVALID_FONT;
    if ((read_be32(bytes, 0u) != SUN_NEWS_MAGIC && read_be32(bytes, 0u) != SUN_NEWS_X11_MAGIC) ||
        read_be32(bytes, 4u) != SUN_NEWS_VERSION)
        return FONT_ENGINE_INVALID_FONT;
    name_offset = read_be32(bytes, 44u);
    copyright_offset = read_be32(bytes, 48u);
    if (byte_count >= SUN_NEWS_EXTENDED_HEADER_SIZE) {
        extended_count = read_be16(bytes, 84u);
        extended_table_end =
            SUN_NEWS_EXTENDED_HEADER_SIZE + (uint64_t)extended_count * SUN_NEWS_GLYPH_RECORD_SIZE;
        if (extended_count != 0u && extended_count <= SUN_NEWS_MAX_GLYPHS &&
            range_fits(SUN_NEWS_EXTENDED_HEADER_SIZE, (uint64_t)extended_count * SUN_NEWS_GLYPH_RECORD_SIZE,
                       byte_count) &&
            copyright_offset == extended_table_end + 4u && copyright_offset < name_offset)
            extended = 1;
    }
    table_start = extended ? SUN_NEWS_EXTENDED_HEADER_SIZE : SUN_NEWS_HEADER_SIZE;
    glyph_count = extended ? extended_count : (uint32_t)read_be16(bytes, 52u) + 1u;
    if (glyph_count == 0u || glyph_count > SUN_NEWS_MAX_GLYPHS ||
        !range_fits(table_start, (uint64_t)glyph_count * SUN_NEWS_GLYPH_RECORD_SIZE, byte_count))
        return FONT_ENGINE_INVALID_FONT;
    table_end = table_start + glyph_count * SUN_NEWS_GLYPH_RECORD_SIZE;
    metadata_end = table_end;
    view = (FontEngineSunNewsView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->glyphs = (SunNewsGlyph *)calloc(glyph_count, sizeof(view->glyphs[0]));
    image_offsets = (uint32_t *)malloc(glyph_count * sizeof(image_offsets[0]));
    if (view->glyphs == 0 || image_offsets == 0) {
        free(image_offsets);
        destroy_view(view);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    if (name_offset != 0u) {
        uint32_t length, end;
        if (name_offset < table_end ||
            !read_string(bytes, byte_count, name_offset, view->name, sizeof(view->name), &length, &end)) {
            free(image_offsets);
            destroy_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        view->name_length = length;
        if (length == 0u) {
            static const unsigned char fallback_name[] = "Sun NeWS bitmap font";
            view->name_length = (uint32_t)sizeof(fallback_name) - 1u;
            memcpy(view->name, fallback_name, view->name_length);
        }
        if (end > metadata_end)
            metadata_end = end;
    } else {
        static const unsigned char fallback_name[] = "Sun NeWS bitmap font";
        view->name_length = (uint32_t)sizeof(fallback_name) - 1u;
        memcpy(view->name, fallback_name, view->name_length);
    }
    if (copyright_offset != 0u) {
        unsigned char ignored[SUN_NEWS_MAX_STRING_BYTES];
        uint32_t ignored_length, end;
        if (copyright_offset < table_end || !read_string(bytes, byte_count, copyright_offset, ignored,
                                                         sizeof(ignored), &ignored_length, &end)) {
            free(image_offsets);
            destroy_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        if (end > metadata_end)
            metadata_end = end;
    }
    for (record_index = 0u; record_index < glyph_count; ++record_index) {
        const uint32_t record_offset = table_start + record_index * SUN_NEWS_GLYPH_RECORD_SIZE;
        const uint32_t image_offset = read_be32(bytes, record_offset + (extended ? 4u : 12u));
        uint32_t row_marker, width, height, row_bytes, minimum_row_bytes;
        uint32_t image_bytes, metric_offset;
        SunNewsGlyph glyph;
        if (image_offset == 0u)
            continue;
        if (image_offset < metadata_end ||
            !range_fits(image_offset, SUN_NEWS_GLYPH_HEADER_SIZE, byte_count)) {
            free(image_offsets);
            destroy_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        row_marker = read_be16(bytes, image_offset);
        width = read_be16(bytes, image_offset + 2u);
        height = read_be16(bytes, image_offset + 4u);
        row_bytes = read_be16(bytes, image_offset + 6u);
        minimum_row_bytes = ((width + 15u) / 16u) * 2u;
        if (width == 0u || width > SUN_NEWS_MAX_DIMENSION || height == 0u ||
            height > SUN_NEWS_MAX_DIMENSION || row_bytes < minimum_row_bytes ||
            row_bytes > ((SUN_NEWS_MAX_DIMENSION + 15u) / 16u) * 2u || (row_bytes & 1u) != 0u ||
            row_marker != (row_bytes == 2u ? 0x2000u : 0x4000u)) {
            free(image_offsets);
            destroy_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        image_bytes = SUN_NEWS_GLYPH_HEADER_SIZE + row_bytes * height;
        if (image_bytes > SUN_NEWS_MAX_BYTES || !range_fits(image_offset, image_bytes, byte_count)) {
            free(image_offsets);
            destroy_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        metric_offset = extended ? 8u : 0u;
        memset(&glyph, 0, sizeof(glyph));
        glyph.codepoint = record_index;
        glyph.bitmap_offset = image_offset + SUN_NEWS_GLYPH_HEADER_SIZE;
        glyph.bitmap_size = row_bytes * height;
        glyph.width = (int32_t)width;
        glyph.height = (int32_t)height;
        glyph.row_bytes = row_bytes;
        glyph.bearing_x = read_signed_be16(bytes, record_offset + metric_offset);
        glyph.advance = read_signed_be16(bytes, record_offset + metric_offset + (extended ? 2u : 4u));
        glyph.bearing_y = read_signed_be16(bytes, record_offset + metric_offset + (extended ? 4u : 2u));
        if (glyph.advance < -(int32_t)SUN_NEWS_MAX_DIMENSION ||
            glyph.advance > (int32_t)SUN_NEWS_MAX_DIMENSION ||
            glyph.bearing_x < -(int32_t)SUN_NEWS_MAX_DIMENSION ||
            glyph.bearing_x > (int32_t)SUN_NEWS_MAX_DIMENSION ||
            glyph.bearing_y < -(int32_t)SUN_NEWS_MAX_DIMENSION ||
            glyph.bearing_y > (int32_t)SUN_NEWS_MAX_DIMENSION) {
            free(image_offsets);
            destroy_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        total_decoded_bytes += (uint64_t)((width + 7u) / 8u) * height;
        if (total_decoded_bytes > SUN_NEWS_MAX_BYTES) {
            free(image_offsets);
            destroy_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        view->glyphs[glyphs_found++] = glyph;
        image_offsets[unique_count++] = image_offset;
    }
    if (glyphs_found == 0u) {
        free(image_offsets);
        destroy_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    qsort(image_offsets, unique_count, sizeof(image_offsets[0]), compare_u32);
    for (record_index = 0u; record_index < glyphs_found; ++record_index) {
        uint32_t next_index;
        const uint32_t image_offset = view->glyphs[record_index].bitmap_offset - SUN_NEWS_GLYPH_HEADER_SIZE;
        for (next_index = 0u; next_index < unique_count && image_offsets[next_index] <= image_offset;
             ++next_index) {
        }
        if ((uint64_t)image_offset + SUN_NEWS_GLYPH_HEADER_SIZE + view->glyphs[record_index].bitmap_size >
            (next_index == unique_count ? byte_count : image_offsets[next_index])) {
            free(image_offsets);
            destroy_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    free(image_offsets);
    view->bytes = bytes;
    view->byte_count = byte_count;
    view->glyph_count = glyphs_found;
    view->layout = extended ? FONT_ENGINE_SUN_NEWS_EXTENDED : FONT_ENGINE_SUN_NEWS_LEGACY;
    view->font_width = read_be16(bytes, 20u);
    view->font_height = read_be16(bytes, 22u);
    view->ascent = read_be16(bytes, 18u);
    view->descent = read_signed_be16(bytes, 36u);
    if (view->descent < 0)
        view->descent = -view->descent;
    if (view->font_width > (int32_t)SUN_NEWS_MAX_DIMENSION ||
        view->font_height > (int32_t)SUN_NEWS_MAX_DIMENSION ||
        view->ascent > (int32_t)SUN_NEWS_MAX_DIMENSION || view->descent > (int32_t)SUN_NEWS_MAX_DIMENSION) {
        destroy_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    for (record_index = 0u; record_index < glyphs_found; ++record_index) {
        if (view->glyphs[record_index].width > view->font_width)
            view->font_width = view->glyphs[record_index].width;
        if (view->glyphs[record_index].height > view->font_height)
            view->font_height = view->glyphs[record_index].height;
        if (view->glyphs[record_index].bearing_y > view->ascent)
            view->ascent = view->glyphs[record_index].bearing_y;
    }
    view->fixed_width = 1u;
    for (record_index = 1u; record_index < glyphs_found; ++record_index) {
        if (view->glyphs[record_index].advance != view->glyphs[0].advance) {
            view->fixed_width = 0u;
            break;
        }
    }
    *out_view = view;
    return FONT_ENGINE_OK;
}

void font_engine_close_sun_news(FontEngineSunNewsView *view)
{
    destroy_view(view);
}

FontEngineStatus font_engine_sun_news_info(const FontEngineSunNewsView *view,
                                                  FontEngineSunNewsInfo *out_info)
{
    FontEngineSunNewsInfo info;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.layout = view->layout;
    info.glyph_count = view->glyph_count;
    info.fixed_width = view->fixed_width;
    info.font_width = view->font_width;
    info.font_height = view->font_height;
    info.ascent = view->ascent;
    info.descent = view->descent;
    info.name_length = view->name_length;
    memcpy(info.name, view->name, view->name_length);
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sun_news_glyph(const FontEngineSunNewsView *view, uint32_t index,
                                                   FontEngineSunNewsGlyphInfo *out_info,
                                                   unsigned char *coverage, uint32_t capacity,
                                                   uint32_t *out_required)
{
    const SunNewsGlyph *glyph;
    FontEngineSunNewsGlyphInfo info;
    uint32_t required, x, y;
    if (view == 0 || out_info == 0 || out_required == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    glyph = &view->glyphs[index];
    required = (uint32_t)glyph->width * (uint32_t)glyph->height;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.codepoint = glyph->codepoint;
    info.required_pixel_count = required;
    info.width = glyph->width;
    info.height = glyph->height;
    info.bearing_x = glyph->bearing_x;
    info.bearing_y = glyph->bearing_y;
    info.advance = glyph->advance;
    *out_info = info;
    *out_required = required;
    if (required == 0u)
        return FONT_ENGINE_OK;
    if (coverage == 0 || capacity < required)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    if (!range_fits(glyph->bitmap_offset, glyph->bitmap_size, view->byte_count))
        return FONT_ENGINE_INVALID_FONT;
    memset(coverage, 0, required);
    for (y = 0u; y < (uint32_t)glyph->height; ++y) {
        for (x = 0u; x < (uint32_t)glyph->width; ++x) {
            const uint32_t source_offset = glyph->bitmap_offset + y * glyph->row_bytes + (x / 16u) * 2u;
            const uint16_t bits = read_be16(view->bytes, source_offset);
            if ((bits & (uint16_t)(0x8000u >> (x & 15u))) != 0u)
                coverage[y * (uint32_t)glyph->width + x] = 255u;
        }
    }
    return FONT_ENGINE_OK;
}
