#include "fontengine/reader/Type1FontReader.h"
#include "fontengine/reader/Type1FontInternal.h"

#include <stdlib.h>
#include <string.h>

FontEngineStatus fe_type1_hinted_outline(const FontEngineType1View *view, uint32_t index,
    double ppem, uint32_t flags, FontEngineOutlineCommand *commands, uint32_t capacity, uint32_t *out_count);

void fe_type1_destroy_glyphs(FontEngineType1View *view)
{
    uint32_t index;
    if (view == 0) return;
    for (index = 0u; index < view->glyph_count; ++index) {
        free(view->glyphs[index].commands);
        free(view->glyphs[index].hint_events);
        free(view->glyphs[index].counters);
        free(view->glyphs[index].flex);
    }
    free(view->glyphs);
    view->glyphs = 0;
    view->glyph_count = view->glyph_capacity = 0u;
}

FontEngineStatus font_engine_open_type1(const unsigned char *bytes, uint32_t byte_count,
                                               FontEngineType1View **out_view)
{
    return font_engine_open_type1_instance(bytes, byte_count, 0, 0u, out_view);
}

FontEngineStatus font_engine_open_type1_instance(const unsigned char *bytes, uint32_t byte_count,
    const FontEngineVariationAxis *axes, uint32_t axis_count, FontEngineType1View **out_view)
{
    FontEngineType1View *view;
    Type1Program program;

    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count == 0u || (axis_count != 0u && axes == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&program, 0, sizeof(program));
    if (!fe_type1_extract_program(bytes, byte_count, &program))
        return FONT_ENGINE_INVALID_FONT;
    view = (FontEngineType1View *)calloc(1u, sizeof(*view));
    if (view == 0) {
        fe_type1_release_program(&program);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    if (!fe_type1_parse_program(&program, view, axes, axis_count)) {
        fe_type1_destroy_glyphs(view);
        free(view);
        fe_type1_release_program(&program);
        return FONT_ENGINE_INVALID_FONT;
    }
    fe_type1_release_program(&program);
    *out_view = view;
    return FONT_ENGINE_OK;
}

void font_engine_close_type1(FontEngineType1View *view)
{
    if (view == 0)
        return;
    fe_type1_destroy_glyphs(view);
    free(view);
}

FontEngineStatus font_engine_type1_info(const FontEngineType1View *view,
                                                FontEngineType1Info *out_info)
{
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->glyph_count = view->glyph_count;
    out_info->paint_type = view->paint_type;
    out_info->units_per_em = view->units_per_em;
    out_info->ascent = view->ascent;
    out_info->descent = view->descent;
    out_info->stroke_width = view->stroke_width;
    out_info->name_length = view->name_length;
    memcpy(out_info->name, view->name, view->name_length);
    out_info->family_name_length = view->family_name_length;
    memcpy(out_info->family_name, view->family_name, view->family_name_length);
    out_info->full_name_length = view->full_name_length;
    memcpy(out_info->full_name, view->full_name, view->full_name_length);
    out_info->weight_name_length = view->weight_name_length;
    memcpy(out_info->weight_name, view->weight_name, view->weight_name_length);
    out_info->italic_angle = view->italic_angle;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_type1_glyph(const FontEngineType1View *view, uint32_t index,
                                                 FontEngineType1GlyphInfo *out_info)
{
    const Type1Glyph *glyph;

    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    glyph = &view->glyphs[index];
    memset(out_info, 0, sizeof(*out_info));
    out_info->struct_size = (uint32_t)sizeof(*out_info);
    out_info->version = FONT_ENGINE_READER_ABI_VERSION;
    out_info->index = index;
    out_info->codepoint = glyph->codepoint;
    out_info->advance = glyph->advance;
    out_info->advance_y = glyph->advance_y;
    out_info->name_length = glyph->name_length;
    out_info->outline_command_count = glyph->command_count;
    memcpy(out_info->name, glyph->name, glyph->name_length);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_type1_glyph_outline(const FontEngineType1View *view, uint32_t index,
                                                         FontEngineOutlineCommand *commands,
                                                         uint32_t capacity, uint32_t *out_required)
{
    const Type1Glyph *glyph;

    if (view == 0 || out_required == 0 || (commands == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    glyph = &view->glyphs[index];
    *out_required = glyph->command_count;
    if (commands == 0 && capacity == 0u)
        return FONT_ENGINE_OK;
    if (capacity < glyph->command_count)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    if (glyph->command_count != 0u)
        memcpy(commands, glyph->commands, (size_t)glyph->command_count * sizeof(*commands));
    return FONT_ENGINE_OK;
}
