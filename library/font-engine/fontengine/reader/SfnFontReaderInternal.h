#ifndef FE_SFN_FONT_READER_INTERNAL_H
#define FE_SFN_FONT_READER_INTERNAL_H

#include "fontengine/reader/SfnFontReader.h"

#define SFN_MAX_BYTES (64u * 1024u * 1024u)
#define SFN_MAX_GLYPHS 262144u
#define SFN_MAX_LAYERS 1000000u
#define SFN_MAX_FONTS 1024u
#define SFN_UNICODE_LIMIT 0x110000u

typedef struct SfnString {
    uint32_t offset;
    uint32_t length;
} SfnString;

typedef struct SfnGlyph {
    uint32_t codepoint;
    uint32_t first_layer;
    uint32_t layer_count;
    uint32_t width, height, advance_x, advance_y, overlap;
} SfnGlyph;

typedef struct SfnLayer {
    uint32_t fragment_id;
    uint32_t x, y;
    int32_t color_index;
} SfnLayer;

struct FontEngineSfnView {
    const unsigned char *bytes;
    unsigned char *owned_bytes;
    uint32_t byte_count;
    uint32_t data_end;
    uint32_t fragment_end;
    uint32_t type, width, height, baseline, underline;
    uint32_t ligature_offset, ligature_end, ligature_count;
    uint32_t kerning_offset, kerning_end;
    SfnString strings[6];
    FontEngineSfnColor colors[254];
    uint32_t color_count;
    SfnGlyph *glyphs;
    uint32_t glyph_count, glyph_capacity;
    SfnLayer *layers;
    uint32_t layer_count, layer_capacity;
    SfnFragmentData *fragments;
    uint32_t fragment_count, fragment_capacity;
    uint32_t *fragment_slots;
    uint32_t fragment_slot_count;
};

FontEngineStatus fe_sfn_parse_font(const unsigned char *bytes, uint32_t byte_count,
                                       FontEngineSfnView **out_view);
void fe_sfn_destroy_view(FontEngineSfnView *view);
int fe_sfn_validate_optional(FontEngineSfnView *view);

#endif
