#include "fontengine/core/FontEngineShapeSfnt.h"
#include "fontengine/core/FontEngineShapeArabic.h"
#include "fontengine/core/FontEngineUnicodeMark.h"
#include "fontengine/core/FontEngineShapeGposMarks.h"
#include "fontengine/reader/SfntOutline.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"

FontEngineStatus font_engine_shape_sfnt_finish_direction(
    const FontEngineFont *font, const FontEngineReaderAbi *reader, const uint32_t *text,
    uint32_t text_length, uint32_t script_tag, FontEngineTextDirection direction,
    FontEngineGlyph *glyphs, uint32_t *count, uint32_t capacity)
{
    uint32_t index;
    FontEngineStatus status;
    if (script_tag == 0x73797263u && direction == FONT_ENGINE_DIRECTION_RTL) {
        status = font_engine_shape_syriac_restore_controls(font, reader, text, text_length, glyphs, count, capacity);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    if (direction == FONT_ENGINE_DIRECTION_RTL || direction == FONT_ENGINE_DIRECTION_BTT) {
        for (index = 0u; index < *count / 2u; ++index) {
            FontEngineGlyph temporary = glyphs[index];
            glyphs[index] = glyphs[*count - index - 1u];
            glyphs[*count - index - 1u] = temporary;
        }
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shape_sfnt_recalculate_advances(
    const FontEngineFont *font, const FontEngineReaderAbi *reader, const uint32_t *text,
    uint32_t text_length, FontEngineGlyph *glyphs, uint32_t glyph_count, int vertical, int indic,
    const SfntGposPlan *gpos_plan, double flow_sign, double scale, FontEngineGlyphRun *run)
{
    uint32_t index;
    if (font == 0 || reader == 0 || text == 0 || (glyph_count != 0u && glyphs == 0) || run == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u; index < glyph_count; ++index) {
        FontEngineGlyph *glyph = &glyphs[index];
        uint32_t codepoint;
        double letter_spacing = 0.0;
        double advance;
        if (glyph->cluster_start >= text_length)
            return FONT_ENGINE_INVALID_FONT;
        codepoint = text[glyph->cluster_start];
        if (index + 1u < glyph_count && glyphs[index + 1u].cluster_start < text_length &&
            font_engine_unicode_mark_class(text[glyphs[index + 1u].cluster_start]) == 0)
            letter_spacing = font->letter_spacing;
        if (vertical != 0) {
            double horizontal_advance, origin_y;
            FontEngineStatus status;
            if (reader->sfnt_vertical_origin_y == 0)
                return FONT_ENGINE_UNSUPPORTED;
            status = font_engine_sfnt_view_glyph_advance(font->sfnt_view, glyph->glyph_id,
                                                             &horizontal_advance);
            if (status != FONT_ENGINE_OK)
                return status;
            status = reader->sfnt_vertical_origin_y(font->sfnt_view, glyph->glyph_id, &origin_y);
            if (status == FONT_ENGINE_UNSUPPORTED || status == FONT_ENGINE_NOT_FOUND)
                origin_y = font->face_info.ascent;
            else if (status != FONT_ENGINE_OK)
                return status;
            /* Convert the vertical pen origin to the horizontal outline origin before GPOS. */
            glyph->offset_x = -horizontal_advance * 0.5 * scale;
            glyph->offset_y = -origin_y * scale;
            if (font_engine_unicode_mark_class(codepoint) == 1 &&
                (glyph->glyph_id != 0u || codepoint < 0x0e00u || codepoint > 0x0effu)) {
                glyph->advance_x = 0.0;
                glyph->advance_y = letter_spacing;
                run->advance_y += glyph->advance_y;
                continue;
            }
            if (reader->sfnt_vertical_advance == 0)
                return FONT_ENGINE_UNSUPPORTED;
            {
                FontEngineStatus status =
                    reader->sfnt_vertical_advance(font->sfnt_view, glyph->glyph_id, &advance);
                if (status != FONT_ENGINE_OK)
                    return status;
            }
            glyph->advance_x = 0.0;
            glyph->advance_y = flow_sign * (advance * scale + letter_spacing +
                                            (codepoint == 0x0020u ? font->word_spacing : 0.0));
            run->advance_y += glyph->advance_y;
            continue;
        }
        if (codepoint == 0x200cu || codepoint == 0x200du)
            glyph->advance_x = 0.0;
        else if (!indic && font_engine_shape_glyph_is_mark(gpos_plan, text, text_length, glyph) &&
                 ((codepoint >= 0x0e00u && codepoint <= 0x0effu &&
                   font_engine_unicode_mark_class(codepoint) != 0) ||
                  font_engine_unicode_mark_class(codepoint) == 1))
            glyph->advance_x = letter_spacing;
        else {
            FontEngineStatus status =
                font_engine_sfnt_view_glyph_advance(font->sfnt_view, glyph->glyph_id, &advance);
            if (status != FONT_ENGINE_OK)
                return status;
            glyph->advance_x =
                advance * scale + letter_spacing + (codepoint == 0x0020u ? font->word_spacing : 0.0);
        }
        run->advance_x += glyph->advance_x;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shape_sfnt_glyph_for_text(
    const FontEngineFont *font, const FontEngineReaderAbi *reader, const uint32_t *text, uint32_t length,
    uint32_t *consumed, uint32_t *glyph, double *advance)
{
    *consumed = 1u;
    if (font_engine_sfnt_view_mac_sequence(font->sfnt_view, text, length, consumed, glyph))
        return font_engine_sfnt_view_glyph_advance(font->sfnt_view, *glyph, advance);
    return reader->glyph(font->sfnt_view, text[0], glyph, advance);
}
