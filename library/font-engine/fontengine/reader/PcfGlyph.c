#include "fontengine/reader/PcfFontReaderInternal.h"

#include <string.h>

FontEngineStatus font_engine_pcf_glyph_at(const FontEnginePcfView *view, uint32_t index,
    FontEnginePcfGlyphInfo *out_info, unsigned char *pixels, uint32_t capacity, uint32_t *out_required)
{
    const PcfMetric *metric;
    uint32_t caller_size, clear_size, row, x, row_bytes, row_stride, required, offset;
    if (view == 0 || out_info == 0 || out_required == 0) return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    caller_size = out_info->struct_size;
    if (caller_size < FONT_ENGINE_PCF_GLYPH_INFO_V1_SIZE) return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->glyph_count) return FONT_ENGINE_NOT_FOUND;
    metric = &view->metrics[index];
    row_bytes = ((uint32_t)(metric->right - metric->left) + 7u) / 8u;
    row_stride = (row_bytes + view->glyph_pad - 1u) & ~(view->glyph_pad - 1u);
    required = (uint32_t)(metric->right - metric->left) * (uint32_t)(metric->ascent + metric->descent);
    *out_required = required;
    clear_size = caller_size < sizeof(*out_info) ? caller_size : (uint32_t)sizeof(*out_info);
    memset(out_info, 0, clear_size);
    out_info->struct_size = caller_size < sizeof(*out_info) ? FONT_ENGINE_PCF_GLYPH_INFO_V1_SIZE : (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->codepoint = 0xffffffffu; /* A physical glyph may have no encoding. */
    out_info->required_pixel_count = required;
    out_info->width = metric->right - metric->left;
    out_info->height = metric->ascent + metric->descent;
    out_info->bearing_x = metric->left; out_info->bearing_y = metric->ascent;
    out_info->advance = metric->advance;
    if (caller_size >= sizeof(*out_info)) out_info->attributes = metric->attributes;
    if (required == 0u) return FONT_ENGINE_OK;
    if (pixels == 0 || capacity < required) return FONT_ENGINE_BUFFER_TOO_SMALL;
    offset = view->bitmap_offsets[index];
    for (row = 0u; row < (uint32_t)out_info->height; ++row) {
        for (x = 0u; x < (uint32_t)out_info->width; ++x) {
            uint32_t byte = offset + row * row_stride + x / 8u, bit = x & 7u;
            int msb = (view->bitmap_format & 8u) != 0u;
            /* X11 swaps complete scan units in the entire bitmap payload. */
            if (((view->bitmap_format & 4u) != 0u) != msb) {
                uint32_t unit = byte - byte % view->scan_bytes;
                if (view->scan_bytes <= view->bitmap_length - unit)
                    byte = unit + view->scan_bytes - 1u - byte % view->scan_bytes;
            }
            if (msb) bit = 7u - bit;
            pixels[row * (uint32_t)out_info->width + x] =
                (view->bytes[view->bitmap_data_offset + byte] >> bit) & 1u ? 255u : 0u;
        }
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_pcf_find_glyph(const FontEnginePcfView *view, uint32_t codepoint,
    uint32_t *out_glyph_id)
{
    uint32_t low = 0u, high;
    if (view == 0 || out_glyph_id == 0) return FONT_ENGINE_INVALID_ARGUMENT;
    *out_glyph_id = 0u;
    high = view->mapping_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (view->mappings[middle].codepoint < codepoint) low = middle + 1u;
        else high = middle;
    }
    if (low == view->mapping_count || view->mappings[low].codepoint != codepoint) return FONT_ENGINE_NOT_FOUND;
    *out_glyph_id = view->mappings[low].glyph_index + 1u;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_pcf_glyph(const FontEnginePcfView *view, uint32_t codepoint,
    FontEnginePcfGlyphInfo *out_info, unsigned char *pixels, uint32_t capacity, uint32_t *out_required)
{
    uint32_t glyph_id;
    FontEngineStatus status;
    if (view == 0 || out_info == 0 || out_required == 0) return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    status = font_engine_pcf_find_glyph(view, codepoint, &glyph_id);
    if (status != FONT_ENGINE_OK) return status;
    status = font_engine_pcf_glyph_at(view, glyph_id - 1u, out_info, pixels, capacity, out_required);
    if (status == FONT_ENGINE_OK || status == FONT_ENGINE_BUFFER_TOO_SMALL) out_info->codepoint = codepoint;
    return status;
}
