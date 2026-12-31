#include "fontengine/core/FontEngineInternal.h"

#include <string.h>

static const FontEngineType1MapEntry *find_type1_glyph(const FontEngineFont *font, uint32_t codepoint)
{
    uint32_t low = 0u;
    uint32_t high = font->type1_map_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (font->type1_map[middle].codepoint < codepoint)
            low = middle + 1u;
        else if (font->type1_map[middle].codepoint > codepoint)
            high = middle;
        else
            return &font->type1_map[middle];
    }
    return 0;
}

int font_engine_type1_exact_named_sequence(const FontEngineFont *font, const uint32_t *text,
                                               uint32_t text_length)
{
    if (font == 0 || text == 0 || text_length < 2u)
        return 0;
    return font_engine_postscript_sequence_is_exact(&font->type1_sequence_map, text, text_length);
}

static void type1_cluster_base(const FontEngineFont *font, const uint32_t *text, uint32_t length,
                               uint32_t *glyph, uint32_t *consumed, double *advance, double *advance_y)
{
    const FontEnginePostscriptSequenceEntry *sequence =
        font_engine_postscript_sequence_find(&font->type1_sequence_map, text, length);
    const FontEngineType1MapEntry *single;
    if (sequence != 0) {
        *glyph = sequence->glyph_index;
        *consumed = sequence->scalar_count;
        *advance = sequence->advance;
        *advance_y = sequence->advance_y;
        return;
    }
    single = find_type1_glyph(font, text[0]);
    *glyph = single == 0 ? font->type1_notdef_index : single->glyph_index;
    *consumed = 1u;
    *advance = single == 0 ? font->type1_notdef_advance : single->advance;
    *advance_y = single == 0 ? font->type1_notdef_advance_y : single->advance_y;
}

