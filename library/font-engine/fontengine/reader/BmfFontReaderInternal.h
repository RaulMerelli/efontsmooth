#ifndef FE_BMF_FONT_READER_INTERNAL_H
#define FE_BMF_FONT_READER_INTERNAL_H

#include "fontengine/reader/BmfFontReader.h"

typedef struct BmfGlyph {
    uint32_t codepoint;
    uint32_t pixel_offset;
    uint32_t pixel_count;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
} BmfGlyph;

typedef struct BmfKerning {
    uint32_t left;
    uint32_t right;
    int32_t adjustment;
    uint32_t source_order;
} BmfKerning;

struct FontEngineBmfView {
    const unsigned char *bytes;
    uint32_t byte_count;
    BmfGlyph *glyphs;
    BmfKerning *kernings;
    uint32_t glyph_count;
    uint32_t kerning_count;
    uint32_t format_version;
    uint32_t alpha_bits;
    uint32_t palette_size;
    uint32_t palette_variant_count;
    uint32_t palette_colors_per_variant;
    int32_t line_height;
    int32_t ascent;
    int32_t descent;
    int32_t add_space;
    uint32_t name_length;
    unsigned char name[FONT_ENGINE_READER_NAME_CAPACITY];
    uint32_t palette_rgba[256];
};

#endif
