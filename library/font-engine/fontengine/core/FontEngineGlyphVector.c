#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineFallback.h"

#include <stdlib.h>
#include <string.h>

static FontEngineStatus outline_to_vector(const FontEngineOutlineCommand *outline,
                                             uint32_t outline_count, FontEngineVectorCommand *vectors)
{
    uint32_t index;
    double current_x = 0.0, current_y = 0.0, start_x = 0.0, start_y = 0.0;
    for (index = 0u; index < outline_count; ++index) {
        FontEngineVectorCommand *vector = &vectors[index];
        memset(vector, 0, sizeof(*vector));
        switch (outline[index].opcode) {
        case FONT_ENGINE_OUTLINE_MOVE:
            vector->opcode = FONT_ENGINE_VECTOR_MOVE;
            vector->x1 = outline[index].x1;
            vector->y1 = outline[index].y1;
            current_x = start_x = vector->x1;
            current_y = start_y = vector->y1;
            break;
        case FONT_ENGINE_OUTLINE_LINE:
            vector->opcode = FONT_ENGINE_VECTOR_LINE;
            vector->x1 = outline[index].x1;
            vector->y1 = outline[index].y1;
            current_x = vector->x1;
            current_y = vector->y1;
            break;
        case FONT_ENGINE_OUTLINE_QUADRATIC:
            vector->opcode = FONT_ENGINE_VECTOR_CUBIC;
            vector->x1 = current_x + (outline[index].x1 - current_x) * (2.0 / 3.0);
            vector->y1 = current_y + (outline[index].y1 - current_y) * (2.0 / 3.0);
            vector->x2 = outline[index].x2 + (outline[index].x1 - outline[index].x2) * (2.0 / 3.0);
            vector->y2 = outline[index].y2 + (outline[index].y1 - outline[index].y2) * (2.0 / 3.0);
            vector->x3 = outline[index].x2;
            vector->y3 = outline[index].y2;
            current_x = vector->x3;
            current_y = vector->y3;
            break;
        case FONT_ENGINE_OUTLINE_CUBIC:
            vector->opcode = FONT_ENGINE_VECTOR_CUBIC;
            vector->x1 = outline[index].x1;
            vector->y1 = outline[index].y1;
            vector->x2 = outline[index].x2;
            vector->y2 = outline[index].y2;
            vector->x3 = outline[index].x3;
            vector->y3 = outline[index].y3;
            current_x = vector->x3;
            current_y = vector->y3;
            break;
        case FONT_ENGINE_OUTLINE_CLOSE:
            vector->opcode = FONT_ENGINE_VECTOR_CLOSE;
            current_x = start_x;
            current_y = start_y;
            break;
        default:
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    memset(&vectors[outline_count], 0, sizeof(vectors[outline_count]));
    vectors[outline_count].opcode = FONT_ENGINE_VECTOR_FILL;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_glyph_vector(FontEngine *engine, const FontEngineFont *font,
                                                 uint64_t face_identity, uint32_t glyph_id,
                                                 FontEngineVectorCommand *commands, uint32_t capacity,
                                                 uint32_t *out_count)
{
    const FontEngineReaderAbi *reader;
    FontEngineOutlineCommand *outline;
    FontEngineStatus status;
    uint32_t outline_count = 0u, required;
    uint32_t index;
    double scale;
    const FontEngineFont *selected_font;
    if (engine == 0 || font == 0 || out_count == 0 || (commands == 0 && capacity != 0u) ||
        face_identity == 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    selected_font = font_engine_font_for_face(font, face_identity);
    if (selected_font == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (selected_font != font)
        return font_engine_glyph_vector(engine, selected_font, face_identity, glyph_id, commands,
                                            capacity, out_count);
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    if (reader == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (font->source_kind == FONT_ENGINE_SOURCE_TYPE3)
        return font_engine_type3_glyph_vector(font, reader, glyph_id, commands, capacity, out_count);
    if (font->source_kind == FONT_ENGINE_SOURCE_SHP) {
        double advance = 0.0;
        if (font->shp_view == 0 || reader->shp.glyph_vector == 0 || font->face_info.units_per_em <= 0.0 ||
            font->em_size <= 0.0)
            return FONT_ENGINE_UNSUPPORTED;
        status = reader->shp.glyph_vector(font->shp_view, glyph_id, commands, capacity, out_count, &advance);
        if (status != FONT_ENGINE_OK)
            return status;
        scale = font->em_size / font->face_info.units_per_em;
        if (scale <= 0.0 || scale > 1000000.0)
            return FONT_ENGINE_INVALID_ARGUMENT;
        for (index = 0u; index < *out_count; ++index) {
            commands[index].x1 *= scale;
            commands[index].y1 *= scale;
            commands[index].x2 *= scale;
            commands[index].y2 *= scale;
            commands[index].x3 *= scale;
            commands[index].y3 *= scale;
            commands[index].stroke_width *= scale;
        }
        return FONT_ENGINE_OK;
    }
    {
        status = font_engine_glyph_outline(engine, font, face_identity, glyph_id, 0, 0u, &outline_count);
        if (status != FONT_ENGINE_OK && status != FONT_ENGINE_BUFFER_TOO_SMALL)
            return status;
        if (outline_count == 0u)
            return FONT_ENGINE_OK;
        if (outline_count == 0xffffffffu)
            return FONT_ENGINE_OUT_OF_MEMORY;
        required = outline_count + 1u;
        *out_count = required;
        if (commands == 0 && capacity == 0u)
            return FONT_ENGINE_BUFFER_TOO_SMALL;
        if (capacity < required)
            return FONT_ENGINE_BUFFER_TOO_SMALL;
        if (outline_count > (uint32_t)(((size_t)-1) / sizeof(*outline)))
            return FONT_ENGINE_OUT_OF_MEMORY;
        outline = (FontEngineOutlineCommand *)malloc((size_t)outline_count * sizeof(*outline));
        if (outline == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        status = font_engine_glyph_outline(engine, font, face_identity, glyph_id, outline, outline_count,
                                               &outline_count);
        if (status == FONT_ENGINE_OK) {
            status = outline_to_vector(outline, outline_count, commands);
            if (status == FONT_ENGINE_OK && font->source_kind == FONT_ENGINE_SOURCE_TYPE1 &&
                font->type1_paint_type == 2u) {
                scale = font->em_size / font->face_info.units_per_em;
                if (scale <= 0.0 || scale > 1000000.0) {
                    status = FONT_ENGINE_INVALID_ARGUMENT;
                } else {
                    commands[required - 1u].opcode = FONT_ENGINE_VECTOR_STROKE;
                    commands[required - 1u].stroke_width = font->type1_stroke_width * scale;
                    commands[required - 1u].line_cap = 0u;
                }
            }
        }
        free(outline);
        return status;
    }
}
