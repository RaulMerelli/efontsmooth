#ifndef FONT_ENGINE_AMIGA_READER_ABI_H
#define FONT_ENGINE_AMIGA_READER_ABI_H

#include "fontengine/abi/FontEngineTypes.h"

#define FONT_ENGINE_AMIGA_STRIKE_MONO 1u
#define FONT_ENGINE_AMIGA_STRIKE_COLOR 2u

typedef struct FontEngineAmigaContentsView FontEngineAmigaContentsView;

typedef struct FontEngineAmigaContentsInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t file_id;
    uint32_t strike_count;
} FontEngineAmigaContentsInfo;

typedef struct FontEngineAmigaStrikeInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t index;
    uint32_t pixel_height;
    uint32_t style;
    uint32_t flags;
    uint32_t tag_count;
    uint32_t file_name_length;
    unsigned char file_name[256];
} FontEngineAmigaStrikeInfo;

typedef struct FontEngineAmigaContentsAbi {
    FontEngineStatus (*open)(const unsigned char *bytes, uint32_t byte_count,
                                FontEngineAmigaContentsView **out_view);
    void (*close)(FontEngineAmigaContentsView *view);
    FontEngineStatus (*info)(const FontEngineAmigaContentsView *view,
                                FontEngineAmigaContentsInfo *out_info);
    FontEngineStatus (*strike)(const FontEngineAmigaContentsView *view, uint32_t index,
                                  FontEngineAmigaStrikeInfo *out_info);
} FontEngineAmigaContentsAbi;

typedef struct FontEngineAmigaStrikeView FontEngineAmigaStrikeView;

typedef struct FontEngineAmigaBitmapStrikeInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t format;
    uint32_t glyph_count;
    uint32_t pixel_height;
    uint32_t nominal_width;
    uint32_t fixed_width;
    uint32_t first_codepoint;
    uint32_t last_codepoint;
    int32_t ascent;
    int32_t descent;
    uint32_t palette_count;
    uint32_t foreground_palette_index;
    uint32_t palette[256];
    uint32_t name_length;
    unsigned char name[32];
} FontEngineAmigaBitmapStrikeInfo;

typedef struct FontEngineAmigaGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t index;
    uint32_t codepoint;
    uint32_t required_pixel_count;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
} FontEngineAmigaGlyphInfo;

typedef struct FontEngineAmigaStrikeAbi {
    FontEngineStatus (*open)(const unsigned char *bytes, uint32_t byte_count,
                                FontEngineAmigaStrikeView **out_view);
    void (*close)(FontEngineAmigaStrikeView *view);
    FontEngineStatus (*info)(const FontEngineAmigaStrikeView *view,
                                FontEngineAmigaBitmapStrikeInfo *out_info);
    FontEngineStatus (*glyph)(const FontEngineAmigaStrikeView *view, uint32_t index,
                                 FontEngineAmigaGlyphInfo *out_info, unsigned char *pixels,
                                 uint32_t capacity, uint32_t *out_required);
} FontEngineAmigaStrikeAbi;

typedef struct FontEngineAmigaAnimView FontEngineAmigaAnimView;

typedef struct FontEngineAmigaAnimInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t frame_count;
    uint32_t width;
    uint32_t height;
    uint32_t depth;
    uint32_t masking;
    uint32_t compression;
} FontEngineAmigaAnimInfo;

typedef struct FontEngineAmigaAnimFrameInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t index;
    uint32_t palette_count;
    uint32_t palette[256];
} FontEngineAmigaAnimFrameInfo;

typedef struct FontEngineAmigaAnimAbi {
    FontEngineStatus (*open)(const unsigned char *bytes, uint32_t byte_count,
                                FontEngineAmigaAnimView **out_view);
    void (*close)(FontEngineAmigaAnimView *view);
    FontEngineStatus (*info)(const FontEngineAmigaAnimView *view, FontEngineAmigaAnimInfo *out_info);
    FontEngineStatus (*frame_info)(const FontEngineAmigaAnimView *view, uint32_t index,
                                      FontEngineAmigaAnimFrameInfo *out_info);
    FontEngineStatus (*frame_pixels)(const FontEngineAmigaAnimView *view, uint32_t index,
                                        unsigned char *palette_indices, uint32_t pixel_capacity,
                                        unsigned char *coverage, uint32_t coverage_capacity,
                                        uint32_t *out_required);
} FontEngineAmigaAnimAbi;

typedef struct FontEngineAmigaAnimFontMapView FontEngineAmigaAnimFontMapView;

typedef struct FontEngineAmigaAnimFontMapInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t character_count;
    uint32_t skip_first_frame;
    int32_t frame_offset;
    uint32_t family_name_length;
    unsigned char family_name[128];
} FontEngineAmigaAnimFontMapInfo;

typedef struct FontEngineAmigaAnimFontMapGlyph {
    uint32_t struct_size;
    uint32_t version;
    uint32_t codepoint;
    uint32_t has_brush;
    int32_t advance;
    int32_t handle_x;
    uint32_t brush_name_length;
    unsigned char brush_name[128];
} FontEngineAmigaAnimFontMapGlyph;

typedef struct FontEngineAmigaAnimFontMapAbi {
    FontEngineStatus (*open)(const unsigned char *bytes, uint32_t byte_count,
                                FontEngineAmigaAnimFontMapView **out_view);
    void (*close)(FontEngineAmigaAnimFontMapView *view);
    FontEngineStatus (*info)(const FontEngineAmigaAnimFontMapView *view,
                                FontEngineAmigaAnimFontMapInfo *out_info);
    FontEngineStatus (*glyph_at)(const FontEngineAmigaAnimFontMapView *view, uint32_t index,
                                    FontEngineAmigaAnimFontMapGlyph *out_glyph);
    FontEngineStatus (*find_glyph)(const FontEngineAmigaAnimFontMapView *view, uint32_t codepoint,
                                      FontEngineAmigaAnimFontMapGlyph *out_glyph);
} FontEngineAmigaAnimFontMapAbi;

typedef struct FontEngineAmigaAbi {
    FontEngineAmigaContentsAbi contents;
    FontEngineAmigaStrikeAbi strike;
    FontEngineAmigaAnimAbi animation;
    FontEngineAmigaAnimFontMapAbi animfont_map;
} FontEngineAmigaAbi;

#endif
