#include "fontengine/reader/FzxFontReader.h"

#include <stdlib.h>
#include <string.h>

#define FZX_MAX_BYTES (64u * 1024u * 1024u)
#define FZX_MAX_GLYPHS 224u
#define FZX_MAX_DIMENSION 192u

typedef struct FzxGlyph {
    uint32_t codepoint;
    uint32_t bitmap_offset;
    uint32_t bitmap_bytes;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
} FzxGlyph;

struct FontEngineFzxView {
    const unsigned char *bytes;
    uint32_t byte_count;
    FzxGlyph glyphs[FZX_MAX_GLYPHS];
    uint32_t glyph_count;
    int32_t line_height;
    int32_t tracking;
    int32_t maximum_width;
};

static uint16_t read_le16(const unsigned char *bytes)
{
    return (uint16_t)(bytes[0] | ((uint16_t)bytes[1] << 8));
}

static FontEngineStatus open_fzx(const unsigned char *bytes, uint32_t byte_count,
                                    FontEngineFzxView **out_view)
{
    FontEngineFzxView *view;
    uint32_t count, table_end, declared_size, data_end, previous_offset, index, max_width = 0u;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count < 8u || byte_count > FZX_MAX_BYTES || bytes[0] == 0u || bytes[2] < 32u)
        return FONT_ENGINE_INVALID_FONT;
    count = (uint32_t)bytes[2] - 31u;
    table_end = 3u + count * 3u + 2u;
    if (table_end > byte_count)
        return FONT_ENGINE_INVALID_FONT;
    declared_size = read_le16(bytes + table_end - 2u);
    if (declared_size < 2u || declared_size > byte_count - (table_end - 2u))
        return FONT_ENGINE_INVALID_FONT;
    data_end = table_end + declared_size - 2u;
    previous_offset = table_end;
    view = (FontEngineFzxView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->bytes = bytes;
    view->byte_count = byte_count;
    view->glyph_count = count;
    view->line_height = bytes[0];
    view->tracking = bytes[1];
    for (index = 0u; index < count; ++index) {
        uint32_t entry = 3u + index * 3u;
        uint16_t encoded = read_le16(bytes + entry);
        uint32_t start = entry + (encoded & 0x3fffu);
        uint32_t end = index + 1u < count ? (index + 1u) * 3u + 3u + (read_le16(bytes + entry + 3u) & 0x3fffu)
                                          : data_end;
        uint32_t available, row_bytes, height;
        unsigned char metrics;
        FzxGlyph *glyph = &view->glyphs[index];
        if (start < previous_offset || start > data_end || end < start || end > data_end) {
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        previous_offset = start;
        metrics = bytes[entry + 2u];
        glyph->width = (metrics & 0x0fu) + 1u;
        row_bytes = (glyph->width + 7u) / 8u;
        available = end - start;
        if (available % row_bytes != 0u) {
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        height = available / row_bytes;
        if (height > FZX_MAX_DIMENSION) {
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        glyph->codepoint = index + 32u;
        glyph->bitmap_offset = start;
        glyph->bitmap_bytes = available;
        glyph->height = (int32_t)height;
        glyph->bearing_x = -(int32_t)((encoded >> 14) & 3u);
        glyph->bearing_y = view->line_height - (metrics >> 4);
        glyph->advance = glyph->width + view->tracking + glyph->bearing_x;
        if ((uint32_t)glyph->width > max_width)
            max_width = (uint32_t)glyph->width;
    }
    view->maximum_width = (int32_t)max_width;
    *out_view = view;
    return FONT_ENGINE_OK;
}

static void close_fzx(FontEngineFzxView *view)
{
    free(view);
}

static FontEngineStatus fzx_info(const FontEngineFzxView *view, FontEngineFzxInfo *out_info)
{
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->glyph_count = view->glyph_count;
    out_info->line_height = view->line_height;
    out_info->tracking = view->tracking;
    out_info->maximum_width = view->maximum_width;
    return FONT_ENGINE_OK;
}

static FontEngineStatus fzx_glyph(const FontEngineFzxView *view, uint32_t codepoint,
                                     FontEngineFzxGlyphInfo *out_info, unsigned char *pixels,
                                     uint32_t capacity, uint32_t *out_required)
{
    const FzxGlyph *glyph;
    uint32_t required, row_bytes, row, x;
    if (view == 0 || out_info == 0 || out_required == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    if (codepoint < 32u || codepoint >= 32u + view->glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    glyph = &view->glyphs[codepoint - 32u];
    required = (uint32_t)glyph->width * (uint32_t)glyph->height;
    *out_required = required;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->codepoint = codepoint;
    out_info->required_pixel_count = required;
    out_info->width = glyph->width;
    out_info->height = glyph->height;
    out_info->bearing_x = glyph->bearing_x;
    out_info->bearing_y = glyph->bearing_y;
    out_info->advance = glyph->advance;
    if (required == 0u)
        return FONT_ENGINE_OK;
    if (pixels == 0 || capacity < required)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    row_bytes = ((uint32_t)glyph->width + 7u) / 8u;
    for (row = 0u; row < (uint32_t)glyph->height; ++row) {
        const unsigned char *source = view->bytes + glyph->bitmap_offset + row * row_bytes;
        for (x = 0u; x < (uint32_t)glyph->width; ++x)
            pixels[row * (uint32_t)glyph->width + x] = (source[x / 8u] & (0x80u >> (x & 7u))) ? 255u : 0u;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_open_fzx(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineFzxView **out_view)
{
    return open_fzx(bytes, byte_count, out_view);
}

void font_engine_close_fzx(FontEngineFzxView *view)
{
    close_fzx(view);
}

FontEngineStatus font_engine_fzx_info(const FontEngineFzxView *view, FontEngineFzxInfo *out_info)
{
    return fzx_info(view, out_info);
}

FontEngineStatus font_engine_fzx_glyph(const FontEngineFzxView *view, uint32_t codepoint,
                                              FontEngineFzxGlyphInfo *out_info, unsigned char *pixels,
                                              uint32_t capacity, uint32_t *out_required)
{
    return fzx_glyph(view, codepoint, out_info, pixels, capacity, out_required);
}
