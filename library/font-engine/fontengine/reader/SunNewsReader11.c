#include "fontengine/reader/SunNewsReader.h"

#include "fontengine/reader/SunNewsReaderInternal.h"

#include <stdlib.h>
#include <string.h>

#define NEWS11_MAGIC 0x137a2944u
#define NEWS11_HEADER_SIZE 44u
#define NEWS11_WGLYPH_SIZE 12u
#define NEWS11_GLYPH_HEADER_SIZE 10u
#define NEWS11_MAX_BYTES (64u * 1024u * 1024u)
#define NEWS11_MAX_DIMENSION 4096u
#define NEWS11_MAX_GLYPHS 32767u
#define NEWS11_MAX_STRING_BYTES 1024u

static uint16_t news11_be16(const unsigned char *bytes, uint32_t offset)
{
    return (uint16_t)(((uint16_t)bytes[offset] << 8) | bytes[offset + 1u]);
}

static int16_t news11_sbe16(const unsigned char *bytes, uint32_t offset)
{
    const uint16_t value = news11_be16(bytes, offset);
    return value < 0x8000u ? (int16_t)value : (int16_t)((int32_t)value - 0x10000);
}

static uint32_t news11_be32(const unsigned char *bytes, uint32_t offset)
{
    return ((uint32_t)bytes[offset] << 24) | ((uint32_t)bytes[offset + 1u] << 16) |
           ((uint32_t)bytes[offset + 2u] << 8) | bytes[offset + 3u];
}

static int news11_fits(uint64_t offset, uint64_t length, uint32_t byte_count)
{
    return offset <= byte_count && length <= (uint64_t)byte_count - offset;
}

static int news11_string(const unsigned char *bytes, uint32_t byte_count, uint32_t offset, unsigned char *out,
                         uint32_t capacity, uint32_t *out_length, uint32_t *out_end)
{
    uint32_t end = offset;
    uint32_t length;
    if (offset >= byte_count)
        return 0;
    while (end < byte_count && end - offset <= NEWS11_MAX_STRING_BYTES && bytes[end] != 0u)
        ++end;
    if (end >= byte_count || end - offset > NEWS11_MAX_STRING_BYTES)
        return 0;
    length = end - offset;
    if (length > capacity)
        length = capacity;
    if (length != 0u)
        memcpy(out, bytes + offset, length);
    *out_length = length;
    *out_end = end + 1u;
    return 1;
}

static int32_t news11_round_16_16(int32_t value)
{
    const int64_t wide = value;
    if (wide < 0)
        return (int32_t)-(((-wide) + 32768) / 65536);
    return (int32_t)((wide + 32768) / 65536);
}

static int news11_compare_u32(const void *left, const void *right)
{
    const uint32_t a = *(const uint32_t *)left;
    const uint32_t b = *(const uint32_t *)right;
    return a < b ? -1 : a > b ? 1 : 0;
}

static void news11_destroy(FontEngineSunNewsView *view)
{
    if (view != 0) {
        free(view->glyphs);
        free(view);
    }
}

