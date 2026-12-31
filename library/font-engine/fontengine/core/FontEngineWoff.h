#ifndef FONT_ENGINE_WOFF_H
#define FONT_ENGINE_WOFF_H

#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_woff_block(FontEngine *engine, const FontEngineFont *font,
                                               FontEngineWoffBlock block, unsigned char *buffer,
                                               uint32_t capacity, uint32_t *out_required);
#endif
