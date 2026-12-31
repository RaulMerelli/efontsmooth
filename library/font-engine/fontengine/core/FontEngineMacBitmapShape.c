#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineSfntMacBitmap.h"
#include "fontengine/reader/SfntMacCjk.h"

#include <math.h>
#include <stdlib.h>

FontEngineStatus font_engine_shape_mac_bitmap_sfnt(const FontEngineFont *font, const uint32_t *text,
                                                          uint32_t text_length,
                                                          FontEngineTextDirection direction,
                                                          FontEngineGlyphRun *run)
{
    FontEngineGlyph *glyphs;
    FontEngineGlyph *temporary = 0;
    FontEngineMacBitmapSfntView view;
    FontEngineStatus status;
    uint32_t index, count = 0u;
    if (font == 0 || run == 0 || (text_length != 0u && text == 0) ||
        (run->glyph_capacity != 0u && run->glyphs == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (font->face_info.units_per_em <= 0.0 || !(font->em_size > 0.0) || !isfinite(font->em_size) ||
        direction == FONT_ENGINE_DIRECTION_TTB || direction == FONT_ENGINE_DIRECTION_BTT)
        return FONT_ENGINE_UNSUPPORTED;
    status = font_engine_mac_bitmap_sfnt_open(font->source_bytes, font->source_byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    glyphs = run->glyphs;
    if (text_length > run->glyph_capacity) {
        if ((size_t)text_length > ((size_t)-1) / sizeof(*glyphs))
            return FONT_ENGINE_OUT_OF_MEMORY;
        temporary = (FontEngineGlyph *)malloc((size_t)text_length * sizeof(*glyphs));
        if (temporary == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        glyphs = temporary;
    }
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u; index < text_length;) {
        uint32_t consumed = 1u, glyph_id, advance, ppem;
        if (fe_sfnt_cmap_mac_sequence(&view.directory, &view.info, text + index, text_length - index,
                                       &consumed, &glyph_id)) {
            FontEngineMacBitmapGlyph bitmap;
            status = font_engine_mac_bitmap_sfnt_view_glyph(&view, glyph_id, font->em_size, &bitmap);
            if (status == FONT_ENGINE_OK) {
                advance = bitmap.advance;
                ppem = bitmap.ppem;
            }
        } else {
            status = font_engine_mac_bitmap_sfnt_view_map(&view, text[index], font->em_size, &glyph_id,
                                                             &advance, &ppem);
        }
        if (status != FONT_ENGINE_OK || ppem == 0u) {
            free(temporary);
            run->advance_x = 0.0;
            run->advance_y = 0.0;
            return status != FONT_ENGINE_OK ? status : FONT_ENGINE_INVALID_FONT;
        }
        glyphs[count].glyph_id = glyph_id;
        glyphs[count].face_identity = font->face_identity;
        glyphs[count].cluster_start = index;
        glyphs[count].cluster_length = consumed;
        glyphs[count].advance_x = (double)advance * font->em_size / ppem +
                                  (text[index] == 0x20u ? font->word_spacing : 0.0);
        glyphs[count].advance_y = 0.0;
        glyphs[count].offset_x = 0.0;
        glyphs[count].offset_y = 0.0;
        ++count;
        index += consumed;
    }
    if (direction == FONT_ENGINE_DIRECTION_RTL) {
        for (index = 0u; index < count / 2u; ++index) {
            FontEngineGlyph swap = glyphs[index];
            glyphs[index] = glyphs[count - index - 1u];
            glyphs[count - index - 1u] = swap;
        }
    }
    for (index = 0u; index < count; ++index) {
        if (index + 1u < count)
            glyphs[index].advance_x += font->letter_spacing;
        run->advance_x += glyphs[index].advance_x;
    }
    if (temporary != 0 && count <= run->glyph_capacity) {
        uint32_t i;
        for (i = 0u; i < count; ++i)
            run->glyphs[i] = temporary[i];
    }
    free(temporary);
    if (count > run->glyph_capacity) {
        run->glyph_count = count;
        run->advance_x = 0.0;
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    run->glyph_count = count;
    return FONT_ENGINE_OK;
}
