#ifndef FE_WINDOWS_FNT_READER_INTERNAL_H
#define FE_WINDOWS_FNT_READER_INTERNAL_H

#include "fontengine/reader/WindowsFntReader.h"

#define WINDOWS_FNT_MAX_GLYPHS 256u

struct FontEngineWindowsFntView {
    const unsigned char *bytes;
    uint32_t byte_count, declared_size, format_version, glyph_count;
    uint32_t first, last, default_offset, break_offset, character_set;
    uint32_t width_bytes, bits_offset, face_name_length, final_offset;
    uint32_t pixel_width, pixel_height, ascent, average_width, maximum_width;
    uint32_t pitch_and_family, type, glyph_format_flags;
    uint32_t color_depth, color_table;
    uint32_t heights[WINDOWS_FNT_MAX_GLYPHS], strides[WINDOWS_FNT_MAX_GLYPHS];
    uint32_t widths[WINDOWS_FNT_MAX_GLYPHS];
    uint32_t offsets[WINDOWS_FNT_MAX_GLYPHS];
    double bearings_x[WINDOWS_FNT_MAX_GLYPHS];
    double advances[WINDOWS_FNT_MAX_GLYPHS];
    unsigned char face_name[FONT_ENGINE_READER_NAME_CAPACITY];
};

int fe_windows_fnt_validate_color(FontEngineWindowsFntView *view, uint32_t table_offset);
void fe_windows_fnt_decode_color(const FontEngineWindowsFntView *view, uint32_t index,
                                 unsigned char *pixels, int rgba);

#endif
