#include "fontengine/reader/BdfFontReaderInternal.h"

#include <string.h>

void font_engine_close_bdf(FontEngineBdfView *view)
{
    fe_bdf_release_view(view);
}

FontEngineStatus font_engine_bdf_info(const FontEngineBdfView *view, FontEngineBdfInfo *out_info)
{
    if (view == 0 || out_info == 0 || out_info->struct_size < FONT_ENGINE_BDF_INFO_V1_SIZE)
        return FONT_ENGINE_INVALID_ARGUMENT;
    {
        uint32_t caller_size = out_info->struct_size;
        uint32_t size = caller_size < sizeof(*out_info) ? caller_size : (uint32_t)sizeof(*out_info);
        memset(out_info, 0, size);
        out_info->struct_size = size;
        if (size >= sizeof(*out_info))
            out_info->bits_per_pixel = view->bits_per_pixel;
    }
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->glyph_count = view->glyph_count;
    out_info->cell_width = view->cell_width;
    out_info->cell_height = view->cell_height;
    out_info->ascent = view->ascent;
    out_info->descent = view->descent;
    out_info->metrics_set = view->metrics_set;
    out_info->name_length = view->name_length;
    memcpy(out_info->name, view->name, view->name_length);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_bdf_find_glyph(const FontEngineBdfView *view, uint32_t codepoint,
                                                  uint32_t *out_glyph_id)
{
    uint32_t low = 0u, high;
    if (view == 0 || out_glyph_id == 0 || codepoint > 0x10ffffu ||
        (codepoint >= 0xd800u && codepoint <= 0xdfffu))
        return FONT_ENGINE_INVALID_ARGUMENT;
    high = view->glyph_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (view->glyphs[middle].codepoint < codepoint) low = middle + 1u;
        else high = middle;
    }
    if (low >= view->glyph_count || view->glyphs[low].codepoint != codepoint)
        return FONT_ENGINE_NOT_FOUND;
    *out_glyph_id = view->glyphs[low].ordinal;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_bdf_glyph_at(const FontEngineBdfView *view, uint32_t index,
                                                 FontEngineBdfGlyphInfo *out_info, unsigned char *pixels,
                                                 uint32_t capacity, uint32_t *out_required)
{
    uint32_t caller_size, clear_size;
    const BdfGlyph *glyph;
    uint32_t row, x;

    if (view == 0 || out_info == 0 || out_required == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    caller_size = out_info->struct_size;
    if (caller_size < FONT_ENGINE_BDF_GLYPH_INFO_V1_SIZE)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    if (index >= view->glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    glyph = &view->glyphs[view->glyph_indices[index]];
    if ((uint64_t)glyph->width * (uint64_t)glyph->height > 0xffffffffu)
        return FONT_ENGINE_INVALID_FONT;
    *out_required = (uint32_t)(glyph->width * glyph->height);
    clear_size = caller_size < sizeof(*out_info) ? caller_size : (uint32_t)sizeof(*out_info);
    memset(out_info, 0, clear_size);
    out_info->struct_size = caller_size < sizeof(*out_info) ?
        FONT_ENGINE_BDF_GLYPH_INFO_V1_SIZE : (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->codepoint = glyph->codepoint;
    out_info->required_pixel_count = *out_required;
    out_info->width = glyph->width;
    out_info->height = glyph->height;
    out_info->bearing_x = glyph->bearing_x;
    out_info->bearing_y = glyph->bearing_y;
    out_info->advance = glyph->advance;
    out_info->advance_y = glyph->advance_y;
    out_info->vertical_advance_x = glyph->vertical_advance_x;
    out_info->vertical_advance_y = glyph->vertical_advance_y;
    out_info->vertical_origin_x = glyph->vertical_origin_x;
    out_info->vertical_origin_y = glyph->vertical_origin_y;
    out_info->metrics_set = glyph->metrics_set;
    out_info->scalable_advance_x = glyph->scalable_advance_x;
    out_info->scalable_advance_y = glyph->scalable_advance_y;
    out_info->vertical_scalable_advance_x = glyph->vertical_scalable_advance_x;
    out_info->vertical_scalable_advance_y = glyph->vertical_scalable_advance_y;
    out_info->scalable_metrics =
        (glyph->have_scalable_advance ? FONT_ENGINE_BDF_GLYPH_HAS_SWIDTH : 0u) |
        (glyph->have_vertical_scalable_width ? FONT_ENGINE_BDF_GLYPH_HAS_SWIDTH1 : 0u);
    if (caller_size >= sizeof(*out_info))
        out_info->attributes = glyph->attributes;
    if (*out_required == 0u)
        return FONT_ENGINE_OK;
    if (pixels == 0 || capacity < *out_required)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    for (row = 0u; row < (uint32_t)glyph->height; ++row) {
        uint32_t row_offset = view->row_offsets[glyph->row_index + row];
        for (x = 0u; x < (uint32_t)glyph->width; ++x) {
            uint32_t bits = view->bits_per_pixel;
            uint32_t bit_offset = x * bits;
            uint32_t digit_offset = bit_offset / 4u;
            unsigned char digit = view->bytes[row_offset + digit_offset];
            unsigned value = digit <= '9' ? digit - '0' : (digit | 0x20u) - 'a' + 10u;
            uint32_t mask = (1u << bits) - 1u;
            if (bits == 8u) {
                unsigned char low = view->bytes[row_offset + digit_offset + 1u];
                value = (value << 4) | (low <= '9' ? low - '0' : (low | 0x20u) - 'a' + 10u);
            } else {
                value = (value >> (4u - bits - (bit_offset & 3u))) & mask;
            }
            pixels[row * (uint32_t)glyph->width + x] = (unsigned char)(value * 255u / mask);
        }
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_bdf_glyph(const FontEngineBdfView *view, uint32_t codepoint,
                                              FontEngineBdfGlyphInfo *out_info, unsigned char *pixels,
                                              uint32_t capacity, uint32_t *out_required)
{
    uint32_t index;
    FontEngineStatus status;
    if (out_info == 0 || out_required == 0) return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    status = font_engine_bdf_find_glyph(view, codepoint, &index);
    if (status != FONT_ENGINE_OK) return status;
    return font_engine_bdf_glyph_at(view, index, out_info, pixels, capacity, out_required);
}
