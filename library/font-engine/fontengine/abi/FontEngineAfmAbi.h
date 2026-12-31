#ifndef FONT_ENGINE_AFM_ABI_H
#define FONT_ENGINE_AFM_ABI_H

#include "fontengine/abi/FontEngineTypes.h"

typedef struct FontEngineAfmInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t glyph_count;
    int32_t declared_glyph_count;
    double italic_angle;
    double ascender;
    double descender;
    double bounding_box_width;
    double bounding_box_height;
    uint32_t font_name_length;
    uint32_t family_name_length;
    uint32_t full_name_length;
    uint32_t weight_length;
    unsigned char font_name[FONT_ENGINE_READER_NAME_CAPACITY];
    unsigned char family_name[FONT_ENGINE_READER_NAME_CAPACITY];
    unsigned char full_name[FONT_ENGINE_READER_NAME_CAPACITY];
    unsigned char weight[FONT_ENGINE_READER_NAME_CAPACITY];
    uint32_t metrics_sets;
    uint32_t metrics_flags;
    uint32_t is_fixed_v;
    double vertical_vector_x;
    double vertical_vector_y;
    double cap_height;
    double x_height;
    uint32_t direction_flags[2];
    double underline_position[2];
    double underline_thickness[2];
    double direction_italic_angle[2];
    double char_width_x[2];
    double char_width_y[2];
    uint32_t is_fixed_pitch[2];
    /* Optional tail; older callers may pass the prefix ending at is_fixed_pitch. */
    double bounding_box_bottom;
    double bounding_box_top;
} FontEngineAfmInfo;

enum {
    FONT_ENGINE_AFM_INFO_HAS_METRICS_SETS = 1u,
    FONT_ENGINE_AFM_INFO_HAS_VVECTOR = 2u,
    FONT_ENGINE_AFM_INFO_HAS_FIXED_V = 4u,
    FONT_ENGINE_AFM_INFO_HAS_CAP_HEIGHT = 8u,
    FONT_ENGINE_AFM_INFO_HAS_X_HEIGHT = 16u,
    FONT_ENGINE_AFM_INFO_HAS_ASCENDER = 32u,
    FONT_ENGINE_AFM_INFO_HAS_DESCENDER = 64u,
    FONT_ENGINE_AFM_INFO_JIS0208_ENCODING = 128u,
    FONT_ENGINE_AFM_INFO_EXTENDED_JIS_ENCODING = 256u,
    FONT_ENGINE_AFM_INFO_FONT_SPECIFIC_ENCODING = 512u,
    FONT_ENGINE_AFM_DIR_HAS_UNDERLINE_POSITION = 1u,
    FONT_ENGINE_AFM_DIR_HAS_UNDERLINE_THICKNESS = 2u,
    FONT_ENGINE_AFM_DIR_HAS_ITALIC_ANGLE = 4u,
    FONT_ENGINE_AFM_DIR_HAS_CHAR_WIDTH = 8u,
    FONT_ENGINE_AFM_DIR_HAS_FIXED_PITCH = 16u
};

typedef struct FontEngineAfmGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t index;
    int32_t codepoint;
    double advance;
    uint32_t name_length;
    unsigned char name[FONT_ENGINE_READER_NAME_CAPACITY];
    uint32_t metric_flags;
    double advance_y;
    double direction_1_advance_x;
    double direction_1_advance_y;
    double vertical_origin_x;
    double vertical_origin_y;
    uint32_t has_bounding_box;
    double bounding_box_left;
    double bounding_box_bottom;
    double bounding_box_right;
    double bounding_box_top;
    uint32_t ligature_count;
} FontEngineAfmGlyphInfo;

/* Name spans point into the opened AFM byte buffer and remain valid until close_afm. */
typedef struct FontEngineAfmLigatureInfo {
    uint32_t struct_size;
    uint32_t version;
    const unsigned char *successor_name;
    uint32_t successor_name_length;
    const unsigned char *ligature_name;
    uint32_t ligature_name_length;
} FontEngineAfmLigatureInfo;

typedef struct FontEngineAfmTrackKernInfo {
    uint32_t struct_size;
    uint32_t version;
    int32_t degree;
    double min_point_size;
    double min_kern;
    double max_point_size;
    double max_kern;
} FontEngineAfmTrackKernInfo;

/* Name spans point into the opened AFM byte buffer and remain valid until close_afm. */
typedef struct FontEngineAfmCompositeInfo {
    uint32_t struct_size;
    uint32_t version;
    const unsigned char *name;
    uint32_t name_length;
    uint32_t part_count;
} FontEngineAfmCompositeInfo;

typedef struct FontEngineAfmCompositePartInfo {
    uint32_t struct_size;
    uint32_t version;
    const unsigned char *name;
    uint32_t name_length;
    double delta_x;
    double delta_y;
} FontEngineAfmCompositePartInfo;

enum {
    FONT_ENGINE_AFM_GLYPH_DIRECTION_0_X = 1u,
    FONT_ENGINE_AFM_GLYPH_DIRECTION_0_Y = 2u,
    FONT_ENGINE_AFM_GLYPH_DIRECTION_1_X = 4u,
    FONT_ENGINE_AFM_GLYPH_DIRECTION_1_Y = 8u,
    FONT_ENGINE_AFM_GLYPH_VERTICAL_ORIGIN = 16u
};

#endif
