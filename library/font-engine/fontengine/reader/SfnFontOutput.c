#include "fontengine/reader/SfnFontReaderInternal.h"
#include "fontengine/abi/FontEngineReaderAbi.h"

#include <string.h>

static void set_string(const FontEngineSfnView *view, uint32_t index, const unsigned char **out_bytes,
                       uint32_t *out_length)
{
    *out_bytes = view->bytes + view->strings[index].offset;
    *out_length = view->strings[index].length;
}

FontEngineStatus font_engine_sfn_info(const FontEngineSfnView *view, FontEngineSfnInfo *out_info)
{
    FontEngineSfnInfo info;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.type = view->type;
    info.width = view->width;
    info.height = view->height;
    info.baseline = view->baseline;
    info.underline = view->underline;
    info.glyph_count = view->glyph_count;
    info.layer_count = view->layer_count;
    info.fragment_count = view->fragment_count;
    info.color_count = view->color_count;
    set_string(view, 0u, &info.unique_name, &info.unique_name_length);
    set_string(view, 1u, &info.family_name, &info.family_name_length);
    set_string(view, 2u, &info.subfamily_name, &info.subfamily_name_length);
    set_string(view, 3u, &info.font_version, &info.font_version_length);
    set_string(view, 4u, &info.designer, &info.designer_length);
    set_string(view, 5u, &info.license, &info.license_length);
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfn_glyph(const FontEngineSfnView *view, uint32_t index,
                                              FontEngineSfnGlyphInfo *out_info)
{
    FontEngineSfnGlyphInfo info;
    const SfnGlyph *glyph;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    glyph = &view->glyphs[index];
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.codepoint = glyph->codepoint;
    info.layer_count = glyph->layer_count;
    info.width = glyph->width;
    info.height = glyph->height;
    info.advance_x = glyph->advance_x;
    info.advance_y = glyph->advance_y;
    info.overlap = glyph->overlap;
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfn_find_glyph(const FontEngineSfnView *view, uint32_t codepoint,
                                                   uint32_t *out_index)
{
    uint32_t low = 0u, high;
    if (view == 0 || out_index == 0 || codepoint >= SFN_UNICODE_LIMIT ||
        (codepoint >= 0xd800u && codepoint <= 0xdfffu))
        return FONT_ENGINE_INVALID_ARGUMENT;
    high = view->glyph_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (view->glyphs[middle].codepoint < codepoint)
            low = middle + 1u;
        else
            high = middle;
    }
    if (low >= view->glyph_count || view->glyphs[low].codepoint != codepoint)
        return FONT_ENGINE_NOT_FOUND;
    *out_index = low;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfn_layer(const FontEngineSfnView *view, uint32_t glyph_index,
                                              uint32_t layer_index, FontEngineSfnLayerInfo *out_info)
{
    FontEngineSfnLayerInfo info;
    const SfnGlyph *glyph;
    const SfnLayer *layer;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (glyph_index >= view->glyph_count || layer_index >= view->glyphs[glyph_index].layer_count)
        return FONT_ENGINE_NOT_FOUND;
    glyph = &view->glyphs[glyph_index];
    layer = &view->layers[glyph->first_layer + layer_index];
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.fragment_id = layer->fragment_id;
    info.x = layer->x;
    info.y = layer->y;
    info.color_index = layer->color_index;
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfn_fragment_info(const FontEngineSfnView *view, uint32_t fragment_id,
                                                      FontEngineSfnFragmentInfo *out_info)
{
    FontEngineSfnFragmentInfo info;
    const SfnFragmentData *fragment;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (fragment_id >= view->fragment_count)
        return FONT_ENGINE_NOT_FOUND;
    fragment = &view->fragments[fragment_id];
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.fragment_id = fragment_id;
    info.type = fragment->type;
    info.width = fragment->width;
    info.height = fragment->height;
    info.command_count = fragment->command_count;
    info.pixel_data_size = fragment->pixel_data_size;
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfn_fragment_command(const FontEngineSfnView *view,
                                                         uint32_t fragment_id, uint32_t command_index,
                                                         FontEngineSfnContourCommand *out_command)
{
    const SfnFragmentData *fragment;
    if (view == 0 || out_command == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (fragment_id >= view->fragment_count)
        return FONT_ENGINE_NOT_FOUND;
    fragment = &view->fragments[fragment_id];
    if (fragment->type != FONT_ENGINE_SFN_FRAGMENT_CONTOUR)
        return FONT_ENGINE_UNSUPPORTED;
    if (command_index >= fragment->command_count)
        return FONT_ENGINE_NOT_FOUND;
    if (!fe_sfn_fragment_command(view->bytes, view->fragment_end, fragment, command_index, out_command))
        return FONT_ENGINE_INVALID_FONT;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfn_fragment_pixels(const FontEngineSfnView *view,
                                                        uint32_t fragment_id, unsigned char *pixels,
                                                        uint32_t capacity, uint32_t *out_required)
{
    const SfnFragmentData *fragment;
    if (view == 0 || out_required == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (fragment_id >= view->fragment_count)
        return FONT_ENGINE_NOT_FOUND;
    fragment = &view->fragments[fragment_id];
    *out_required = fragment->pixel_data_size;
    if (fragment->type == 0u || fragment->type == 3u)
        return FONT_ENGINE_UNSUPPORTED;
    if (pixels == 0 || capacity < fragment->pixel_data_size)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    if (!fe_sfn_fragment_decode_pixels(view->bytes, fragment, pixels))
        return FONT_ENGINE_INVALID_FONT;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfn_color(const FontEngineSfnView *view, uint32_t index,
                                              FontEngineSfnColor *out_color)
{
    if (view == 0 || out_color == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->color_count)
        return FONT_ENGINE_NOT_FOUND;
    *out_color = view->colors[index];
    return FONT_ENGINE_OK;
}
