#ifndef FONT_ENGINE_TYPE3_METRICS_H
#define FONT_ENGINE_TYPE3_METRICS_H

#include "fontengine/abi/FontEngineTypes.h"

typedef struct FontEngineType3MapEntry {
    uint32_t codepoint;
    uint32_t glyph_index;
    double advance, advance_y;
    double secondary_advance_x, secondary_advance_y;
    double secondary_origin_x, secondary_origin_y;
} FontEngineType3MapEntry;

#endif
