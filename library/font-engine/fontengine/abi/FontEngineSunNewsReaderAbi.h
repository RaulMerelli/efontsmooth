#ifndef FONT_ENGINE_SUN_NEWS_READER_ABI_H
#define FONT_ENGINE_SUN_NEWS_READER_ABI_H

#include "fontengine/abi/FontEngineTypes.h"

typedef struct FontEngineSunNewsView FontEngineSunNewsView;

enum {
    FONT_ENGINE_SUN_NEWS_LEGACY = 1,
    FONT_ENGINE_SUN_NEWS_EXTENDED = 2,
    FONT_ENGINE_SUN_NEWS_NEWS11 = 3
};

typedef struct FontEngineSunNewsInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t layout;
    uint32_t glyph_count;
    uint32_t fixed_width;
    int32_t font_width;
    int32_t font_height;
    int32_t ascent;
    int32_t descent;
    uint32_t name_length;
    unsigned char name[256];
} FontEngineSunNewsInfo;

typedef struct FontEngineSunNewsGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t codepoint;
    uint32_t required_pixel_count;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
} FontEngineSunNewsGlyphInfo;

#endif