FontEngineStatus font_engine_open_sun_news_11(const unsigned char *bytes, uint32_t byte_count,
                                                     FontEngineSunNewsView **out_view)
{
    FontEngineSunNewsView *view;
    uint32_t glyph_count, table_end, metadata_end, name_offset, comment_offset, flags;
    uint32_t i, nonempty = 0u, unique_count = 0u, first_advance = 0u;
    uint32_t *glyph_offsets;
    uint64_t table_bytes;
    int have_advance = 0;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count < NEWS11_HEADER_SIZE || byte_count > NEWS11_MAX_BYTES ||
        news11_be32(bytes, 0u) != NEWS11_MAGIC)
        return FONT_ENGINE_INVALID_FONT;
    flags = news11_be32(bytes, 4u);
    if ((flags >> 24) != 0u || ((flags >> 16) & 0xffu) > 6u)
        return FONT_ENGINE_INVALID_FONT;
    glyph_count = news11_be16(bytes, 40u);
    if (glyph_count == 0u || glyph_count > NEWS11_MAX_GLYPHS)
        return FONT_ENGINE_INVALID_FONT;
    table_bytes = (uint64_t)glyph_count * NEWS11_WGLYPH_SIZE;
    if (!news11_fits(NEWS11_HEADER_SIZE, table_bytes, byte_count))
        return FONT_ENGINE_INVALID_FONT;
    table_end = NEWS11_HEADER_SIZE + (uint32_t)table_bytes;
    metadata_end = table_end;
    name_offset = news11_be32(bytes, 16u);
    comment_offset = news11_be32(bytes, 20u);
    view = (FontEngineSunNewsView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->glyphs = (SunNewsGlyph *)calloc(glyph_count, sizeof(view->glyphs[0]));
    glyph_offsets = (uint32_t *)malloc((size_t)glyph_count * sizeof(glyph_offsets[0]));
    if (view->glyphs == 0 || glyph_offsets == 0) {
        free(glyph_offsets);
        news11_destroy(view);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    view->fixed_width = 1u;
    if (name_offset != 0u) {
        uint32_t length, end;
        if (name_offset < table_end ||
            !news11_string(bytes, byte_count, name_offset, view->name, sizeof(view->name), &length, &end)) {
            free(glyph_offsets);
            news11_destroy(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        view->name_length = length;
        if (end > metadata_end)
            metadata_end = end;
    } else {
        static const unsigned char fallback[] = "Sun NeWS bitmap font";
        view->name_length = (uint32_t)sizeof(fallback) - 1u;
        memcpy(view->name, fallback, view->name_length);
    }
    if (comment_offset != 0u) {
        unsigned char comment[NEWS11_MAX_STRING_BYTES];
        uint32_t length, end;
        if (comment_offset < table_end ||
            !news11_string(bytes, byte_count, comment_offset, comment, sizeof(comment), &length, &end)) {
            free(glyph_offsets);
            news11_destroy(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        if (end > metadata_end)
            metadata_end = end;
    }
    for (i = 0u; i < glyph_count; ++i) {
        const uint32_t record = NEWS11_HEADER_SIZE + i * NEWS11_WGLYPH_SIZE;
        const uint32_t glyph_offset = news11_be32(bytes, record);
        SunNewsGlyph *glyph = &view->glyphs[i];
        const int32_t advance_fixed = (int32_t)news11_be32(bytes, record + 4u);
        glyph->codepoint = i;
        glyph->advance = news11_round_16_16(advance_fixed);
        if (glyph->advance < -(int32_t)NEWS11_MAX_DIMENSION ||
            glyph->advance > (int32_t)NEWS11_MAX_DIMENSION) {
            free(glyph_offsets);
            news11_destroy(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        if (glyph_offset == 0u)
            continue;
        if ((glyph_offset & 1u) != 0u || glyph_offset < metadata_end ||
            !news11_fits(glyph_offset, NEWS11_GLYPH_HEADER_SIZE, byte_count)) {
            free(glyph_offsets);
            news11_destroy(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        {
            const uint32_t length = news11_be16(bytes, glyph_offset);
            const int32_t bearing_x = news11_sbe16(bytes, glyph_offset + 2u);
            const int32_t bearing_y = news11_sbe16(bytes, glyph_offset + 4u);
            const int32_t width = news11_sbe16(bytes, glyph_offset + 6u);
            const int32_t height = news11_sbe16(bytes, glyph_offset + 8u);
            const uint32_t row_bytes = ((uint32_t)width + 15u) / 16u * 2u;
            const uint64_t bitmap_bytes = (uint64_t)row_bytes * (uint32_t)height;
            if (width < 0 || height < 0 || width > (int32_t)NEWS11_MAX_DIMENSION ||
                height > (int32_t)NEWS11_MAX_DIMENSION || length < NEWS11_GLYPH_HEADER_SIZE ||
                bitmap_bytes != length - NEWS11_GLYPH_HEADER_SIZE ||
                !news11_fits(glyph_offset, length, byte_count)) {
                free(glyph_offsets);
                news11_destroy(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            glyph->bitmap_offset = glyph_offset + NEWS11_GLYPH_HEADER_SIZE;
            glyph->bitmap_size = (uint32_t)bitmap_bytes;
            glyph->width = width;
            glyph->height = height;
            glyph->bearing_x = bearing_x;
            glyph->bearing_y = bearing_y;
            glyph->row_bytes = row_bytes;
            if (bearing_x < -(int32_t)NEWS11_MAX_DIMENSION || bearing_x > (int32_t)NEWS11_MAX_DIMENSION ||
                bearing_y < -(int32_t)NEWS11_MAX_DIMENSION || bearing_y > (int32_t)NEWS11_MAX_DIMENSION) {
                free(glyph_offsets);
                news11_destroy(view);
                return FONT_ENGINE_INVALID_FONT;
            }
        }
        glyph_offsets[unique_count++] = glyph_offset;
        ++nonempty;
        if (!have_advance) {
            first_advance = (uint32_t)glyph->advance;
            have_advance = 1;
        } else if (glyph->advance != (int32_t)first_advance) {
            view->fixed_width = 0u;
        }
    }
    if (nonempty == 0u) {
        free(glyph_offsets);
        news11_destroy(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    qsort(glyph_offsets, unique_count, sizeof(glyph_offsets[0]), news11_compare_u32);
    for (i = 0u; i < glyph_count; ++i) {
        const SunNewsGlyph *glyph = &view->glyphs[i];
        const uint32_t glyph_offset = glyph->bitmap_offset - NEWS11_GLYPH_HEADER_SIZE;
        uint32_t next;
        if (glyph->bitmap_size == 0u)
            continue;
        for (next = 0u; next < unique_count && glyph_offsets[next] <= glyph_offset; ++next) {
        }
        if ((uint64_t)glyph_offset + NEWS11_GLYPH_HEADER_SIZE + glyph->bitmap_size >
            (next == unique_count ? byte_count : glyph_offsets[next])) {
            free(glyph_offsets);
            news11_destroy(view);
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    free(glyph_offsets);
    view->bytes = bytes;
    view->byte_count = byte_count;
    view->glyph_count = glyph_count;
    view->layout = FONT_ENGINE_SUN_NEWS_NEWS11;
    view->font_width = news11_sbe16(bytes, 12u);
    view->font_height = news11_sbe16(bytes, 14u);
    view->ascent = news11_sbe16(bytes, 10u);
    view->descent = view->font_height - view->ascent;
    if (view->font_width < 0 || view->font_height < 0 || view->ascent < 0 || view->descent < 0 ||
        view->font_width > (int32_t)NEWS11_MAX_DIMENSION ||
        view->font_height > (int32_t)NEWS11_MAX_DIMENSION || view->ascent > (int32_t)NEWS11_MAX_DIMENSION ||
        view->descent > (int32_t)NEWS11_MAX_DIMENSION) {
        news11_destroy(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    *out_view = view;
    return FONT_ENGINE_OK;
}
