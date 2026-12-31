#ifndef FONT_ENGINE_POSTSCRIPT_MAP_H
#define FONT_ENGINE_POSTSCRIPT_MAP_H

#include "fontengine/abi/FontEngineAbi.h"
#include "fontengine/reader/PostscriptGlyphName.h"

typedef struct FontEngineType1MapEntry {
    uint32_t codepoint;
    uint32_t glyph_index;
    double advance;
    double advance_y;
} FontEngineType1MapEntry;

typedef struct FontEnginePostscriptSequenceEntry {
    uint32_t first_scalar;
    uint32_t second_scalar;
    uint32_t scalar_offset;
    uint32_t scalar_count;
    uint32_t glyph_index;
    double advance;
    double advance_y;
} FontEnginePostscriptSequenceEntry;

typedef struct FontEngineAfmMapEntry {
    uint32_t codepoint;
    uint32_t glyph_index;
    double advance;
    uint32_t name_variant;
} FontEngineAfmMapEntry;

typedef struct FontEnginePostscriptSequenceMap {
    FontEnginePostscriptSequenceEntry *entries;
    uint32_t count;
    uint32_t capacity;
    uint32_t *scalars;
    uint32_t scalar_count;
    uint32_t scalar_capacity;
} FontEnginePostscriptSequenceMap;

FontEngineStatus font_engine_postscript_sequence_add(FontEnginePostscriptSequenceMap *map,
                                                            const uint32_t *scalars, uint32_t scalar_count,
                                                            uint32_t glyph_index, double advance);
void font_engine_postscript_sequence_sort(FontEnginePostscriptSequenceMap *map);
int font_engine_postscript_sequence_has_duplicates(const FontEnginePostscriptSequenceMap *map);
const FontEnginePostscriptSequenceEntry *
font_engine_postscript_sequence_find(const FontEnginePostscriptSequenceMap *map, const uint32_t *text,
                                         uint32_t text_length);
int font_engine_postscript_sequence_is_exact(const FontEnginePostscriptSequenceMap *map,
                                                 const uint32_t *text, uint32_t text_length);

int font_engine_type1_exact_named_sequence(const FontEngineFont *font, const uint32_t *text,
                                               uint32_t text_length);
int font_engine_afm_exact_named_sequence(const FontEngineFont *font, const uint32_t *text,
                                             uint32_t text_length);
int font_engine_has_exact_named_sequence(const FontEngineFont *font, const uint32_t *text,
                                             uint32_t text_length);

#endif
