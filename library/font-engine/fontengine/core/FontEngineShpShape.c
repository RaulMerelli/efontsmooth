#include "fontengine/core/FontEngineInternal.h"

#include <stdlib.h>

static const FontEngineShpMapEntry *find_shp_glyph(const FontEngineFont *font, uint32_t codepoint)
{
    uint32_t low = 0u;
    uint32_t high = font->shp_map_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (font->shp_map[middle].codepoint < codepoint)
            low = middle + 1u;
        else if (font->shp_map[middle].codepoint > codepoint)
            high = middle;
        else
            return &font->shp_map[middle];
    }
    return 0;
}

FontEngineStatus font_engine_shp_supports_character(const FontEngineFont *font, uint32_t codepoint,
                                                           int *out_supported)
{
    if (font == 0 || out_supported == 0 || font->shp_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_supported = find_shp_glyph(font, codepoint) != 0;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shp_shape(const FontEngineFont *font, const uint32_t *text,
                                              const FontEngineReaderAbi *reader, uint32_t text_length,
                                              FontEngineTextDirection direction,
                                              FontEngineGlyphRun *run)
{
    uint32_t index;
    double scale;
    int vertical = direction == FONT_ENGINE_DIRECTION_TTB;
    if (font == 0 || reader == 0 || reader->shp.glyph_vector == 0 || run == 0 || font->shp_view == 0 ||
        font->face_info.units_per_em <= 0.0 || font->em_size <= 0.0 || (text_length != 0u && text == 0) ||
        (direction != FONT_ENGINE_DIRECTION_LTR && direction != FONT_ENGINE_DIRECTION_RTL &&
         !vertical))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (vertical && (font->shp_info.modes != 2u || reader->shp_glyph_vector_vertical == 0))
        return FONT_ENGINE_UNSUPPORTED;
    if (font->shp_map_count == 0u && text_length != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (run->glyph_capacity < text_length) {
        run->glyph_count = text_length;
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    scale = font->em_size / font->face_info.units_per_em;
    if (scale <= 0.0 || scale > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u; index < text_length; ++index) {
        uint32_t input_index = direction == FONT_ENGINE_DIRECTION_RTL ? text_length - index - 1u : index;
        const FontEngineShpMapEntry *entry = find_shp_glyph(font, text[input_index]);
        double advance = font->shp_notdef_advance;
        uint32_t required = 0u;
        FontEngineStatus status;
        if (vertical) {
            uint32_t glyph_index = entry == 0 ? font->shp_notdef_index : entry->glyph_index;
            status =
                reader->shp_glyph_vector_vertical(font->shp_view, glyph_index, 0, 0u, &required, &advance);
        } else if (entry != 0) {
            status = reader->shp.glyph_vector(font->shp_view, entry->glyph_index, 0, 0u, &required, &advance);
        } else {
            status = FONT_ENGINE_OK;
        }
        if (status != FONT_ENGINE_BUFFER_TOO_SMALL && status != FONT_ENGINE_OK)
            return status;
        run->glyphs[index].glyph_id = entry == 0 ? font->shp_notdef_index : entry->glyph_index;
        run->glyphs[index].face_identity = font->face_identity;
        run->glyphs[index].cluster_start = input_index;
        run->glyphs[index].cluster_length = 1u;
        {
            double spacing = (index + 1u < text_length ? font->letter_spacing : 0.0) +
                             (text[input_index] == 0x20u ? font->word_spacing : 0.0);
            run->glyphs[index].advance_x = vertical ? 0.0 : advance * scale + spacing;
            run->glyphs[index].advance_y = vertical ? -(advance * scale + spacing) : 0.0;
        }
        run->glyphs[index].offset_x = 0.0;
        run->glyphs[index].offset_y = 0.0;
        run->advance_x += run->glyphs[index].advance_x;
        run->advance_y += run->glyphs[index].advance_y;
    }
    run->glyph_count = text_length;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shp_vertical_vector(const FontEngineFont *font, uint32_t glyph_id,
                                                        FontEngineVectorCommand **out_commands,
                                                        uint32_t *out_count)
{
    FontEngineStatus status;
    uint32_t count = 0u;
    FontEngineVectorCommand *commands;
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    double advance, scale;
    uint32_t index;
    *out_commands = 0;
    *out_count = 0u;
    if (font->source_kind != FONT_ENGINE_SOURCE_SHP || font->shp_view == 0 ||
        font->face_info.units_per_em <= 0.0 || reader == 0 || reader->shp_glyph_vector_vertical == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->shp_glyph_vector_vertical(font->shp_view, glyph_id, 0, 0u, &count, &advance);
    if (status != FONT_ENGINE_BUFFER_TOO_SMALL)
        return status;
    if (count == 0u || count > (uint32_t)(((size_t)-1) / sizeof(*commands)))
        return FONT_ENGINE_INVALID_FONT;
    commands = (FontEngineVectorCommand *)malloc((size_t)count * sizeof(*commands));
    if (commands == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    status = reader->shp_glyph_vector_vertical(font->shp_view, glyph_id, commands, count, &count, &advance);
    if (status != FONT_ENGINE_OK) {
        free(commands);
        return status;
    }
    scale = font->em_size / font->face_info.units_per_em;
    if (!(scale > 0.0) || scale > 1000000.0) {
        free(commands);
        return FONT_ENGINE_INVALID_ARGUMENT;
    }
    for (index = 0u; index < count; ++index) {
        commands[index].x1 *= scale;
        commands[index].y1 *= scale;
        commands[index].x2 *= scale;
        commands[index].y2 *= scale;
        commands[index].x3 *= scale;
        commands[index].y3 *= scale;
        commands[index].stroke_width *= scale;
    }
    *out_commands = commands;
    *out_count = count;
    return FONT_ENGINE_OK;
}
