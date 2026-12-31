#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineMacFondKern.h"
#include "fontengine/core/FontEnginePfmCodepage.h"

#include <stdlib.h>
#include <string.h>

FontEngineStatus font_engine_shape_mac_nfnt(const FontEngineFont *font, const uint32_t *text,
                                                   uint32_t text_length, FontEngineTextDirection direction,
                                                   int kerning_enabled, FontEngineGlyphRun *run)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineGlyph *glyphs;
    FontEngineGlyph *temporary = 0;
    double scale;
    uint32_t index, consumed;

    if (font == 0 || run == 0 || font->mac_nfnt_view == 0 || font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_FONT;
    if (reader == 0 || reader->mac.nfnt_glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (text_length != 0u && text == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (text_length > run->glyph_capacity) {
        if ((size_t)text_length > ((size_t)-1) / sizeof(*glyphs))
            return FONT_ENGINE_OUT_OF_MEMORY;
        temporary = (FontEngineGlyph *)malloc((size_t)text_length * sizeof(*glyphs));
        if (temporary == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        glyphs = temporary;
    } else {
        glyphs = run->glyphs;
    }
    scale = font->em_size / font->face_info.units_per_em;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u, consumed = 0u; consumed < text_length; ++index) {
        uint32_t input_index =
            direction == FONT_ENGINE_DIRECTION_RTL ? text_length - consumed - 1u : consumed;
        uint32_t cluster_length = 1u;
        uint32_t codepoint, code, required = 0u;
        FontEngineMacNfntGlyphInfo info;
        FontEngineStatus status;
        if (font->mac_nfnt_symbol && direction == FONT_ENGINE_DIRECTION_RTL &&
            text[input_index] == 0xf87fu && input_index > 0u) {
            --input_index;
            cluster_length = 2u;
        } else if (font->mac_nfnt_symbol && direction != FONT_ENGINE_DIRECTION_RTL &&
                   input_index + 1u < text_length && text[input_index + 1u] == 0xf87fu) {
            cluster_length = 2u;
        }
        code = 0xffffffffu;
        if (font->mac_nfnt_script && !font->mac_nfnt_symbol) {
            int rtl = direction == FONT_ENGINE_DIRECTION_RTL;
            code = font_engine_mac_script_sequence(
                (uint32_t)font->mac_nfnt_script, rtl ? text : text + input_index,
                rtl ? input_index + 1u : text_length - input_index, rtl, &cluster_length);
            if (rtl && cluster_length > 1u)
                input_index -= cluster_length - 1u;
        }
        codepoint = text[input_index];
        if (code == 0xffffffffu) {
            if (font->mac_nfnt_symbol && cluster_length == 2u)
                code = font_engine_mac_symbol_byte(codepoint, 1);
            else if (font->mac_nfnt_script)
                code = font_engine_mac_script_byte((uint32_t)font->mac_nfnt_script, codepoint,
                                                       direction == FONT_ENGINE_DIRECTION_RTL);
            else
                code = font_engine_mac_nfnt_byte(codepoint, 0, font->mac_nfnt_symbol);
        }

        if (code < font->mac_nfnt_info.first_character || code > font->mac_nfnt_info.last_character) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return FONT_ENGINE_NOT_FOUND;
        }
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->mac.nfnt_glyph(font->mac_nfnt_view, code - font->mac_nfnt_info.first_character,
                                        &info, 0, 0u, &required);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
            status = FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return status;
        }
        glyphs[index].glyph_id = code;
        glyphs[index].face_identity = font->face_identity;
        glyphs[index].cluster_start = input_index;
        glyphs[index].cluster_length = cluster_length;
        glyphs[index].advance_x = ((double)info.advance_8_8 / 256.0) * scale +
                                  (consumed + cluster_length < text_length ? font->letter_spacing : 0.0) +
                                  (codepoint == 0x20u ? font->word_spacing : 0.0);
        if (kerning_enabled && index != 0u) {
            double kern = direction == FONT_ENGINE_DIRECTION_RTL
                              ? font_engine_mac_fond_kern(font, code, glyphs[index - 1u].glyph_id)
                              : font_engine_mac_fond_kern(font, glyphs[index - 1u].glyph_id, code);
            glyphs[index - 1u].advance_x += kern;
            run->advance_x += kern;
        }
        glyphs[index].advance_y = 0.0;
        glyphs[index].offset_x = 0.0;
        glyphs[index].offset_y = 0.0;
        run->advance_x += glyphs[index].advance_x;
        consumed += cluster_length;
    }
    if (index > run->glyph_capacity) {
        free(temporary);
        run->glyph_count = index;
        run->advance_x = 0.0;
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    if (temporary != 0 && index != 0u)
        memcpy(run->glyphs, temporary, (size_t)index * sizeof(*temporary));
    free(temporary);
    run->glyph_count = index;
    return FONT_ENGINE_OK;
}
