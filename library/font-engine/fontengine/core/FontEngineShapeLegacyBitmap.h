#ifndef FONT_ENGINE_SHAPE_LEGACY_BITMAP_H
#define FONT_ENGINE_SHAPE_LEGACY_BITMAP_H

#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_shape_bmf(const FontEngineFont *font, const uint32_t *text,
                                               uint32_t text_length, FontEngineTextDirection direction,
                                               int kerning_enabled, FontEngineGlyphRun *run);
FontEngineStatus font_engine_shape_amiga_strike(const FontEngineFont *font, const uint32_t *text,
                                                        uint32_t text_length, FontEngineTextDirection direction,
                                                        FontEngineGlyphRun *run);

#endif