static FontEngineStatus type1_cluster(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                          const uint32_t *text, uint32_t length, int ligatures,
                                          uint32_t *glyph, uint32_t *consumed, double *advance, double *advance_y)
{
    type1_cluster_base(font, text, length, glyph, consumed, advance, advance_y);
    while (ligatures && font->type1_afm_indices != 0 && font->type1_afm_glyphs != 0 &&
           *consumed < length) {
        uint32_t next, next_length, first_afm = font->type1_afm_indices[*glyph];
        uint32_t second_afm, result;
        double unused_x, unused_y;
        const AfmLigaturePair *pair;
        FontEngineType1GlyphInfo info;
        FontEngineStatus status;
        type1_cluster_base(font, text + *consumed, length - *consumed, &next, &next_length,
                           &unused_x, &unused_y);
        second_afm = font->type1_afm_indices[next];
        if (first_afm == (uint32_t)-1 || second_afm == (uint32_t)-1)
            break;
        pair = fe_afm_ligature_find(font, first_afm, second_afm);
        if (pair == 0)
            break;
        result = font->type1_afm_glyphs[pair->result];
        if (result == (uint32_t)-1)
            break;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->type1.glyph(font->type1_view, result, &info);
        if (status != FONT_ENGINE_OK)
            return status;
        *glyph = result;
        *advance = info.advance;
        *advance_y = info.advance_y;
        *consumed += next_length;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_type1_supports_character(const FontEngineFont *font,
                                                             const FontEngineReaderAbi *reader,
                                                             uint32_t codepoint, int *out_supported)
{
    if (font == 0 || reader == 0 || out_supported == 0 || font->type1_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_supported = find_type1_glyph(font, codepoint) != 0;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_type1_shape(const FontEngineFont *font,
                                                const FontEngineReaderAbi *reader, const uint32_t *text,
                                                uint32_t text_length, FontEngineTextDirection direction,
                                                int kerning_enabled, int ligatures, FontEngineGlyphRun *run)
{
    FontEngineGlyph *glyphs;
    double scale;
    uint32_t index, cursor, required_count = 0u;
    if (font == 0 || reader == 0 || run == 0 || font->type1_view == 0 ||
        font->face_info.units_per_em <= 0.0 || font->em_size <= 0.0 || (text_length != 0u && text == 0) ||
        (direction != FONT_ENGINE_DIRECTION_LTR && direction != FONT_ENGINE_DIRECTION_RTL))
        return FONT_ENGINE_INVALID_ARGUMENT;
    cursor = 0u;
    while (cursor < text_length) {
        uint32_t glyph, consumed;
        double advance, advance_y;
        FontEngineStatus status = type1_cluster(font, reader, text + cursor, text_length - cursor,
                                                    ligatures, &glyph, &consumed, &advance, &advance_y);
        if (status != FONT_ENGINE_OK)
            return status;
        cursor += consumed;
        ++required_count;
    }
    run->glyph_count = required_count;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    if (run->glyph_capacity < required_count)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    scale = font->em_size / font->face_info.units_per_em;
    glyphs = run->glyphs;
    cursor = 0u;
    for (index = 0u; index < required_count; ++index) {
        uint32_t cluster_start = cursor, cluster_length = 1u;
        uint32_t output_index =
            direction == FONT_ENGINE_DIRECTION_RTL ? required_count - index - 1u : index;
        uint32_t glyph_index;
        double advance, advance_y;
        FontEngineStatus status = type1_cluster(font, reader, text + cursor, text_length - cursor,
                                                    ligatures, &glyph_index, &cluster_length,
                                                    &advance, &advance_y);
        if (status != FONT_ENGINE_OK)
            return status;
        glyphs[output_index].glyph_id = glyph_index;
        glyphs[output_index].face_identity = font->face_identity;
        glyphs[output_index].cluster_start = cluster_start;
        glyphs[output_index].cluster_length = cluster_length;
        glyphs[output_index].advance_x =
            advance * scale + (index + 1u < required_count ? font->letter_spacing : 0.0) +
            (cluster_length == 1u && text[cursor] == 0x20u ? font->word_spacing : 0.0);
        glyphs[output_index].advance_y = -advance_y * scale;
        glyphs[output_index].offset_x = 0.0;
        glyphs[output_index].offset_y = 0.0;
        run->advance_x += glyphs[output_index].advance_x;
        run->advance_y += glyphs[output_index].advance_y;
        if (kerning_enabled && direction == FONT_ENGINE_DIRECTION_LTR && index != 0u &&
            font->type1_afm_indices != 0 && reader->afm_kerning != 0) {
            uint32_t left = font->type1_afm_indices[glyphs[index - 1u].glyph_id];
            uint32_t right = font->type1_afm_indices[glyph_index];
            if (left != (uint32_t)-1 && right != (uint32_t)-1) {
                double x, y;
                FontEngineStatus status = reader->afm_kerning(font->afm_view, left, right, 0u, &x, &y);
                if (status == FONT_ENGINE_OK) {
                    x *= font->em_size / 1000.0;
                    y *= font->em_size / 1000.0;
                    glyphs[index - 1u].advance_x += x;
                    glyphs[index - 1u].advance_y -= y;
                    run->advance_x += x;
                    run->advance_y -= y;
                } else if (status != FONT_ENGINE_NOT_FOUND)
                    return status;
            }
        }
        cursor += cluster_length;
    }
    return FONT_ENGINE_OK;
}

static void scale_type1_command(FontEngineOutlineCommand *command, double scale)
{
    if (command->opcode == FONT_ENGINE_OUTLINE_MOVE || command->opcode == FONT_ENGINE_OUTLINE_LINE) {
        command->x1 *= scale;
        command->y1 *= scale;
    } else if (command->opcode == FONT_ENGINE_OUTLINE_QUADRATIC ||
               command->opcode == FONT_ENGINE_OUTLINE_CUBIC) {
        command->x1 *= scale;
        command->y1 *= scale;
        command->x2 *= scale;
        command->y2 *= scale;
        if (command->opcode == FONT_ENGINE_OUTLINE_CUBIC) {
            command->x3 *= scale;
            command->y3 *= scale;
        }
    }
}

FontEngineStatus font_engine_type1_scale_glyph_outline(const FontEngineFont *font,
                                                              const FontEngineReaderAbi *reader,
                                                              uint32_t glyph_id,
                                                              FontEngineOutlineCommand *commands,
                                                              uint32_t capacity, uint32_t *out_count)
{
    FontEngineStatus status;
    uint32_t index;
    if (font == 0 || reader == 0 || reader->type1.glyph_outline == 0 || font->type1_view == 0 ||
        out_count == 0 || (commands == 0 && capacity != 0u) || font->face_info.units_per_em <= 0.0 ||
        font->em_size <= 0.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = reader->type1.glyph_outline(font->type1_view, glyph_id, commands, capacity, out_count);
    if (status != FONT_ENGINE_OK)
        return status;
    if (commands == 0 && capacity == 0u)
        return *out_count == 0u ? FONT_ENGINE_OK : FONT_ENGINE_BUFFER_TOO_SMALL;
    for (index = 0u; index < *out_count; ++index)
        scale_type1_command(&commands[index], font->em_size / font->face_info.units_per_em);
    return FONT_ENGINE_OK;
}
