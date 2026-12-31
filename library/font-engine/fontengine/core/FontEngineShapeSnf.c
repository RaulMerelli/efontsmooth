#include "fontengine/core/FontEngineInternal.h"

#include <stdlib.h>
#include <string.h>

FontEngineStatus font_engine_shape_snf(const FontEngineFont *font, const uint32_t *text,
                                              uint32_t text_length, FontEngineTextDirection direction,
                                              FontEngineGlyphRun *run)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineGlyph *glyphs, *temporary = 0;
    double scale;
    uint32_t index;

    if (font == 0 || run == 0 || font->snf_view == 0 || reader == 0 || reader->snf_glyph == 0 ||
        font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_FONT;
    scale = font->em_size / font->face_info.units_per_em;
    glyphs = run->glyphs;
    if (text_length > run->glyph_capacity) {
        if ((size_t)text_length > (size_t)-1 / sizeof(*glyphs))
            return FONT_ENGINE_OUT_OF_MEMORY;
        temporary = (FontEngineGlyph *)malloc((size_t)text_length * sizeof(*glyphs));
        glyphs = temporary;
    }
    if (text_length != 0u && glyphs == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u; index < text_length; ++index) {
        uint32_t input_index = direction == FONT_ENGINE_DIRECTION_RTL ? text_length - index - 1u : index;
        FontEngineSnfGlyphInfo info;
        FontEngineStatus status;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->snf_glyph(font->snf_view, text[input_index], &info);
        if (status != FONT_ENGINE_OK) {
            free(temporary);
            run->advance_x = 0.0;
            return status;
        }
        glyphs[index].glyph_id = text[input_index];
        glyphs[index].face_identity = font->face_identity;
        glyphs[index].cluster_start = input_index;
        glyphs[index].cluster_length = 1u;
        glyphs[index].advance_x = (double)info.advance * scale +
                                  (index + 1u < text_length ? font->letter_spacing : 0.0) +
                                  (text[input_index] == 0x20u ? font->word_spacing : 0.0);
        glyphs[index].advance_y = 0.0;
        glyphs[index].offset_x = 0.0;
        glyphs[index].offset_y = 0.0;
        run->advance_x += glyphs[index].advance_x;
    }
    free(temporary);
    if (text_length > run->glyph_capacity) {
        run->glyph_count = text_length;
        run->advance_x = 0.0;
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    run->glyph_count = text_length;
    return FONT_ENGINE_OK;
}
