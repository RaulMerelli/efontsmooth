#ifndef FONT_ENGINE_WINDOWS_FNT_READER_ABI_H
#define FONT_ENGINE_WINDOWS_FNT_READER_ABI_H

#include "fontengine/abi/FontEngineTypes.h"

typedef struct FontEngineWindowsFntInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t format_version;
    uint32_t glyph_count;
    uint32_t first_codepoint;
    uint32_t last_codepoint;
    uint32_t default_codepoint;
    uint32_t break_codepoint;
    uint32_t character_set;
    uint32_t fixed_width;
    int32_t pixel_width;
    int32_t pixel_height;
    int32_t ascent;
    int32_t descent;
    uint32_t face_name_length;
    unsigned char face_name[256];
    /* Zero for legacy monochrome, otherwise 1, 4, 8 or 32 bits per pixel. */
    uint32_t color_depth;
    uint32_t has_color_table;
} FontEngineWindowsFntInfo;

typedef struct FontEngineWindowsFntGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t codepoint;
    uint32_t required_pixel_count;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
    double bearing_x_exact;
    double advance_exact;
} FontEngineWindowsFntGlyphInfo;

#endif
