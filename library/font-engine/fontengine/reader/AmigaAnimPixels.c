#include "fontengine/reader/AmigaAnimReader.h"
#include "fontengine/reader/AmigaAnimReaderInternal.h"

#include <string.h>

FontEngineStatus font_engine_amiga_anim_frame_info(const FontEngineAmigaAnimView *view,
                                                          uint32_t index,
                                                          FontEngineAmigaAnimFrameInfo *out_info)
{
    FontEngineAmigaAnimFrameInfo info;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->frame_count)
        return FONT_ENGINE_NOT_FOUND;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.index = index;
    info.palette_count = view->frames[index].palette_count;
    memcpy(info.palette, view->frames[index].palette, sizeof(info.palette));
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_amiga_anim_frame_pixels(const FontEngineAmigaAnimView *view,
                                                            uint32_t index, unsigned char *palette_indices,
                                                            uint32_t pixel_capacity, unsigned char *coverage,
                                                            uint32_t coverage_capacity,
                                                            uint32_t *out_required)
{
    if (view == 0 || out_required == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->frame_count)
        return FONT_ENGINE_NOT_FOUND;
    *out_required = view->pixel_count;
    if (palette_indices == 0 || coverage == 0 || pixel_capacity < view->pixel_count ||
        coverage_capacity < view->pixel_count)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    memcpy(palette_indices, view->palette_indices + index * view->pixel_count, view->pixel_count);
    memcpy(coverage, view->coverage + index * view->pixel_count, view->pixel_count);
    return FONT_ENGINE_OK;
}

/* Expand HAM component data to RGB8 as specified for portable ILBM decoding. */
FontEngineStatus font_engine_amiga_anim_frame_rgba(const FontEngineAmigaAnimView *view,
                                                          uint32_t index, unsigned char *pixels,
                                                          uint32_t capacity, uint32_t *out_required)
{
    const unsigned char *codes, *coverage;
    const AmigaAnimFrame *frame;
    uint32_t x, y, bits, mask;
    if (view == 0 || out_required == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->frame_count)
        return FONT_ENGINE_NOT_FOUND;
    if (!view->ham)
        return FONT_ENGINE_UNSUPPORTED;
    *out_required = view->pixel_count * 4u;
    if (pixels == 0 || capacity < *out_required)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    frame = &view->frames[index];
    codes = view->palette_indices + index * view->pixel_count;
    coverage = view->coverage + index * view->pixel_count;
    bits = view->depth - 2u;
    mask = (1u << bits) - 1u;
    for (y = 0u; y < view->height; ++y) {
        uint32_t color = frame->palette[0];
        for (x = 0u; x < view->width; ++x) {
            uint32_t i = y * view->width + x;
            uint32_t command = codes[i] >> bits;
            uint32_t data = codes[i] & mask;
            uint32_t value = bits == 4u ? data * 17u : (data << 2) | (data >> 4);
            if (command == 0u)
                color = data < frame->palette_count ? frame->palette[data] : 0u;
            else if (command == 1u)
                color = (color & ~(uint32_t)255u) | value;
            else if (command == 2u)
                color = (color & ~((uint32_t)255u << 16)) | (value << 16);
            else
                color = (color & ~((uint32_t)255u << 8)) | (value << 8);
            /* Masking does not alter the held color for the next pixel. */
            if (coverage[i] == 0u) {
                memset(pixels + i * 4u, 0, 4u);
            } else {
                pixels[i * 4u] = (unsigned char)(color >> 16);
                pixels[i * 4u + 1u] = (unsigned char)(color >> 8);
                pixels[i * 4u + 2u] = (unsigned char)color;
                pixels[i * 4u + 3u] = coverage[i];
            }
        }
    }
    return FONT_ENGINE_OK;
}
