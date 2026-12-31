#include "fontengine/reader/Type3FontInternal.h"

#include <stdlib.h>
#include <stddef.h>
#include <string.h>

FontEngineStatus font_engine_open_type3(const unsigned char *bytes, uint32_t byte_count,
                                               FontEngineType3View **out_view)
{
    FontEngineType3View *view;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count == 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    view = (FontEngineType3View *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->units_per_em = 1000.0;
    view->ascent = 800.0;
    view->descent = -200.0;
    if (!fe_type3_parse_font(bytes, byte_count, view)) {
        fe_type3_release(view);
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    *out_view = view;
    return FONT_ENGINE_OK;
}

void font_engine_close_type3(FontEngineType3View *view)
{
    if (view == 0) return;
    fe_type3_release(view);
    free(view);
}

FontEngineStatus font_engine_type3_info(const FontEngineType3View *view,
                                                FontEngineType3Info *out_info)
{
    uint32_t size;
    if (view == 0 || out_info == 0 || out_info->struct_size < offsetof(FontEngineType3Info, has_color))
        return FONT_ENGINE_INVALID_ARGUMENT;
    size = out_info->struct_size < sizeof(*out_info) ? out_info->struct_size : (uint32_t)sizeof(*out_info);
    memset(out_info, 0, size);
    out_info->struct_size = size;
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->glyph_count = view->glyph_count;
    if (size >= sizeof(*out_info)) out_info->has_color = (uint32_t)view->has_color;
    out_info->units_per_em = view->units_per_em;
    out_info->ascent = view->ascent;
    out_info->descent = view->descent;
    out_info->name_length = view->name_length;
    memcpy(out_info->name, view->name, view->name_length);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_type3_glyph(const FontEngineType3View *view, uint32_t index,
                                                  FontEngineType3GlyphInfo *out_info)
{
    const Type3Glyph *glyph;
    uint32_t size;
    if (view == 0 || out_info == 0 || out_info->struct_size < offsetof(FontEngineType3GlyphInfo, has_color))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    glyph = &view->glyphs[index];
    size = out_info->struct_size < sizeof(*out_info) ? out_info->struct_size : (uint32_t)sizeof(*out_info);
    memset(out_info, 0, size);
    out_info->struct_size = size;
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->index = index;
    out_info->codepoint = glyph->codepoint;
    out_info->advance = glyph->advance;
    out_info->name_length = glyph->name_length;
    out_info->command_count = glyph->command_count;
    out_info->text_run_count = glyph->text_run_count;
    if (size >= offsetof(FontEngineType3GlyphInfo, has_color) + sizeof(out_info->has_color))
        out_info->has_color = (uint32_t)glyph->has_color;
    if (size >= offsetof(FontEngineType3GlyphInfo, advance_y) + sizeof(out_info->advance_y))
        out_info->advance_y = glyph->advance_y;
    if (size >= offsetof(FontEngineType3GlyphInfo, secondary_origin_y) + sizeof(out_info->secondary_origin_y)) {
        out_info->secondary_advance_x = glyph->secondary_advance_x;
        out_info->secondary_advance_y = glyph->secondary_advance_y;
        out_info->secondary_origin_x = glyph->secondary_origin_x;
        out_info->secondary_origin_y = glyph->secondary_origin_y;
    }
    memcpy(out_info->name, glyph->name, glyph->name_length);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_type3_command(const FontEngineType3View *view,
                                                   uint32_t glyph_index, uint32_t command_index,
                                                   FontEngineVectorCommand *out_command)
{
    if (view == 0 || out_command == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (glyph_index >= view->glyph_count || command_index >= view->glyphs[glyph_index].command_count)
        return FONT_ENGINE_NOT_FOUND;
    *out_command = view->glyphs[glyph_index].commands[command_index];
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_type3_text_run(const FontEngineType3View *view,
                                                    uint32_t glyph_index, uint32_t run_index,
                                                    FontEngineType3TextRunInfo *out_info,
                                                    unsigned char *family, uint32_t family_capacity,
                                                    uint32_t *family_required, unsigned char *text,
                                                    uint32_t text_capacity, uint32_t *text_required)
{
    const Type3TextRun *run;
    if (view == 0 || out_info == 0 || family_required == 0 || text_required == 0 ||
        out_info->struct_size < sizeof(*out_info) || (family == 0 && family_capacity != 0u) ||
        (text == 0 && text_capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (glyph_index >= view->glyph_count || run_index >= view->glyphs[glyph_index].text_run_count)
        return FONT_ENGINE_NOT_FOUND;
    run = &view->glyphs[glyph_index].text_runs[run_index];
    *family_required = run->family_length;
    *text_required = run->text_length;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->font_size = run->font_size;
    out_info->scale_x = run->scale_x;
    out_info->scale_y = run->scale_y;
    out_info->offset_x = run->offset_x;
    out_info->offset_y = run->offset_y;
    out_info->family_length = run->family_length;
    out_info->text_length = run->text_length;
    if (family_capacity < run->family_length || text_capacity < run->text_length)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    if (run->family_length != 0u) memcpy(family, run->family, run->family_length);
    if (run->text_length != 0u) memcpy(text, run->text, run->text_length);
    return FONT_ENGINE_OK;
}
