#ifndef FONT_ENGINE_SHAPE_ARABIC_H
#define FONT_ENGINE_SHAPE_ARABIC_H

#include "fontengine/reader/SfntGsub.h"
#include "fontengine/core/FontEngineInternal.h"

uint32_t font_engine_arabic_form(const uint32_t *text, uint32_t text_length, uint32_t position);

FontEngineStatus font_engine_shape_syriac_restore_controls(
    const FontEngineFont *font, const FontEngineReaderAbi *reader, const uint32_t *text,
    uint32_t text_length, FontEngineGlyph *glyphs, uint32_t *count, uint32_t capacity);

FontEngineStatus font_engine_shape_arabic_forms(const SfntGsubPlan *plan, const uint32_t *text,
                                                       uint32_t text_length, FontEngineGlyph *glyphs,
                                                       uint32_t *glyph_count, uint32_t glyph_capacity);

#endif
