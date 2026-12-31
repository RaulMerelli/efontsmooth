#include "fontengine/core/FontEngineShapeLegacyBitmap.h"
#include <stdlib.h>
#include <string.h>

FontEngineStatus font_engine_shape_bmf(const FontEngineFont *font, const uint32_t *text,
                                     uint32_t text_length, FontEngineTextDirection direction,
                                     int kerning_enabled, FontEngineGlyphRun *run)
{
    const FontEngineReaderAbi *reader;
    FontEngineGlyph *glyphs, *temporary;
    double scale;
    uint32_t index;
    if (font->bmf_view == 0 || font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_FONT;
    if (kerning_enabled != 0 && direction != FONT_ENGINE_DIRECTION_LTR)
        return FONT_ENGINE_UNSUPPORTED;
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    if (reader == 0 || reader->bmf_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    scale = font->em_size / font->face_info.units_per_em;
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
        uint32_t required = 0u;
        FontEngineBmfGlyphInfo info;
        FontEngineGlyph *glyph = &glyphs[index];
        FontEngineStatus status;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->bmf_glyph(font->bmf_view, text[input_index], &info, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return status;
        }
        glyph->glyph_id = text[input_index];
        glyph->face_identity = font->face_identity;
        glyph->cluster_start = input_index;
        glyph->cluster_length = 1u;
        glyph->advance_x = (double)info.advance * scale +
                           (index + 1u < text_length ? font->letter_spacing : 0.0) +
                           (text[input_index] == 0x20u ? font->word_spacing : 0.0);
        glyph->advance_y = 0.0;
        glyph->offset_x = 0.0;
        glyph->offset_y = 0.0;
        if (index != 0u && kerning_enabled != 0 && reader->bmf_kerning != 0) {
            int32_t adjustment = 0;
            status =
                reader->bmf_kerning(font->bmf_view, text[input_index - 1u], text[input_index], &adjustment);
            if (status != FONT_ENGINE_OK) {
                free(temporary);
                run->advance_x = 0.0;
                run->advance_y = 0.0;
                return status;
            }
            glyphs[index - 1u].advance_x += (double)adjustment * scale;
            run->advance_x += (double)adjustment * scale;
        }
        run->advance_x += glyph->advance_x;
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
FontEngineStatus font_engine_shape_amiga_strike(const FontEngineFont *font, const uint32_t *text,
                                              uint32_t text_length, FontEngineTextDirection direction,
                                              FontEngineGlyphRun *run)
{
    const FontEngineReaderAbi *reader;
    FontEngineGlyph *glyphs, *temporary;
    double scale;
    uint32_t index;
    if (font->amiga_view == 0 || font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_FONT;
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    if (reader == 0 || reader->specialized.amiga.strike.glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    scale = font->em_size / font->face_info.units_per_em;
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
        uint32_t codepoint = text[input_index];
        uint32_t glyph_index, required = 0u;
        FontEngineAmigaGlyphInfo info;
        FontEngineStatus status;
        FontEngineGlyph *glyph;
        if (codepoint < font->amiga_info.first_codepoint || codepoint > font->amiga_info.last_codepoint) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return FONT_ENGINE_NOT_FOUND;
        }
        glyph_index = codepoint - font->amiga_info.first_codepoint;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status =
            reader->specialized.amiga.strike.glyph(font->amiga_view, glyph_index, &info, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return status;
        }
        glyph = &glyphs[index];
        glyph->glyph_id = glyph_index;
        glyph->face_identity = font->face_identity;
        glyph->cluster_start = input_index;
        glyph->cluster_length = 1u;
        glyph->advance_x = (double)info.advance * scale +
                           (index + 1u < text_length ? font->letter_spacing : 0.0) +
                           (codepoint == 0x20u ? font->word_spacing : 0.0);
        glyph->advance_y = 0.0;
        glyph->offset_x = 0.0;
        glyph->offset_y = 0.0;
        run->advance_x += glyph->advance_x;
    }
    if (temporary != 0 && run->glyph_capacity >= text_length)
        memcpy(run->glyphs, temporary, (size_t)text_length * sizeof(*glyphs));
    free(temporary);
    if (text_length > run->glyph_capacity) {
        run->glyph_count = text_length;
        run->advance_x = 0.0;
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    run->glyph_count = text_length;
    return FONT_ENGINE_OK;
}

