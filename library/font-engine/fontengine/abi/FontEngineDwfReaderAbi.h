#ifndef FONT_ENGINE_DWF_READER_ABI_H
#define FONT_ENGINE_DWF_READER_ABI_H

#include "fontengine/abi/FontEngineTypes.h"

typedef struct FontEngineDwfView FontEngineDwfView;

enum {
    FONT_ENGINE_DWF_COMPX10 = 1,
    FONT_ENGINE_DWF_TERMINAL = 2,
    FONT_ENGINE_DWF_LEGACY = 3,
    FONT_ENGINE_DWF_MIT_X11 = 4
};

typedef struct FontEngineDwfInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t format_variant;
    uint32_t glyph_count;
    uint32_t first_codepoint;
    uint32_t last_codepoint;
    uint32_t fixed_width;
    int32_t font_width;
    int32_t font_height;
    int32_t ascent;
    int32_t descent;
    uint32_t name_length;
    unsigned char name[256];
} FontEngineDwfInfo;

typedef struct FontEngineDwfGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t codepoint;
    uint32_t required_pixel_count;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
} FontEngineDwfGlyphInfo;

#endif
