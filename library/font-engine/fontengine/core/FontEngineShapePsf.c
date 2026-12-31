#include "fontengine/core/FontEngineInternal.h"

#include <stdlib.h>
#include <string.h>

int font_engine_psf_sequence_covers_at(const FontEngineFont *font, const uint32_t *text,
                                           uint32_t text_length, uint32_t index, uint32_t *current_end)
{
    const FontEngineReaderAbi *reader;
    uint32_t glyph_index = 0u, matched_length = 0u;
    if (font == 0 || font->source_kind != FONT_ENGINE_SOURCE_PSF || current_end == 0)
        return 0;
    if (index >= *current_end && index < text_length) {
        reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
        if (reader != 0 && reader->psf_match_sequence != 0 &&
            reader->psf_match_sequence(font->psf_view, text + index, text_length - index, &glyph_index,
                                       &matched_length) == FONT_ENGINE_OK &&
            matched_length != 0u && matched_length <= text_length - index)
            *current_end = index + matched_length;
    }
    return index < *current_end;
}

FontEngineStatus font_engine_shape_psf(const FontEngineFont *font, const uint32_t *text,
                                              uint32_t text_length, FontEngineTextDirection direction,
                                              FontEngineGlyphRun *run)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineGlyph *glyphs, *temporary = 0;
    double scale;
    uint32_t input_index, output_count = 0u, index;

    if (font == 0 || run == 0 || font->psf_view == 0 || font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_FONT;
    if (reader == 0 || reader->psf_glyph_index == 0 || reader->psf_find_glyph == 0 ||
        reader->psf_match_sequence == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (text_length != 0u && text == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (text_length > run->glyph_capacity || direction == FONT_ENGINE_DIRECTION_RTL) {
        if ((size_t)text_length > ((size_t)-1) / sizeof(*glyphs))
            return FONT_ENGINE_OUT_OF_MEMORY;
        if (text_length != 0u) {
            temporary = (FontEngineGlyph *)malloc((size_t)text_length * sizeof(*glyphs));
            if (temporary == 0)
                return FONT_ENGINE_OUT_OF_MEMORY;
        }
        glyphs = temporary;
    } else {
        glyphs = run->glyphs;
    }
    scale = font->em_size / font->face_info.units_per_em;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    input_index = 0u;
    while (input_index < text_length) {
        uint32_t glyph_index = 0u, matched_length = 0u, required = 0u;
        FontEnginePsfGlyphInfo info;
        FontEngineStatus status;

        status = reader->psf_match_sequence(font->psf_view, text + input_index, text_length - input_index,
                                            &glyph_index, &matched_length);
        if (status == FONT_ENGINE_NOT_FOUND) {
            status = reader->psf_find_glyph(font->psf_view, text[input_index], &glyph_index);
            matched_length = 1u;
        }
        if (status != FONT_ENGINE_OK || matched_length == 0u ||
            matched_length > text_length - input_index) {
            free(temporary);
            run->glyph_count = 0u;
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return status == FONT_ENGINE_OK ? FONT_ENGINE_INVALID_FONT : status;
        }
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->psf_glyph_index(font->psf_view, glyph_index, &info, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK) {
            free(temporary);
            run->glyph_count = 0u;
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return status;
        }
        glyphs[output_count].glyph_id = glyph_index;
        glyphs[output_count].face_identity = font->face_identity;
        glyphs[output_count].cluster_start = input_index;
        glyphs[output_count].cluster_length = matched_length;
        glyphs[output_count].advance_x =
            (double)info.advance * scale + (text[input_index] == 0x20u ? font->word_spacing : 0.0);
        glyphs[output_count].advance_y = 0.0;
        glyphs[output_count].offset_x = 0.0;
        glyphs[output_count].offset_y = 0.0;
        ++output_count;
        input_index += matched_length;
    }
    for (index = 0u; index + 1u < output_count; ++index)
        glyphs[index].advance_x += font->letter_spacing;
    for (index = 0u; index < output_count; ++index)
        run->advance_x += glyphs[index].advance_x;
    if (output_count > run->glyph_capacity) {
        run->glyph_count = output_count;
        run->advance_x = 0.0;
        free(temporary);
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    if (direction == FONT_ENGINE_DIRECTION_RTL) {
        for (index = 0u; index < output_count; ++index)
            run->glyphs[index] = glyphs[output_count - index - 1u];
    }
    run->glyph_count = output_count;
    free(temporary);
    return FONT_ENGINE_OK;
}
