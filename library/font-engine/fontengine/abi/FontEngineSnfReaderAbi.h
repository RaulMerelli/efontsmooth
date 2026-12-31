#ifndef FONT_ENGINE_SNF_READER_ABI_H
#define FONT_ENGINE_SNF_READER_ABI_H

#include "fontengine/abi/FontEngineTypes.h"

typedef struct FontEngineSnfInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t first_code;
    uint32_t last_code;
    uint32_t glyph_slot_count;
    uint32_t glyph_count;
    uint32_t property_count;
    uint32_t name_length;
    int32_t ascent;
    int32_t descent;
    uint32_t little_endian;
    unsigned char name[256];
} FontEngineSnfInfo;

typedef struct FontEngineSnfGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t codepoint;
    uint32_t exists;
    int32_t left_bearing;
    int32_t right_bearing;
    int32_t advance;
    int32_t ascent;
    int32_t descent;
} FontEngineSnfGlyphInfo;

#endif
