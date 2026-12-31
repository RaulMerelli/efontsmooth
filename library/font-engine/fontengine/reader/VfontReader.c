#include "fontengine/reader/VfontReader.h"

#include <stdlib.h>
#include <string.h>

#define VFONT_HEADER_SIZE 10u
#define VFONT_GLYPH_COUNT 256u
#define VFONT_DISPATCH_SIZE 10u
#define VFONT_BITMAP_OFFSET (VFONT_HEADER_SIZE + VFONT_GLYPH_COUNT * VFONT_DISPATCH_SIZE)
#define VFONT_MAX_BYTES (64u * 1024u * 1024u)
#define VFONT_MAX_DIMENSION 4096u

typedef struct VfontGlyph {
    uint32_t codepoint;
    uint32_t bitmap_offset;
    uint32_t byte_count;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
} VfontGlyph;

struct FontEngineVfontView {
    const unsigned char *bytes;
    uint32_t byte_count;
    VfontGlyph glyphs[VFONT_GLYPH_COUNT];
    uint32_t glyph_count;
    uint32_t declared_bitmap_bytes;
    uint32_t big_endian;
    int32_t maximum_width;
    int32_t maximum_height;
    int32_t ascent;
    int32_t descent;
};

static uint16_t read16(const unsigned char *bytes, int big_endian)
{
    return big_endian ? (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1])
                      : (uint16_t)(bytes[0] | ((uint16_t)bytes[1] << 8));
}

static int32_t read_signed16(const unsigned char *bytes, int big_endian)
{
    return (int16_t)read16(bytes, big_endian);
}

static int32_t read_signed8(unsigned char value)
{
    return value < 128u ? value : (int32_t)value - 256;
}

static FontEngineStatus open_vfont(const unsigned char *bytes, uint32_t byte_count,
                                      FontEngineVfontView **out_view)
{
    FontEngineVfontView *view;
    uint32_t index;
    int big_endian;

    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count < VFONT_BITMAP_OFFSET || byte_count > VFONT_MAX_BYTES ||
        !((bytes[0] == 0x01u && bytes[1] == 0x1eu) || (bytes[0] == 0x1eu && bytes[1] == 0x01u)))
        return FONT_ENGINE_INVALID_FONT;
    big_endian = bytes[0] == 0x01u;
    view = (FontEngineVfontView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->bytes = bytes;
    view->byte_count = byte_count;
    view->big_endian = (uint32_t)big_endian;
    for (index = 0u; index < VFONT_GLYPH_COUNT; ++index)
        view->glyphs[index].codepoint = 0xffffffffu;
    view->declared_bitmap_bytes = read16(bytes + 2u, big_endian);
    if (view->declared_bitmap_bytes > byte_count - VFONT_BITMAP_OFFSET) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    for (index = 0u; index < VFONT_GLYPH_COUNT; ++index) {
        const unsigned char *record = bytes + VFONT_HEADER_SIZE + index * VFONT_DISPATCH_SIZE;
        uint32_t address = read16(record, big_endian);
        int32_t byte_count_glyph = read_signed16(record + 2u, big_endian);
        int32_t up = read_signed8(record[4]);
        int32_t down = read_signed8(record[5]);
        int32_t left = read_signed8(record[6]);
        int32_t right = read_signed8(record[7]);
        int32_t advance = read_signed16(record + 8u, big_endian);
        int32_t width = left + right;
        int32_t height = up + down;
        VfontGlyph *glyph = &view->glyphs[index];

        if (byte_count_glyph < 0 || address > view->declared_bitmap_bytes ||
            (uint32_t)byte_count_glyph > view->declared_bitmap_bytes - address || height < 0 ||
            (uint32_t)height > VFONT_MAX_DIMENSION || width < 0 || (uint32_t)width > VFONT_MAX_DIMENSION) {
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        if (byte_count_glyph == 0) {
            if (width != 0 || height != 0) {
                free(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            if (advance == 0)
                continue;
        } else if (width == 0 || height == 0 ||
                   (uint32_t)byte_count_glyph != ((uint32_t)width + 7u) / 8u * (uint32_t)height) {
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        glyph->codepoint = index;
        glyph->bitmap_offset = address;
        glyph->byte_count = (uint32_t)byte_count_glyph;
        glyph->width = width;
        glyph->height = height;
        glyph->bearing_x = -left;
        glyph->bearing_y = up;
        glyph->advance = advance;
        ++view->glyph_count;
        if (width > view->maximum_width)
            view->maximum_width = width;
        if (height > view->maximum_height)
            view->maximum_height = height;
        if (up > view->ascent)
            view->ascent = up;
        if (down > view->descent)
            view->descent = down;
    }
    if (view->glyph_count == 0u) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    *out_view = view;
    return FONT_ENGINE_OK;
}

static void close_vfont(FontEngineVfontView *view)
{
    free(view);
}

static FontEngineStatus vfont_info(const FontEngineVfontView *view, FontEngineVfontInfo *out_info)
{
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->glyph_count = view->glyph_count;
    out_info->big_endian = view->big_endian;
    out_info->maximum_width = view->maximum_width;
    out_info->maximum_height = view->maximum_height;
    out_info->ascent = view->ascent;
    out_info->descent = view->descent;
    return FONT_ENGINE_OK;
}

static FontEngineStatus vfont_glyph(const FontEngineVfontView *view, uint32_t codepoint,
                                       FontEngineVfontGlyphInfo *out_info, unsigned char *pixels,
                                       uint32_t capacity, uint32_t *out_required)
{
    const VfontGlyph *glyph;
    uint32_t row, x;
    if (view == 0 || out_info == 0 || out_required == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    if (codepoint >= VFONT_GLYPH_COUNT || view->glyphs[codepoint].codepoint != codepoint)
        return FONT_ENGINE_NOT_FOUND;
    glyph = &view->glyphs[codepoint];
    *out_required = (uint32_t)(glyph->width * glyph->height);
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->codepoint = codepoint;
    out_info->required_pixel_count = *out_required;
    out_info->width = glyph->width;
    out_info->height = glyph->height;
    out_info->bearing_x = glyph->bearing_x;
    out_info->bearing_y = glyph->bearing_y;
    out_info->advance = glyph->advance;
    if (*out_required == 0u)
        return FONT_ENGINE_OK;
    if (pixels == 0 || capacity < *out_required)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    for (row = 0u; row < (uint32_t)glyph->height; ++row) {
        const unsigned char *source = view->bytes + VFONT_BITMAP_OFFSET + glyph->bitmap_offset +
                                      row * (((uint32_t)glyph->width + 7u) / 8u);
        for (x = 0u; x < (uint32_t)glyph->width; ++x)
            pixels[row * (uint32_t)glyph->width + x] = (source[x / 8u] & (0x80u >> (x & 7u))) ? 255u : 0u;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_open_vfont(const unsigned char *bytes, uint32_t byte_count,
                                               FontEngineVfontView **out_view)
{
    return open_vfont(bytes, byte_count, out_view);
}

void font_engine_close_vfont(FontEngineVfontView *view)
{
    close_vfont(view);
}

FontEngineStatus font_engine_vfont_info(const FontEngineVfontView *view,
                                               FontEngineVfontInfo *out_info)
{
    return vfont_info(view, out_info);
}

FontEngineStatus font_engine_vfont_glyph(const FontEngineVfontView *view, uint32_t codepoint,
                                                FontEngineVfontGlyphInfo *out_info, unsigned char *pixels,
                                                uint32_t capacity, uint32_t *out_required)
{
    return vfont_glyph(view, codepoint, out_info, pixels, capacity, out_required);
}
