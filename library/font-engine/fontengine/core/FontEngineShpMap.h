#ifndef FONT_ENGINE_SHP_MAP_H
#define FONT_ENGINE_SHP_MAP_H

#include <stdint.h>

typedef struct FontEngineShpMapEntry {
    uint32_t codepoint;
    uint32_t glyph_index;
    double advance;
} FontEngineShpMapEntry;

#endif
