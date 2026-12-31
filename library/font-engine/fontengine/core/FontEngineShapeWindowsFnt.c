#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEnginePfmCodepage.h"

#include <stdlib.h>
#include <string.h>

static FontEngineGlyph *windows_fnt_shape_storage(FontEngineGlyphRun *run, uint32_t count,
                                                     FontEngineGlyph **temporary)
{
    *temporary = 0;
    if (count <= run->glyph_capacity)
        return run->glyphs;
    if ((size_t)count > ((size_t)-1) / sizeof(*run->glyphs))
        return 0;
    *temporary = (FontEngineGlyph *)malloc((size_t)count * sizeof(*run->glyphs));
    return *temporary;
}

static FontEngineStatus windows_fnt_finish_shape(FontEngineGlyphRun *run, FontEngineGlyph *temporary,
                                                    uint32_t count)
{
    free(temporary);
    if (count > run->glyph_capacity) {
        run->glyph_count = count;
        run->advance_x = 0.0;
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    run->glyph_count = count;
    return FONT_ENGINE_OK;
}

static uint32_t windows_fnt_source_code(const FontEngineWindowsFntInfo *info, uint32_t code_page,
                                        uint32_t scalar)
{
    uint32_t code;
    for (code = info->first_codepoint; code <= info->last_codepoint; ++code) {
        if (font_engine_windows_fnt_codepoint(info->character_set, code_page, code) == scalar)
            return code;
    }
    return 0xffffffffu;
}

FontEngineStatus font_engine_shape_windows_fnt(const FontEngineFont *font, const uint32_t *text,
                                                      uint32_t text_length,
                                                      FontEngineTextDirection direction,
                                                      FontEngineGlyphRun *run)
{
    const FontEngineReaderAbi *reader;
    FontEngineGlyph *glyphs;
    FontEngineGlyph *temporary;
    double scale;
    uint32_t index;
    int vector_face;
    if (font->windows_fnt_view == 0 || font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_FONT;
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    vector_face = (font->face_info.flags & FONT_ENGINE_FACE_INFO_OUTLINE) != 0u;
    if (reader == 0 ||
        (vector_face ? reader->windows_fnt_vector_outline == 0 : reader->windows_fnt_glyph == 0))
        return FONT_ENGINE_UNSUPPORTED;
    scale = font->em_size / font->face_info.units_per_em;
    glyphs = windows_fnt_shape_storage(run, text_length, &temporary);
    if (glyphs == 0)
        return text_length > run->glyph_capacity ? FONT_ENGINE_OUT_OF_MEMORY : FONT_ENGINE_OK;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u; index < text_length; ++index) {
        uint32_t input_index = direction == FONT_ENGINE_DIRECTION_RTL ? text_length - index - 1u : index;
        uint32_t character_code =
            windows_fnt_source_code(&font->windows_fnt_info, font->code_page, text[input_index]);
        uint32_t required = 0u;
        int32_t vector_advance = 0;
        FontEngineWindowsFntGlyphInfo info;
        FontEngineStatus status;
        if (character_code == 0xffffffffu) {
            run->advance_x = 0.0;
            free(temporary);
            return FONT_ENGINE_NOT_FOUND;
        }
        if (vector_face) {
            status = reader->windows_fnt_vector_outline(font->windows_fnt_view, character_code, 0, 0u,
                                                        &required, &vector_advance);
            if (status == FONT_ENGINE_BUFFER_TOO_SMALL)
                status = FONT_ENGINE_OK;
        } else {
            memset(&info, 0, sizeof(info));
            info.struct_size = (uint32_t)sizeof(info);
            info.version = FONT_ENGINE_READER_ABI_VERSION;
            status =
                reader->windows_fnt_glyph(font->windows_fnt_view, character_code, &info, 0, 0u, &required);
            if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
                status = FONT_ENGINE_OK;
        }
        if (status != FONT_ENGINE_OK) {
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            free(temporary);
            return status;
        }
        glyphs[index].glyph_id = character_code;
        glyphs[index].face_identity = font->face_identity;
        glyphs[index].cluster_start = input_index;
        glyphs[index].cluster_length = 1u;
        glyphs[index].advance_x = (vector_face ? (double)vector_advance : info.advance_exact) * scale +
                                  (index + 1u < text_length ? font->letter_spacing : 0.0) +
                                  (text[input_index] == 0x20u ? font->word_spacing : 0.0);
        glyphs[index].advance_y = 0.0;
        glyphs[index].offset_x = 0.0;
        glyphs[index].offset_y = 0.0;
        run->advance_x += glyphs[index].advance_x;
    }
    return windows_fnt_finish_shape(run, temporary, text_length);
}
