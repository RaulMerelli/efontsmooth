#include "fontengine/core/FontEngineInternal.h"

#include <string.h>

static int afm_cluster(const FontEngineFont *font, const uint32_t *text, uint32_t length,
                       int ligatures, uint32_t *glyph, uint32_t *consumed, double *advance)
{
    const FontEnginePostscriptSequenceEntry *sequence =
        font_engine_postscript_sequence_find(&font->afm_sequence_map, text, length);
    const FontEngineAfmMapEntry *single;
    if (sequence != 0) {
        *glyph = sequence->glyph_index;
        *consumed = sequence->scalar_count;
        *advance = sequence->advance;
    } else {
        single = font_engine_afm_find_entry(font, text[0]);
        if (single == 0) {
            if (font->source_kind != FONT_ENGINE_SOURCE_PFM || !font->has_pfm_default_glyph)
                return 0;
            *glyph = font->pfm_default_glyph;
            *advance = font->pfm_default_advance;
        } else {
            *glyph = single->glyph_index;
            *advance = single->advance;
        }
        *consumed = 1u;
    }
    while (ligatures && *consumed < length) {
        const uint32_t remaining = length - *consumed;
        const FontEnginePostscriptSequenceEntry *next_sequence =
            font_engine_postscript_sequence_find(&font->afm_sequence_map, text + *consumed, remaining);
        const AfmLigaturePair *pair;
        uint32_t next_glyph, next_length;
        if (next_sequence != 0) {
            next_glyph = next_sequence->glyph_index;
            next_length = next_sequence->scalar_count;
        } else {
            single = font_engine_afm_find_entry(font, text[*consumed]);
            if (single == 0)
                break;
            next_glyph = single->glyph_index;
            next_length = 1u;
        }
        pair = fe_afm_ligature_find(font, *glyph, next_glyph);
        if (pair == 0)
            break;
        *glyph = pair->result;
        *advance = pair->advance;
        *consumed += next_length;
    }
    return 1;
}

