#ifndef FONT_ENGINE_PFM_READER_ABI_H
#define FONT_ENGINE_PFM_READER_ABI_H

#include "fontengine/abi/FontEngineTypes.h"

typedef struct FontEnginePfmView FontEnginePfmView;

typedef struct FontEnginePfmInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t glyph_count;
    uint32_t character_set;
    uint32_t first_character;
    uint32_t last_character;
    uint32_t pixel_height;
    uint32_t ascent;
    uint32_t average_width;
    uint32_t maximum_width;
    uint32_t italic;
    uint32_t weight;
    uint32_t family_name_length;
    unsigned char family_name[256];
    uint32_t default_character;
    uint32_t break_character;
    /* Optional tail identifying PostScript design-unit metrics. */
    uint32_t postscript_metrics;
} FontEnginePfmInfo;

typedef struct FontEnginePfmGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t index;
    uint32_t character_code;
    double advance;
} FontEnginePfmGlyphInfo;

/* EXTTEXTMETRIC values retain their documented units and signs.
   Size and scale bounds are device units, point_size_twips is in twentieths
   of a point, and glyph heights and decoration values are font units. */
typedef struct FontEnginePfmExtendedMetrics {
    uint32_t struct_size;
    uint32_t version;
    uint32_t declared_size;
    int32_t point_size_twips, orientation, master_height, min_scale, max_scale, master_units;
    int32_t cap_height, x_height, lower_case_ascent, upper_case_descent, slant_tenths;
    int32_t superscript, subscript, superscript_size, subscript_size;
    int32_t underline_offset, underline_width, double_upper_underline_offset, double_lower_underline_offset;
    int32_t double_upper_underline_width, double_lower_underline_width, strikeout_offset, strikeout_width;
    uint32_t pair_count, track_count, has_extent;
} FontEnginePfmExtendedMetrics;

typedef struct FontEnginePfmTrack {
    uint32_t struct_size;
    uint32_t version;
    int32_t degree, min_size_device, min_amount, max_size_device, max_amount;
} FontEnginePfmTrack;

typedef struct FontEnginePfmExtendedAbi {
    FontEngineStatus (*metrics)(const FontEnginePfmView *view,
                                   FontEnginePfmExtendedMetrics *out_metrics);
    /* Signed device-unit adjustment before drawing. Normally absent in printer files. */
    FontEngineStatus (*origin)(const FontEnginePfmView *view, uint32_t glyph, int32_t *out_origin);
    FontEngineStatus (*track)(const FontEnginePfmView *view, uint32_t index,
                                 FontEnginePfmTrack *out_track);
    /* Explicitly selected degree; size is in device units and result in font units. */
    FontEngineStatus (*track_value)(const FontEnginePfmView *view, int32_t degree, double size_device,
                                       double *out_value);
} FontEnginePfmExtendedAbi;

#endif
