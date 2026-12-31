#ifndef FE_SUN_NEWS_READER_INTERNAL_H
#define FE_SUN_NEWS_READER_INTERNAL_H

#include "fontengine/abi/FontEngineReaderAbi.h"

typedef struct SunNewsGlyph {
    uint32_t codepoint;
    uint32_t bitmap_offset;
    uint32_t bitmap_size;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
    uint32_t row_bytes;
} SunNewsGlyph;

struct FontEngineSunNewsView {
    const unsigned char *bytes;
    uint32_t byte_count;
    SunNewsGlyph *glyphs;
    uint32_t glyph_count;
    uint32_t layout;
    uint32_t fixed_width;
    int32_t font_width;
    int32_t font_height;
    int32_t ascent;
    int32_t descent;
    uint32_t name_length;
    unsigned char name[256];
};

#endif
