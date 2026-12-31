#include "fontengine/reader/WindowsFntReaderInternal.h"

static uint32_t color_word(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
}

static uint32_t color_dword(const unsigned char *p)
{
    return color_word(p) | (color_word(p + 2u) << 16);
}

static int color_range(uint32_t offset, uint32_t length, uint32_t limit)
{
    return offset <= limit && length <= limit - offset;
}

int fe_windows_fnt_validate_color(FontEngineWindowsFntView *view, uint32_t table_offset)
{
    uint32_t i, depth = view->color_depth;
    uint32_t table_end = table_offset + (view->glyph_count + 1u) * 20u;
    uint32_t palette_bytes = depth <= 8u ? (1u << depth) * 4u : 0u;
    if (table_end > view->declared_size)
        return 0;
    if (depth == 4u || depth == 8u || (depth == 1u && view->color_table != 0u)) {
        if (view->color_table < table_end || !color_range(view->color_table, palette_bytes, view->declared_size))
            return 0;
    } else if (view->color_table != 0u) {
        return 0;
    }
    for (i = 0u; i < view->glyph_count; ++i) {
        uint32_t entry = table_offset + i * 20u;
        uint32_t width = color_word(view->bytes + entry);
        uint32_t offset = color_dword(view->bytes + entry + 2u);
        uint32_t height = color_word(view->bytes + entry + 6u);
        int32_t a = (int32_t)color_dword(view->bytes + entry + 8u);
        int32_t b = (int32_t)color_dword(view->bytes + entry + 12u);
        int32_t c = (int32_t)color_dword(view->bytes + entry + 16u);
        uint32_t row, stride, size;
        if (width > 4096u || height > 4096u || b < 0 || offset < view->bits_offset ||
            offset < table_end)
            return 0;
        row = (width * depth + 7u) / 8u;
        /* The DDK requires raster font rows to start on WORD boundaries. */
        stride = (row + 1u) & ~1u;
        size = stride * height;
        if (!color_range(offset, size, view->declared_size))
            return 0;
        if (view->color_table != 0u && size != 0u &&
            offset < view->color_table + palette_bytes && view->color_table < offset + size)
            return 0;
        view->widths[i] = width;
        view->heights[i] = height;
        view->offsets[i] = offset;
        view->strides[i] = stride;
        view->bearings_x[i] = (double)a / 65536.0;
        view->advances[i] = ((double)a + (double)b + (double)c) / 65536.0;
    }
    return 1;
}

void fe_windows_fnt_decode_color(const FontEngineWindowsFntView *view, uint32_t index,
                                 unsigned char *pixels, int rgba)
{
    uint32_t x, y, depth = view->color_depth, width = view->widths[index];
    for (y = 0u; y < view->heights[index]; ++y) {
        const unsigned char *row = view->bytes + view->offsets[index] + y * view->strides[index];
        for (x = 0u; x < width; ++x) {
            uint32_t value, pos = y * width + x;
            const unsigned char *color;
            if (depth == 1u)
                value = (row[x >> 3] >> (7u - (x & 7u))) & 1u;
            else if (depth == 4u)
                value = (row[x >> 1] >> ((x & 1u) ? 0u : 4u)) & 15u;
            else if (depth == 8u)
                value = row[x];
            else
                value = 0u;
            if (!rgba) {
                pixels[pos] = value ? 255u : 0u;
                continue;
            }
            color = depth == 32u ? row + x * 4u : view->bytes + view->color_table + value * 4u;
            pixels[pos * 4u] = color[2];
            pixels[pos * 4u + 1u] = color[1];
            pixels[pos * 4u + 2u] = color[0];
            /* RGBQUAD's reserved byte is not alpha. */
            pixels[pos * 4u + 3u] = 255u;
        }
    }
}

FontEngineStatus font_engine_windows_fnt_glyph_rgba(
    const FontEngineWindowsFntView *view, uint32_t codepoint, FontEngineWindowsFntGlyphInfo *out_info,
    unsigned char *pixels, uint32_t capacity, uint32_t *out_required)
{
    FontEngineStatus status;
    uint32_t count = 0u;
    if (view == 0 || out_required == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (view->color_depth == 0u || (view->color_depth == 1u && view->color_table == 0u))
        return FONT_ENGINE_UNSUPPORTED;
    status = font_engine_windows_fnt_glyph(view, codepoint, out_info, 0, 0u, &count);
    if (status != FONT_ENGINE_BUFFER_TOO_SMALL && status != FONT_ENGINE_OK)
        return status;
    *out_required = count * 4u;
    if (capacity < *out_required || (*out_required != 0u && pixels == 0))
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    if (count != 0u)
        fe_windows_fnt_decode_color(view, codepoint - view->first, pixels, 1);
    return FONT_ENGINE_OK;
}