FontEngineStatus font_engine_afm_shape(const FontEngineFont *font, const uint32_t *text,
                                              uint32_t text_length, FontEngineTextDirection direction,
                                              int kerning_enabled, int ligatures, FontEngineGlyphRun *run)
{
    const FontEngineReaderAbi *reader;
    FontEngineAfmInfo afm_info;
    uint32_t index, cursor, required_count = 0u;
    int vertical;
    double scale;
    if (font == 0 || run == 0 || (font->afm_view == 0 && font->pfm_view == 0) ||
        font->face_info.units_per_em <= 0.0 || (text_length != 0u && text == 0))
        return FONT_ENGINE_INVALID_FONT;
    vertical = direction == FONT_ENGINE_DIRECTION_TTB;
    if (direction != FONT_ENGINE_DIRECTION_LTR && direction != FONT_ENGINE_DIRECTION_RTL &&
        vertical == 0)
        return FONT_ENGINE_UNSUPPORTED;
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    memset(&afm_info, 0, sizeof(afm_info));
    if (font->afm_view != 0) {
        if (reader == 0 || reader->afm_info == 0 || reader->afm_glyph_at == 0 ||
            (vertical != 0 && kerning_enabled != 0 && reader->afm_kerning == 0))
            return FONT_ENGINE_UNSUPPORTED;
        afm_info.struct_size = (uint32_t)sizeof(afm_info);
        afm_info.version = FONT_ENGINE_READER_ABI_VERSION;
        if (reader->afm_info(font->afm_view, &afm_info) != FONT_ENGINE_OK ||
            (vertical != 0 && afm_info.metrics_sets == 0u) ||
            (vertical == 0 && afm_info.metrics_sets == 1u))
            return FONT_ENGINE_UNSUPPORTED;
    } else if (vertical != 0)
        return FONT_ENGINE_UNSUPPORTED;
    cursor = 0u;
    while (cursor < text_length) {
        uint32_t glyph, consumed;
        double advance;
        if (!afm_cluster(font, text + cursor, text_length - cursor, ligatures, &glyph, &consumed, &advance))
            return FONT_ENGINE_NOT_FOUND;
        cursor += consumed;
        ++required_count;
    }
    run->glyph_count = required_count;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    if (required_count > run->glyph_capacity)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    scale = font->em_size / font->face_info.units_per_em;
    if (kerning_enabled != 0 && direction == FONT_ENGINE_DIRECTION_LTR &&
        (reader == 0 || (font->afm_view != 0 && reader->afm_kerning == 0) ||
         (font->pfm_view != 0 && reader->pfm_kerning == 0)))
        return FONT_ENGINE_UNSUPPORTED;
    cursor = 0u;
    for (index = 0u; index < required_count; ++index) {
        uint32_t cluster_start = cursor, cluster_length = 1u;
        uint32_t output_index =
            direction == FONT_ENGINE_DIRECTION_RTL ? required_count - index - 1u : index;
        uint32_t glyph_index;
        double advance, advance_x = 0.0, advance_y = 0.0;
        double letter_spacing, word_spacing;
        if (!afm_cluster(font, text + cursor, text_length - cursor, ligatures,
                         &glyph_index, &cluster_length, &advance))
            return FONT_ENGINE_NOT_FOUND;
        letter_spacing = index + 1u < required_count ? font->letter_spacing : 0.0;
        word_spacing = cluster_length == 1u && text[cursor] == 0x20u ? font->word_spacing : 0.0;
        if (run->glyphs == 0)
            return FONT_ENGINE_NOT_FOUND;
        if (vertical != 0) {
            FontEngineAfmGlyphInfo glyph_info;
            FontEngineStatus status;
            memset(&glyph_info, 0, sizeof(glyph_info));
            glyph_info.struct_size = (uint32_t)sizeof(glyph_info);
            glyph_info.version = FONT_ENGINE_READER_ABI_VERSION;
            status = reader->afm_glyph_at(font->afm_view, glyph_index, &glyph_info);
            if (status != FONT_ENGINE_OK)
                return status;
            if ((glyph_info.metric_flags & FONT_ENGINE_AFM_GLYPH_DIRECTION_1_X) != 0u)
                advance_x = glyph_info.direction_1_advance_x;
            else if ((afm_info.direction_flags[1] & FONT_ENGINE_AFM_DIR_HAS_CHAR_WIDTH) != 0u)
                advance_x = afm_info.char_width_x[1];
            else
                return FONT_ENGINE_UNSUPPORTED;
            if ((glyph_info.metric_flags & FONT_ENGINE_AFM_GLYPH_DIRECTION_1_Y) != 0u)
                advance_y = glyph_info.direction_1_advance_y;
            else if ((afm_info.direction_flags[1] & FONT_ENGINE_AFM_DIR_HAS_CHAR_WIDTH) != 0u)
                advance_y = afm_info.char_width_y[1];
            else
                return FONT_ENGINE_UNSUPPORTED;
            if ((glyph_info.metric_flags & FONT_ENGINE_AFM_GLYPH_VERTICAL_ORIGIN) != 0u) {
                run->glyphs[output_index].offset_x = -glyph_info.vertical_origin_x * scale;
                run->glyphs[output_index].offset_y = -glyph_info.vertical_origin_y * scale;
            } else if ((afm_info.metrics_flags & FONT_ENGINE_AFM_INFO_HAS_VVECTOR) != 0u) {
                run->glyphs[output_index].offset_x = -afm_info.vertical_vector_x * scale;
                run->glyphs[output_index].offset_y = -afm_info.vertical_vector_y * scale;
            }
        } else if (font->afm_view != 0) {
            FontEngineAfmGlyphInfo glyph_info;
            FontEngineStatus status;
            memset(&glyph_info, 0, sizeof(glyph_info));
            glyph_info.struct_size = (uint32_t)sizeof(glyph_info);
            glyph_info.version = FONT_ENGINE_READER_ABI_VERSION;
            status = reader->afm_glyph_at(font->afm_view, glyph_index, &glyph_info);
            if (status != FONT_ENGINE_OK)
                return status;
            if ((glyph_info.metric_flags & FONT_ENGINE_AFM_GLYPH_DIRECTION_0_Y) != 0u)
                advance_y = glyph_info.advance_y;
            else if ((afm_info.direction_flags[0] & FONT_ENGINE_AFM_DIR_HAS_CHAR_WIDTH) != 0u)
                advance_y = afm_info.char_width_y[0];
        }
        run->glyphs[output_index].glyph_id = glyph_index;
        run->glyphs[output_index].face_identity = font->face_identity;
        run->glyphs[output_index].cluster_start = cluster_start;
        run->glyphs[output_index].cluster_length = cluster_length;
        run->glyphs[output_index].advance_x =
            vertical != 0 ? advance_x * scale : advance * scale + letter_spacing + word_spacing;
        run->glyphs[output_index].advance_y =
            vertical != 0 ? (advance_y * scale - letter_spacing - word_spacing) : advance_y * scale;
        if (vertical == 0) {
            run->glyphs[output_index].offset_x = 0.0;
            run->glyphs[output_index].offset_y = 0.0;
        }
        run->advance_x += run->glyphs[output_index].advance_x;
        run->advance_y += run->glyphs[output_index].advance_y;
        if (kerning_enabled != 0 && direction == FONT_ENGINE_DIRECTION_LTR && index != 0u) {
            double adjustment_x, adjustment_y;
            FontEngineStatus status;
            if (font->afm_view != 0)
                status = reader->afm_kerning(font->afm_view, run->glyphs[output_index - 1u].glyph_id,
                                             glyph_index, 0u, &adjustment_x, &adjustment_y);
            else {
                status = reader->pfm_kerning(font->pfm_view, run->glyphs[output_index - 1u].glyph_id,
                                             glyph_index, &adjustment_x);
                adjustment_y = 0.0;
            }
            if (status == FONT_ENGINE_OK) {
                run->glyphs[output_index - 1u].advance_x += adjustment_x * scale;
                run->glyphs[output_index - 1u].advance_y += adjustment_y * scale;
                run->advance_x += adjustment_x * scale;
                run->advance_y += adjustment_y * scale;
            } else if (status != FONT_ENGINE_NOT_FOUND) {
                return status;
            }
        }
        if (kerning_enabled != 0 && vertical != 0 && index != 0u) {
            double adjustment_x, adjustment_y;
            FontEngineStatus status =
                reader->afm_kerning(font->afm_view, run->glyphs[output_index - 1u].glyph_id, glyph_index, 1u,
                                    &adjustment_x, &adjustment_y);
            if (status == FONT_ENGINE_OK) {
                double scaled_x = adjustment_x * scale;
                double scaled_y = adjustment_y * scale;
                run->glyphs[output_index - 1u].advance_x += scaled_x;
                run->glyphs[output_index - 1u].advance_y += scaled_y;
                run->advance_x += scaled_x;
                run->advance_y += scaled_y;
            } else if (status != FONT_ENGINE_NOT_FOUND) {
                return status;
            }
        }
        cursor += cluster_length;
    }
    return FONT_ENGINE_OK;
}
