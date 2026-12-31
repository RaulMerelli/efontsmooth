#ifndef FONT_ENGINE_SFN_READER_ABI_H
#define FONT_ENGINE_SFN_READER_ABI_H

#include "fontengine/abi/FontEngineTypes.h"

typedef struct FontEngineSfnView FontEngineSfnView;

typedef enum FontEngineSfnFragmentType {
    FONT_ENGINE_SFN_FRAGMENT_CONTOUR = 0,
    FONT_ENGINE_SFN_FRAGMENT_BITMAP = 1,
    FONT_ENGINE_SFN_FRAGMENT_PIXMAP = 2,
    FONT_ENGINE_SFN_FRAGMENT_OTHER = 3
} FontEngineSfnFragmentType;

typedef enum FontEngineSfnContourType {
    FONT_ENGINE_SFN_CONTOUR_MOVE = 0,
    FONT_ENGINE_SFN_CONTOUR_LINE = 1,
    FONT_ENGINE_SFN_CONTOUR_QUADRATIC = 2,
    FONT_ENGINE_SFN_CONTOUR_CUBIC = 3
} FontEngineSfnContourType;

typedef struct FontEngineSfnInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t type;
    uint32_t width;
    uint32_t height;
    uint32_t baseline;
    uint32_t underline;
    uint32_t glyph_count;
    uint32_t layer_count;
    uint32_t fragment_count;
    uint32_t color_count;
    /* UTF-8 string views remain valid while the input bytes and view remain alive. */
    const unsigned char *unique_name;
    uint32_t unique_name_length;
    const unsigned char *family_name;
    uint32_t family_name_length;
    const unsigned char *subfamily_name;
    uint32_t subfamily_name_length;
    const unsigned char *font_version;
    uint32_t font_version_length;
    const unsigned char *designer;
    uint32_t designer_length;
    const unsigned char *license;
    uint32_t license_length;
} FontEngineSfnInfo;

typedef struct FontEngineSfnGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t codepoint;
    uint32_t layer_count;
    uint32_t width;
    uint32_t height;
    uint32_t advance_x;
    uint32_t advance_y;
    uint32_t overlap;
} FontEngineSfnGlyphInfo;

typedef struct FontEngineSfnLayerInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t fragment_id;
    uint32_t x;
    uint32_t y;
    int32_t color_index;
} FontEngineSfnLayerInfo;

typedef struct FontEngineSfnFragmentInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t fragment_id;
    uint32_t type;
    uint32_t width;
    uint32_t height;
    uint32_t command_count;
    /* Bitmap bytes are row-packed; pixmap size is the decoded palette-index count. */
    uint32_t pixel_data_size;
} FontEngineSfnFragmentInfo;

typedef struct FontEngineSfnContourCommand {
    uint32_t type;
    uint32_t end_x;
    uint32_t end_y;
    uint32_t control1_x;
    uint32_t control1_y;
    uint32_t control2_x;
    uint32_t control2_y;
} FontEngineSfnContourCommand;

typedef struct FontEngineSfnColor {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t alpha;
} FontEngineSfnColor;

typedef struct FontEngineSfnAbi {
    FontEngineStatus (*collection_count)(const unsigned char *bytes, uint32_t byte_count,
                                            uint32_t *out_count);
    FontEngineStatus (*open)(const unsigned char *bytes, uint32_t byte_count, uint32_t face_index,
                                FontEngineSfnView **out_view);
    void (*close)(FontEngineSfnView *view);
    FontEngineStatus (*info)(const FontEngineSfnView *view, FontEngineSfnInfo *out_info);
    FontEngineStatus (*glyph)(const FontEngineSfnView *view, uint32_t index,
                                 FontEngineSfnGlyphInfo *out_info);
    FontEngineStatus (*find_glyph)(const FontEngineSfnView *view, uint32_t codepoint,
                                      uint32_t *out_index);
    FontEngineStatus (*layer)(const FontEngineSfnView *view, uint32_t glyph_index, uint32_t layer_index,
                                 FontEngineSfnLayerInfo *out_info);
    FontEngineStatus (*fragment_info)(const FontEngineSfnView *view, uint32_t fragment_id,
                                         FontEngineSfnFragmentInfo *out_info);
    FontEngineStatus (*fragment_command)(const FontEngineSfnView *view, uint32_t fragment_id,
                                            uint32_t command_index,
                                            FontEngineSfnContourCommand *out_command);
    FontEngineStatus (*fragment_pixels)(const FontEngineSfnView *view, uint32_t fragment_id,
                                           unsigned char *pixels, uint32_t capacity, uint32_t *out_required);
    FontEngineStatus (*color)(const FontEngineSfnView *view, uint32_t index,
                                 FontEngineSfnColor *out_color);
    FontEngineStatus (*ligature_match)(const FontEngineSfnView *view, const uint32_t *codepoints,
                                          uint32_t count, uint32_t *out_codepoint,
                                          uint32_t *out_consumed);
    FontEngineStatus (*kerning)(const FontEngineSfnView *view, uint32_t first_codepoint,
                                   uint32_t second_codepoint, uint32_t vertical,
                                   int32_t *out_adjustment);
} FontEngineSfnAbi;

#endif
