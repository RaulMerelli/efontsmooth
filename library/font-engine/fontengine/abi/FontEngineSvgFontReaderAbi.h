#ifndef FONT_ENGINE_SVG_FONT_READER_ABI_H
#define FONT_ENGINE_SVG_FONT_READER_ABI_H

#include "fontengine/abi/FontEngineTypes.h"

typedef struct FontEngineSvgFontView FontEngineSvgFontView;

typedef enum FontEngineSvgPathType {
    FONT_ENGINE_SVG_PATH_MOVE = 0,
    FONT_ENGINE_SVG_PATH_LINE = 1,
    FONT_ENGINE_SVG_PATH_QUADRATIC = 2,
    FONT_ENGINE_SVG_PATH_CUBIC = 3,
    FONT_ENGINE_SVG_PATH_CLOSE = 4
} FontEngineSvgPathType;

typedef struct FontEngineSvgFontInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t glyph_count;
    double units_per_em;
    double ascent;
    double descent;
    double default_advance;
    double missing_advance;
    uint32_t missing_command_count;
    /* UTF-8 spans are owned by the view and remain valid until close. */
    const unsigned char *family_utf8;
    uint32_t family_length;
    const unsigned char *style_utf8;
    uint32_t style_length;
} FontEngineSvgFontInfo;

typedef struct FontEngineSvgGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    /* UTF-8 spans are owned by the view and remain valid until close. */
    const unsigned char *unicode_utf8;
    uint32_t unicode_length;
    const unsigned char *name_utf8;
    uint32_t name_length;
    double advance;
    uint32_t command_count;
} FontEngineSvgGlyphInfo;

typedef struct FontEngineSvgPathCommand {
    uint32_t type;
    /* Coordinates are in the font's units-per-em coordinate space. */
    double end_x;
    double end_y;
    double control1_x;
    double control1_y;
    double control2_x;
    double control2_y;
} FontEngineSvgPathCommand;

typedef struct FontEngineSvgFontAbi {
    FontEngineStatus (*open)(const unsigned char *bytes, uint32_t byte_count,
                                FontEngineSvgFontView **out_view);
    void (*close)(FontEngineSvgFontView *view);
    FontEngineStatus (*info)(const FontEngineSvgFontView *view, FontEngineSvgFontInfo *out_info);
    FontEngineStatus (*glyph)(const FontEngineSvgFontView *view, uint32_t index,
                                 FontEngineSvgGlyphInfo *out_info);
    FontEngineStatus (*find_glyph)(const FontEngineSvgFontView *view, const unsigned char *unicode_utf8,
                                      uint32_t unicode_length, uint32_t *out_index);
    FontEngineStatus (*glyph_command)(const FontEngineSvgFontView *view, uint32_t glyph_index,
                                         uint32_t command_index, FontEngineSvgPathCommand *out_command);
    FontEngineStatus (*missing_command)(const FontEngineSvgFontView *view, uint32_t command_index,
                                           FontEngineSvgPathCommand *out_command);
} FontEngineSvgFontAbi;

#endif
