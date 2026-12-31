#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineFallback.h"
#include "fontengine/core/FontEngineGlyphImageTransform.h"
#include "fontengine/reader/SfntOutline.h"

static void scale_outline_command(FontEngineOutlineCommand *command, double scale)
{
    switch (command->opcode) {
    case FONT_ENGINE_OUTLINE_MOVE:
    case FONT_ENGINE_OUTLINE_LINE:
        command->x1 *= scale;
        command->y1 *= scale;
        break;
    case FONT_ENGINE_OUTLINE_QUADRATIC:
        command->x1 *= scale;
        command->y1 *= scale;
        command->x2 *= scale;
        command->y2 *= scale;
        break;
    case FONT_ENGINE_OUTLINE_CUBIC:
        command->x1 *= scale;
        command->y1 *= scale;
        command->x2 *= scale;
        command->y2 *= scale;
        command->x3 *= scale;
        command->y3 *= scale;
        break;
    case FONT_ENGINE_OUTLINE_CLOSE:
    default:
        break;
    }
}

static void scale_os2_outline_command(FontEngineOutlineCommand *command, double scale)
{
    scale_outline_command(command, scale);
    switch (command->opcode) {
    case FONT_ENGINE_OUTLINE_MOVE:
    case FONT_ENGINE_OUTLINE_LINE:
        command->y1 = -command->y1;
        break;
    case FONT_ENGINE_OUTLINE_QUADRATIC:
        command->y1 = -command->y1;
        command->y2 = -command->y2;
        break;
    case FONT_ENGINE_OUTLINE_CUBIC:
        command->y1 = -command->y1;
        command->y2 = -command->y2;
        command->y3 = -command->y3;
        break;
    case FONT_ENGINE_OUTLINE_CLOSE:
    default:
        break;
    }
}

/* The reader adds (cell height - ascent) to top-down coordinates. */
static void scale_windows_fnt_outline_command(FontEngineOutlineCommand *command, double scale,
                                              double cell_height)
{
    switch (command->opcode) {
    case FONT_ENGINE_OUTLINE_MOVE:
    case FONT_ENGINE_OUTLINE_LINE:
        command->x1 *= scale;
        command->y1 = (cell_height - command->y1) * scale;
        break;
    case FONT_ENGINE_OUTLINE_QUADRATIC:
        command->x1 *= scale;
        command->y1 = (cell_height - command->y1) * scale;
        command->x2 *= scale;
        command->y2 = (cell_height - command->y2) * scale;
        break;
    case FONT_ENGINE_OUTLINE_CUBIC:
        command->x1 *= scale;
        command->y1 = (cell_height - command->y1) * scale;
        command->x2 *= scale;
        command->y2 = (cell_height - command->y2) * scale;
        command->x3 *= scale;
        command->y3 = (cell_height - command->y3) * scale;
        break;
    case FONT_ENGINE_OUTLINE_CLOSE:
    default:
        break;
    }
}

