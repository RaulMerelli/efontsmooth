#ifndef FONT_ENGINE_SFNT_READER_ABI_H
#define FONT_ENGINE_SFNT_READER_ABI_H

#include <stdint.h>

#define FONT_ENGINE_READER_NAME_CAPACITY 256u

typedef struct FontEngineSfntInfo {
    uint32_t struct_size;
    uint32_t version;
    uint16_t units_per_em;
    uint16_t glyph_count;
    uint16_t horizontal_metric_count;
    uint16_t cmap_format;
    int16_t ascent;
    int16_t descent;
    int16_t line_gap;
    int16_t underline_position;
    int16_t strike_position;
    uint16_t average_advance;
    uint16_t maximum_advance;
    uint16_t underline_thickness;
    uint16_t strike_thickness;
    uint16_t x_height;
    uint16_t cap_height;
    uint16_t family_length;
    uint16_t style_length;
    uint16_t family[FONT_ENGINE_READER_NAME_CAPACITY];
    uint16_t style[FONT_ENGINE_READER_NAME_CAPACITY];
    uint32_t flags;
    uint16_t weight_class;
    uint16_t width_class;
    uint16_t selection_flags;
    uint16_t mac_style;
    uint16_t full_name_length;
    uint16_t postscript_name_length;
    uint16_t full_name[FONT_ENGINE_READER_NAME_CAPACITY];
    uint16_t postscript_name[FONT_ENGINE_READER_NAME_CAPACITY];
    int16_t typographic_ascent;
    int16_t typographic_descent;
    int16_t typographic_line_gap;
    uint32_t has_typographic_metrics;
    uint16_t windows_ascent;
    uint16_t windows_descent;
    uint32_t has_windows_metrics;
} FontEngineSfntInfo;

#endif
