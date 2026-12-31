#ifndef FONT_ENGINE_SHAPE_INDIC_H
#define FONT_ENGINE_SHAPE_INDIC_H

#include "fontengine/reader/SfntGsub.h"
#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_shape_indic(const SfntGsubPlan *plan, const uint32_t *text,
                                                uint32_t length, FontEngineGlyph *glyphs, uint32_t *count,
                                                uint32_t capacity);
FontEngineStatus font_engine_indic_finish(const FontEngineSfntView *view, const uint32_t *text,
                                                 uint32_t length, FontEngineGlyph *glyphs, uint32_t count);
FontEngineStatus font_engine_southern_base(const SfntGsubPlan *plan, const uint32_t *text,
                                                  uint32_t start, uint32_t end,
                                                  const FontEngineGlyph *glyphs, uint32_t count,
                                                  uint32_t *base);
FontEngineStatus font_engine_southern_below(const SfntGsubPlan *plan, uint32_t feature,
                                                   const uint32_t *text, uint32_t base, uint32_t end,
                                                   FontEngineGlyph *glyphs, uint32_t *count,
                                                   uint32_t capacity);

#endif