FontEngineStatus font_engine_glyph_outline(FontEngine *engine, const FontEngineFont *font,
                                                  uint64_t face_identity, uint32_t glyph_id,
                                                  FontEngineOutlineCommand *commands, uint32_t capacity,
                                                  uint32_t *out_count)
{
    FontEngineStatus status;
    uint32_t index;
    double scale;
    const FontEngineFont *selected_font;

    if (engine == 0 || font == 0 || out_count == 0 || (commands == 0 && capacity != 0u) ||
        face_identity == 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    selected_font = font_engine_font_for_face(font, face_identity);
    if (selected_font == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (selected_font != font)
        return font_engine_glyph_outline(engine, selected_font, face_identity, glyph_id, commands,
                                             capacity, out_count);
    *out_count = 0u;
    if (font->source_kind == FONT_ENGINE_SOURCE_SVG_FONT)
        return font_engine_svg_glyph_outline(
            font, font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION), glyph_id, commands,
            capacity, out_count);
    if (font->source_kind == FONT_ENGINE_SOURCE_TYPE1) {
        status = font_engine_type1_scale_glyph_outline(
            font, font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION), glyph_id, commands,
            capacity, out_count);
        if (status == FONT_ENGINE_OK && font->synthetic_bold)
            status = font_engine_outline_embolden(commands, *out_count, font->em_size / 24.0);
        if (status == FONT_ENGINE_OK)
            font_engine_outline_slant(commands, *out_count, font->synthetic_slant);
        return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_TYPE3)
        return font_engine_type3_glyph_outline(
            font, font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION), glyph_id, commands,
            capacity, out_count);
    if (font->source_kind == FONT_ENGINE_SOURCE_SFN)
        return font_engine_sfn_glyph_outline(
            font, font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION), glyph_id, commands,
            capacity, out_count);
    if (font->source_kind == FONT_ENGINE_SOURCE_OS2_FNT) {
        const FontEngineReaderAbi *reader =
            font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
        int32_t advance;
        if ((font->os2_info.definition_flags & 1u) == 0u)
            return FONT_ENGINE_UNSUPPORTED;
        if (reader == 0 || reader->os2_outline == 0 || font->os2_view == 0)
            return FONT_ENGINE_UNSUPPORTED;
        if (glyph_id < font->os2_info.first_character || glyph_id > font->os2_info.last_character)
            return FONT_ENGINE_NOT_FOUND;
        if (font->face_info.units_per_em <= 0.0 || font->em_size <= 0.0 || font->em_size > 1000000.0)
            return FONT_ENGINE_INVALID_ARGUMENT;
        status = reader->os2_outline(font->os2_view, glyph_id - font->os2_info.first_character, commands,
                                     capacity, out_count, &advance);
        if (status != FONT_ENGINE_OK)
            return status;
        scale = font->em_size / font->face_info.units_per_em;
        if (scale <= 0.0 || scale > 1000000.0)
            return FONT_ENGINE_INVALID_ARGUMENT;
        for (index = 0u; index < *out_count; ++index)
            scale_os2_outline_command(&commands[index], scale);
        return FONT_ENGINE_OK;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_WINDOWS_FNT) {
        const FontEngineReaderAbi *reader =
            font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
        int32_t advance;
        if (reader == 0 || reader->windows_fnt_vector_outline == 0 || font->windows_fnt_view == 0)
            return FONT_ENGINE_UNSUPPORTED;
        if (font->face_info.units_per_em <= 0.0 || font->em_size <= 0.0 || font->em_size > 1000000.0)
            return FONT_ENGINE_INVALID_ARGUMENT;
        status = reader->windows_fnt_vector_outline(font->windows_fnt_view, glyph_id, commands, capacity,
                                                    out_count, &advance);
        if (status != FONT_ENGINE_OK)
            return status;
        scale = font->em_size / font->face_info.units_per_em;
        if (scale <= 0.0 || scale > 1000000.0)
            return FONT_ENGINE_INVALID_ARGUMENT;
        for (index = 0u; index < *out_count; ++index)
            scale_windows_fnt_outline_command(&commands[index], scale, (double)font->windows_fnt_info.pixel_height);
        return FONT_ENGINE_OK;
    }
    if (font->source_kind != FONT_ENGINE_SOURCE_SFNT)
        return FONT_ENGINE_UNSUPPORTED;
    if (font->face_info.units_per_em <= 0.0 || font->em_size <= 0.0 || font->em_size > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    status =
        font_engine_sfnt_view_glyph_outline(font->sfnt_view, glyph_id, commands, capacity, out_count);
    if (status != FONT_ENGINE_OK)
        return status;
    scale = font->em_size / font->face_info.units_per_em;
    if (scale <= 0.0 || scale > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    for (index = 0u; index < *out_count; ++index)
        scale_outline_command(&commands[index], scale);
    if (font->synthetic_bold) {
        status = font_engine_outline_embolden(commands, *out_count, font->em_size / 24.0);
        if (status != FONT_ENGINE_OK) return status;
    }
    font_engine_outline_slant(commands, *out_count, font->synthetic_slant);
    return FONT_ENGINE_OK;
}
