#include "fontengine/core/FontEngineInternal.h"

#include <stdlib.h>
#include <string.h>

FontEngineStatus font_engine_shape_amiga_anim(const FontEngineFont *font, const uint32_t *text,
                                                     uint32_t text_length,
                                                     FontEngineTextDirection direction,
                                                     FontEngineGlyphRun *run)
{
    FontEngineGlyph *glyphs, *temporary;
    double scale;
    uint32_t index;
    if (font == 0 || run == 0 || font->amiga_anim_view == 0 || font->face_info.units_per_em <= 0.0 ||
        (text_length != 0u && text == 0))
        return FONT_ENGINE_INVALID_FONT;
    if (direction != FONT_ENGINE_DIRECTION_LTR && direction != FONT_ENGINE_DIRECTION_RTL)
        return FONT_ENGINE_UNSUPPORTED;
    scale = font->em_size / font->face_info.units_per_em;
    if (!(scale > 0.0) || scale > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    temporary = 0;
    glyphs = run->glyphs;
    if (run->glyph_capacity < text_length) {
        if ((size_t)text_length > ((size_t)-1) / sizeof(*glyphs))
            return FONT_ENGINE_OUT_OF_MEMORY;
        temporary = (FontEngineGlyph *)malloc((size_t)text_length * sizeof(*glyphs));
        if (temporary == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        glyphs = temporary;
    }
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u; index < text_length; ++index) {
        uint32_t input_index = direction == FONT_ENGINE_DIRECTION_RTL ? text_length - index - 1u : index;
        FontEngineGlyph *glyph = &glyphs[index];
        if (text[input_index] >= font->amiga_anim_info.frame_count) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return FONT_ENGINE_NOT_FOUND;
        }
        glyph->glyph_id = text[input_index];
        glyph->face_identity = font->face_identity;
        glyph->cluster_start = input_index;
        glyph->cluster_length = 1u;
        glyph->advance_x = (double)font->amiga_anim_info.width * scale +
                           (index + 1u < text_length ? font->letter_spacing : 0.0) +
                           (text[input_index] == 0x20u ? font->word_spacing : 0.0);
        glyph->advance_y = 0.0;
        glyph->offset_x = 0.0;
        glyph->offset_y = 0.0;
        run->advance_x += glyph->advance_x;
    }
    if (text_length > run->glyph_capacity) {
        run->glyph_count = text_length;
        run->advance_x = 0.0;
        free(temporary);
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    if (temporary != 0 && text_length != 0u)
        memcpy(run->glyphs, temporary, (size_t)text_length * sizeof(*temporary));
    run->glyph_count = text_length;
    free(temporary);
    return FONT_ENGINE_OK;
}
