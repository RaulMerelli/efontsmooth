#ifndef FONT_ENGINE_TYPE1_READER_ABI_H
#define FONT_ENGINE_TYPE1_READER_ABI_H

#include "fontengine/abi/FontEngineTypes.h"

typedef struct FontEngineType1View FontEngineType1View;

typedef struct FontEngineType1Info {
    uint32_t struct_size;
    uint32_t version;
    uint32_t glyph_count;
    uint32_t paint_type;
    double units_per_em;
    double ascent;
    double descent;
    double stroke_width;
    uint32_t name_length;
    unsigned char name[256];
    uint32_t family_name_length;
    unsigned char family_name[256];
    uint32_t full_name_length;
    unsigned char full_name[256];
    uint32_t weight_name_length;
    unsigned char weight_name[256];
    double italic_angle;
} FontEngineType1Info;

typedef struct FontEngineType1GlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t index;
    uint32_t codepoint;
    double advance;
    uint32_t name_length;
    uint32_t outline_command_count;
    unsigned char name[256];
    /* Second component of the transformed character-space advance. */
    double advance_y;
} FontEngineType1GlyphInfo;

typedef struct FontEngineType1Abi {
    FontEngineStatus (*open)(const unsigned char *bytes, uint32_t byte_count,
                                FontEngineType1View **out_view);
    void (*close)(FontEngineType1View *view);
    FontEngineStatus (*info)(const FontEngineType1View *view, FontEngineType1Info *out_info);
    FontEngineStatus (*glyph)(const FontEngineType1View *view, uint32_t index,
                                 FontEngineType1GlyphInfo *out_info);
    FontEngineStatus (*glyph_outline)(const FontEngineType1View *view, uint32_t index,
                                         FontEngineOutlineCommand *commands, uint32_t capacity,
                                         uint32_t *out_required);
    /* Open an instance using design coordinates (OpenType tags wght, wdth, opsz). */
    FontEngineStatus (*open_instance)(const unsigned char *bytes, uint32_t byte_count,
        const FontEngineVariationAxis *axes, uint32_t axis_count, FontEngineType1View **out_view);
    /* Returns fitted outlines in font design units at the requested ppem. */
    FontEngineStatus (*glyph_outline_hinted)(const FontEngineType1View *view, uint32_t index,
        double ppem, uint32_t flags, FontEngineOutlineCommand *commands, uint32_t capacity,
        uint32_t *out_required);
} FontEngineType1Abi;

#endif
