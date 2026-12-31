#ifndef FONT_ENGINE_BDF_READER_TYPES_H
#define FONT_ENGINE_BDF_READER_TYPES_H

#include "fontengine/abi/FontEngineSfntReaderAbi.h"

typedef struct FontEngineBdfInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t glyph_count;
    int32_t cell_width;
    int32_t cell_height;
    int32_t ascent;
    int32_t descent;
    uint32_t metrics_set;
    uint32_t name_length;
    /* BDF FONT bytes; length excludes a terminator. */
    unsigned char name[FONT_ENGINE_READER_NAME_CAPACITY];
    uint32_t bits_per_pixel;
} FontEngineBdfInfo;

#define FONT_ENGINE_BDF_INFO_V1_SIZE ((uint32_t)offsetof(FontEngineBdfInfo, bits_per_pixel))

typedef struct FontEngineBdfGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t codepoint;
    uint32_t required_pixel_count;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
    int32_t advance_y;
    int32_t vertical_advance_x;
    int32_t vertical_advance_y;
    int32_t vertical_origin_x;
    int32_t vertical_origin_y;
    uint32_t metrics_set;
    double scalable_advance_x;
    double scalable_advance_y;
    double vertical_scalable_advance_x;
    double vertical_scalable_advance_y;
    uint32_t scalable_metrics;
    uint32_t reserved;
    uint32_t attributes;
} FontEngineBdfGlyphInfo;

#define FONT_ENGINE_BDF_GLYPH_INFO_V1_SIZE ((uint32_t)offsetof(FontEngineBdfGlyphInfo, attributes))

enum {
    FONT_ENGINE_BDF_GLYPH_HAS_SWIDTH = 1u,
    FONT_ENGINE_BDF_GLYPH_HAS_SWIDTH1 = 2u
};

#endif
