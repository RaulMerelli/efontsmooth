#ifndef FE_SHP_FONT_INTERNAL_H
#define FE_SHP_FONT_INTERNAL_H

#include "fontengine/abi/FontEngineReaderAbi.h"

typedef struct ShpGlyph {
    uint16_t code;
    unsigned char name[256];
    uint32_t name_length;
    uint16_t *instructions;
    uint32_t instruction_count;
} ShpGlyph;

typedef struct ShpGlyphIndex {
    uint16_t code;
    uint32_t glyph_index;
} ShpGlyphIndex;

struct FontEngineShpView {
    uint32_t flags;
    uint32_t above;
    uint32_t below;
    uint32_t modes;
    uint32_t encoding;
    uint32_t embedding_type;
    unsigned char name[256];
    uint32_t name_length;
    ShpGlyph *glyphs;
    uint32_t glyph_count;
    uint32_t glyph_capacity;
    ShpGlyphIndex *glyph_indexes;
    uint32_t glyph_index_count;
    uint32_t glyph_index_capacity;
};

int fe_shp_parse_text(const unsigned char *bytes, uint32_t byte_count, FontEngineShpView *view);
int fe_shp_parse_shx(const unsigned char *bytes, uint32_t byte_count, FontEngineShpView *view);
int fe_shp_parse_bigfont(const unsigned char *bytes, uint32_t byte_count, FontEngineShpView *view);
int fe_shp_validate_glyph(const uint16_t *codes, uint32_t count, int bigfont, uint16_t **references,
                           uint32_t *reference_count, uint32_t *reference_capacity);
int fe_shp_parse_program(const unsigned char *bytes, uint32_t byte_count, int unicode, int bigfont,
                          uint16_t **out_codes, uint32_t *out_count);
int fe_shp_append_glyph(FontEngineShpView *view, const ShpGlyph *glyph);
void fe_shp_sort_glyph_indexes(FontEngineShpView *view);
int fe_shp_header_kind(const unsigned char *bytes, uint32_t byte_count, int *unicode, int *bigfont);
void fe_shp_release(FontEngineShpView *view);
FontEngineStatus font_engine_open_shp(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineShpView **out_view);
void font_engine_close_shp(FontEngineShpView *view);
FontEngineStatus font_engine_shp_info(const FontEngineShpView *view,
                                             FontEngineShpInfo *out_info);
FontEngineStatus font_engine_shp_glyph(const FontEngineShpView *view, uint32_t index,
                                              FontEngineShpGlyphInfo *out_info);
FontEngineStatus font_engine_shp_instructions(const FontEngineShpView *view, uint32_t glyph_index,
                                                     uint16_t *items, uint32_t capacity,
                                                     uint32_t *out_required);
FontEngineStatus font_engine_shp_map_packed_unicode(
    const FontEngineShpView *view, uint32_t code_page, FontEngineShpCodePageDecoder decoder,
    void *context, FontEngineShpUnicodeMapping *items, uint32_t capacity, uint32_t *out_required);
FontEngineStatus font_engine_shp_glyph_vector(const FontEngineShpView *view, uint32_t glyph_index,
                                                     FontEngineVectorCommand *commands, uint32_t capacity,
                                                     uint32_t *out_count, double *out_advance);
FontEngineStatus font_engine_shp_glyph_vector_oriented(const FontEngineShpView *view,
                                                              uint32_t glyph_index, uint32_t vertical,
                                                              FontEngineVectorCommand *commands,
                                                              uint32_t capacity, uint32_t *out_count,
                                                              double *out_advance);

FontEngineStatus font_engine_shp_glyph_vector_vertical(const FontEngineShpView *view,
                                                              uint32_t glyph_index,
                                                              FontEngineVectorCommand *commands,
                                                              uint32_t capacity, uint32_t *out_count,
                                                              double *out_advance);

#endif
