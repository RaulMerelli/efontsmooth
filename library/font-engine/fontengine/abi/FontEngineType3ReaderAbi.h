#ifndef FONT_ENGINE_TYPE3_READER_ABI_H
#define FONT_ENGINE_TYPE3_READER_ABI_H

#include "fontengine/abi/FontEngineTypes.h"

typedef struct FontEngineType3View FontEngineType3View;

typedef struct FontEngineType3Info {
    uint32_t struct_size;
    uint32_t version;
    uint32_t glyph_count;
    double units_per_em;
    double ascent;
    double descent;
    uint32_t name_length;
    unsigned char name[256];
    uint32_t has_color;
} FontEngineType3Info;

typedef struct FontEngineType3GlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t index;
    uint32_t codepoint;
    double advance;
    uint32_t name_length;
    uint32_t command_count;
    uint32_t text_run_count;
    unsigned char name[256];
    uint32_t has_color;
    /* Advance in the reader's normalized font coordinates. */
    double advance_y;
    /* Writing mode 1 advance and origin 1 relative to origin 0, as vectors. */
    double secondary_advance_x;
    double secondary_advance_y;
    double secondary_origin_x;
    double secondary_origin_y;
} FontEngineType3GlyphInfo;

typedef struct FontEngineType3TextRunInfo {
    uint32_t struct_size;
    uint32_t version;
    double font_size;
    double scale_x;
    double scale_y;
    double offset_x;
    double offset_y;
    uint32_t family_length;
    uint32_t text_length;
} FontEngineType3TextRunInfo;

typedef struct FontEngineType3Abi {
    FontEngineStatus (*open)(const unsigned char *bytes, uint32_t byte_count,
                                FontEngineType3View **out_view);
    void (*close)(FontEngineType3View *view);
    FontEngineStatus (*info)(const FontEngineType3View *view, FontEngineType3Info *out_info);
    FontEngineStatus (*glyph)(const FontEngineType3View *view, uint32_t index,
                                 FontEngineType3GlyphInfo *out_info);
    FontEngineStatus (*command)(const FontEngineType3View *view, uint32_t glyph_index,
                                   uint32_t command_index, FontEngineVectorCommand *out_command);
    FontEngineStatus (*text_run)(const FontEngineType3View *view, uint32_t glyph_index,
                                   uint32_t run_index, FontEngineType3TextRunInfo *out_info,
                                   unsigned char *family, uint32_t family_capacity,
                                   uint32_t *family_required, unsigned char *text,
                                   uint32_t text_capacity, uint32_t *text_required);
} FontEngineType3Abi;

#endif
