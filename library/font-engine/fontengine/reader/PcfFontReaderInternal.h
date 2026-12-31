#ifndef FE_PCF_FONT_READER_INTERNAL_H
#define FE_PCF_FONT_READER_INTERNAL_H

#include "fontengine/abi/FontEngineReaderAbi.h"

typedef struct PcfAccelerator {
    uint32_t table_type;
    uint32_t format;
    uint32_t flags;
    uint32_t has_ink_bounds;
    int32_t max_overlap;
    int32_t ascent;
    int32_t descent;
    FontEnginePcfBounds min_bounds;
    FontEnginePcfBounds max_bounds;
    FontEnginePcfBounds ink_min_bounds;
    FontEnginePcfBounds ink_max_bounds;
} PcfAccelerator;

typedef struct PcfMetric {
    int32_t left, right, advance, ascent, descent;
    uint32_t attributes;
} PcfMetric;

typedef struct PcfMapping {
    uint32_t codepoint, glyph_index;
} PcfMapping;

struct FontEnginePcfView {
    const unsigned char *bytes;
    uint32_t byte_count;
    PcfMetric *metrics;
    PcfMapping *mappings;
    uint32_t *bitmap_offsets;
    uint32_t glyph_count, mapping_count;
    uint32_t default_character, default_glyph_index;
    uint32_t bitmap_data_offset, bitmap_length;
    uint32_t bitmap_format, scan_bytes, glyph_pad;
    int32_t maximum_ascent, maximum_descent;
    int32_t font_ascent, font_descent;
    PcfAccelerator accelerator;
    FontEnginePcfGlyphDetails *details;
    uint32_t name_length;
    unsigned char name[FONT_ENGINE_READER_NAME_CAPACITY];
};

FontEngineStatus font_engine_pcf_find_glyph(const FontEnginePcfView *view, uint32_t codepoint,
    uint32_t *out_glyph_id);
int fe_pcf_read_details(FontEnginePcfView *view, const unsigned char **data, const uint32_t *sizes);
FontEngineStatus font_engine_pcf_glyph_at(const FontEnginePcfView *view, uint32_t index,
    FontEnginePcfGlyphInfo *out_info, unsigned char *pixels, uint32_t capacity, uint32_t *out_required);
FontEngineStatus font_engine_pcf_glyph(const FontEnginePcfView *view, uint32_t codepoint,
    FontEnginePcfGlyphInfo *out_info, unsigned char *pixels, uint32_t capacity, uint32_t *out_required);
FontEngineStatus font_engine_pcf_glyph_details(const FontEnginePcfView *view, uint32_t index,
    FontEnginePcfGlyphDetails *out_info);

int fe_pcf_read_accelerator(const unsigned char *data, uint32_t size, uint32_t table_type,
                             uint32_t format, PcfAccelerator *accelerator);

#endif
