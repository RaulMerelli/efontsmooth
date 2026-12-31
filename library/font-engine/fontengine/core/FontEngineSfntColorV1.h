#ifndef FONT_ENGINE_SFNT_COLOR_V1_H
#define FONT_ENGINE_SFNT_COLOR_V1_H

#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_sfnt_color_v1_glyph_image(FontEngine *engine,
                                                              const FontEngineFont *font,
                                                              uint64_t face_identity, uint32_t glyph_id,
                                                              const FontEngineGlyphRenderOptions *options,
                                                              FontEngineGlyphImageInfo *in_out_info,
                                                              unsigned char *rgba, uint32_t capacity);

#endif
