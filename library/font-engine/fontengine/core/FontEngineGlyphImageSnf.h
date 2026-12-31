#ifndef FONT_ENGINE_GLYPH_IMAGE_SNF_H
#define FONT_ENGINE_GLYPH_IMAGE_SNF_H

#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_load_snf_bitmap(const FontEngineFont *font,
                                                    const FontEngineReaderAbi *reader,
                                                    uint32_t codepoint, int load_samples,
                                                    FontEngineBitmapGlyph *out_glyph);

#endif
