#include "fontengine/core/FontEngineGlyphImageTransform.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include "fontengine/reader/SfntTrueTypeOverlap.h"

uint32_t font_engine_glyph_image_fill_flags(const FontEngineFont *font, uint32_t glyph_id)
{
    if (font->source_kind == FONT_ENGINE_SOURCE_SFNT && font->sfnt_view != 0) {
        /* CFF2 permits overlapping contours without a per-glyph overlap flag. */
        if ((!font->sfnt_view->info.has_glyf && font->sfnt_view->has_cff2) ||
            (font->sfnt_view->info.has_glyf &&
             fe_sfnt_truetype_has_overlap(&font->sfnt_view->overlap, glyph_id)))
            return FONT_ENGINE_INTERNAL_EXACT_FILL;
    }
    return 0u;
}

void font_engine_glyph_image_transform_point(const double transform[6], double *x, double *y)
{
    double old_x = *x;
    double old_y = *y;
    *x = transform[0] * old_x + transform[2] * old_y + transform[4];
    *y = transform[1] * old_x + transform[3] * old_y + transform[5];
}

void font_engine_outline_slant(FontEngineOutlineCommand *commands, uint32_t count, double slant)
{
    uint32_t index;
    if (slant == 0.0 || commands == 0)
        return;
    for (index = 0u; index < count; ++index) {
        FontEngineOutlineCommand *command = &commands[index];
        if (command->opcode == FONT_ENGINE_OUTLINE_MOVE || command->opcode == FONT_ENGINE_OUTLINE_LINE ||
            command->opcode == FONT_ENGINE_OUTLINE_QUADRATIC || command->opcode == FONT_ENGINE_OUTLINE_CUBIC)
            command->x1 += slant * command->y1;
        if (command->opcode == FONT_ENGINE_OUTLINE_QUADRATIC || command->opcode == FONT_ENGINE_OUTLINE_CUBIC)
            command->x2 += slant * command->y2;
        if (command->opcode == FONT_ENGINE_OUTLINE_CUBIC)
            command->x3 += slant * command->y3;
    }
}

int font_engine_glyph_image_transform_valid(const double transform[6])
{
    uint32_t index;
    for (index = 0u; index < 6u; ++index)
        if (!(transform[index] == transform[index]) || transform[index] < -1000000.0 ||
            transform[index] > 1000000.0)
            return 0;
    return 1;
}

void font_engine_glyph_image_scale_command(FontEngineOutlineCommand *command, double scale)
{
    if (command->opcode == FONT_ENGINE_OUTLINE_MOVE || command->opcode == FONT_ENGINE_OUTLINE_LINE ||
        command->opcode == FONT_ENGINE_OUTLINE_QUADRATIC ||
        command->opcode == FONT_ENGINE_OUTLINE_CUBIC) {
        command->x1 *= scale;
        command->y1 *= scale;
    }
    if (command->opcode == FONT_ENGINE_OUTLINE_QUADRATIC ||
        command->opcode == FONT_ENGINE_OUTLINE_CUBIC) {
        command->x2 *= scale;
        command->y2 *= scale;
    }
    if (command->opcode == FONT_ENGINE_OUTLINE_CUBIC) {
        command->x3 *= scale;
        command->y3 *= scale;
    }
}

void font_engine_glyph_image_scale_lcd_command(FontEngineOutlineCommand *command, int vertical,
                                                   int samples_per_pixel, double phase)
{
    if (command->opcode == FONT_ENGINE_OUTLINE_MOVE || command->opcode == FONT_ENGINE_OUTLINE_LINE ||
        command->opcode == FONT_ENGINE_OUTLINE_QUADRATIC ||
        command->opcode == FONT_ENGINE_OUTLINE_CUBIC) {
        if (vertical)
            command->y1 = command->y1 * samples_per_pixel - phase * samples_per_pixel;
        else
            command->x1 = command->x1 * samples_per_pixel + phase * samples_per_pixel;
    }
    if (command->opcode == FONT_ENGINE_OUTLINE_QUADRATIC ||
        command->opcode == FONT_ENGINE_OUTLINE_CUBIC) {
        if (vertical)
            command->y2 = command->y2 * samples_per_pixel - phase * samples_per_pixel;
        else
            command->x2 = command->x2 * samples_per_pixel + phase * samples_per_pixel;
    }
    if (command->opcode == FONT_ENGINE_OUTLINE_CUBIC) {
        if (vertical)
            command->y3 = command->y3 * samples_per_pixel - phase * samples_per_pixel;
        else
            command->x3 = command->x3 * samples_per_pixel + phase * samples_per_pixel;
    }
}
