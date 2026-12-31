#ifndef FONT_ENGINE_MAC_READER_ABI_H
#define FONT_ENGINE_MAC_READER_ABI_H

#include "fontengine/abi/FontEngineTypes.h"
#include "fontengine/abi/FontEngineExport.h"

typedef struct FontEngineMacNfntView FontEngineMacNfntView;
typedef struct FontEngineMacFondView FontEngineMacFondView;
typedef struct FontEngineMacResourceForkView FontEngineMacResourceForkView;

typedef struct FontEngineMacResourceForkInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t resource_count;
} FontEngineMacResourceForkInfo;

typedef struct FontEngineMacResourceInfo {
    uint32_t struct_size;
    uint32_t version;
    unsigned char type[4];
    int32_t resource_id;
    uint32_t payload_size;
    uint32_t payload_offset;
    uint32_t name_size;
} FontEngineMacResourceInfo;

typedef struct FontEngineMacNfntInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t glyph_count;
    uint32_t first_character;
    uint32_t last_character;
    int32_t cell_width;
    int32_t cell_height;
    int32_t ascent;
    int32_t descent;
    uint32_t font_type;
    uint32_t pixel_depth;
    uint32_t has_image_height_table;
    uint32_t has_glyph_width_table;
    uint32_t has_color_table;
} FontEngineMacNfntInfo;

typedef struct FontEngineMacNfntGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t codepoint;
    uint32_t required_pixel_count;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
    uint32_t advance_8_8;
    uint32_t image_first_row;
    uint32_t image_row_count;
    uint32_t pixel_depth;
} FontEngineMacNfntGlyphInfo;

typedef struct FontEngineMacFondInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t flags;
    uint32_t family_id;
    uint32_t first_character;
    uint32_t last_character;
    uint32_t fond_version;
    uint32_t association_count;
    uint32_t width_table_count;
} FontEngineMacFondInfo;

typedef struct FontEngineMacFondWidthInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t style;
    uint32_t width_count;
    uint32_t unused_word;
} FontEngineMacFondWidthInfo;

typedef struct FontEngineMacFondKernInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t style_count;
    uint32_t style;
    uint32_t pair_count;
} FontEngineMacFondKernInfo;

typedef struct FontEngineMacFondKernPair {
    uint32_t first_code;
    uint32_t second_code;
    int32_t width_4_12;
} FontEngineMacFondKernPair;

typedef struct FontEngineMacFondAssociation {
    uint32_t struct_size;
    uint32_t version;
    uint32_t point_size;
    uint32_t style;
    int32_t resource_id;
} FontEngineMacFondAssociation;

/* Style mapping is exposed through a separate ABI so the embedded reader table
   keeps its original size and offsets. Names are raw PostScript bytes. */
#define FONT_ENGINE_MAC_FOND_STYLE_ABI_VERSION 1u
typedef struct FontEngineMacFondStyleInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t font_class;
    uint32_t style_code;
    uint32_t name_index;
    uint32_t plain_fallback;
} FontEngineMacFondStyleInfo;

typedef struct FontEngineMacFondStyleAbi {
    uint32_t struct_size;
    uint32_t version;
    /* Capacity and required length are bytes, excluding any terminator.
       Macintosh style bits are accepted; underline is ignored. */
    FontEngineStatus (*name)(const FontEngineMacFondView *view, uint32_t style,
                                FontEngineMacFondStyleInfo *out_info, unsigned char *name,
                                uint32_t capacity, uint32_t *out_required);
} FontEngineMacFondStyleAbi;

typedef struct FontEngineMacReaderAbi {
    FontEngineStatus (*open_nfnt)(const unsigned char *bytes, uint32_t byte_count,
                                     FontEngineMacNfntView **out_view);
    void (*close_nfnt)(FontEngineMacNfntView *view);
    FontEngineStatus (*nfnt_info)(const FontEngineMacNfntView *view,
                                     FontEngineMacNfntInfo *out_info);
    FontEngineStatus (*nfnt_glyph)(const FontEngineMacNfntView *view, uint32_t index,
                                      FontEngineMacNfntGlyphInfo *out_info, unsigned char *pixels,
                                      uint32_t capacity, uint32_t *out_required);
    FontEngineStatus (*open_fond)(const unsigned char *bytes, uint32_t byte_count,
                                     FontEngineMacFondView **out_view);
    void (*close_fond)(FontEngineMacFondView *view);
    FontEngineStatus (*fond_info)(const FontEngineMacFondView *view,
                                     FontEngineMacFondInfo *out_info);
    FontEngineStatus (*fond_association)(const FontEngineMacFondView *view, uint32_t index,
                                            FontEngineMacFondAssociation *out_info);
    FontEngineStatus (*open_resource_fork)(const unsigned char *bytes, uint32_t byte_count,
                                              FontEngineMacResourceForkView **out_view);
    void (*close_resource_fork)(FontEngineMacResourceForkView *view);
    FontEngineStatus (*resource_fork_info)(const FontEngineMacResourceForkView *view,
                                              FontEngineMacResourceForkInfo *out_info);
    FontEngineStatus (*resource_fork_entry)(const FontEngineMacResourceForkView *view, uint32_t index,
                                               FontEngineMacResourceInfo *out_info, unsigned char *name,
                                               uint32_t name_capacity, unsigned char *payload,
                                               uint32_t payload_capacity);
    FontEngineStatus (*open_nfnt_with_color_table)(const unsigned char *bytes, uint32_t byte_count,
                                                      const unsigned char *color_table_bytes,
                                                      uint32_t color_table_byte_count,
                                                      FontEngineMacNfntView **out_view);
    FontEngineStatus (*nfnt_color_table)(const FontEngineMacNfntView *view, uint32_t *rgba,
                                            uint32_t rgba_capacity, unsigned char *present,
                                            uint32_t present_capacity, uint32_t *out_count);
    FontEngineStatus (*fond_width_entry)(const FontEngineMacFondView *view, uint32_t index,
                                            FontEngineMacFondWidthInfo *out_info, uint16_t *widths,
                                            uint32_t capacity, uint32_t *out_required);
    /* FOND kerning codes are native one-byte character codes; widths are signed 4.12. */
    FontEngineStatus (*fond_kern_entry)(const FontEngineMacFondView *view, uint32_t index,
                                           FontEngineMacFondKernInfo *out_info,
                                           FontEngineMacFondKernPair *pairs, uint32_t capacity,
                                           uint32_t *out_required);
} FontEngineMacReaderAbi;

#ifdef __cplusplus
extern "C" {
#endif
FE_FONTENGINE_API const FontEngineMacFondStyleAbi *
font_engine_mac_fond_style_get_abi(uint32_t requested_version);
#ifdef __cplusplus
}
#endif

#endif
