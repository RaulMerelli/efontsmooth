#ifndef FONT_ENGINE_BIDI_RESOLVE_H
#define FONT_ENGINE_BIDI_RESOLVE_H

#include "fontengine/abi/FontEngineTypes.h"

/* Resolves paragraph levels and returns visible scalar indexes in visual order. */
int font_engine_unicode_bidi_resolve(const uint32_t *text, uint32_t length,
                                         FontEngineTextDirection direction, unsigned char *levels,
                                         uint32_t *visual_order, uint32_t *visual_count,
                                         unsigned char *paragraph_level);

#endif
