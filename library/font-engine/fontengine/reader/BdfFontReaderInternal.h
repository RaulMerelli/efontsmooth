#ifndef FE_BDF_FONT_READER_INTERNAL_H
#define FE_BDF_FONT_READER_INTERNAL_H

#include "fontengine/reader/BdfFontReader.h"

#define BDF_MAX_BYTES (64u * 1024u * 1024u)
#define BDF_MAX_GLYPHS 65536u
#define BDF_MAX_DIMENSION 4096u
#define BDF_MAX_LINES 1000000u
#define BDF_MAX_LINE 131072u
#define BDF_UNMAPPED 0xffffffffu
#define BDF_FONT_SPECIFIC 0x40001u

#define BDF_FIELD_ENCODING 0x0001u
#define BDF_FIELD_DWIDTH 0x0002u
#define BDF_FIELD_SWIDTH 0x0004u
#define BDF_FIELD_DWIDTH1 0x0008u
#define BDF_FIELD_SWIDTH1 0x0010u
#define BDF_FIELD_VVECTOR 0x0020u
#define BDF_FIELD_BBX 0x0040u
#define BDF_FIELD_METRICSSET 0x0080u
#define BDF_FIELD_ATTRIBUTES 0x0100u

typedef struct BdfGlyph {
    uint32_t codepoint;
    uint32_t ordinal;
    uint32_t row_index;
    uint32_t row_bytes;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
    int32_t advance_y;
    int32_t vertical_advance_x;
    int32_t vertical_advance_y;
    int32_t vertical_origin_x;
    int32_t vertical_origin_y;
    double scalable_advance_x;
    double scalable_advance_y;
    double vertical_scalable_advance_x;
    double vertical_scalable_advance_y;
    uint32_t metrics_set;
    uint32_t attributes;
    unsigned char have_scalable_advance;
    unsigned char have_vertical_advance;
    unsigned char have_vertical_origin;
    unsigned char have_vertical_scalable_width;
} BdfGlyph;

struct FontEngineBdfView {
    const unsigned char *bytes;
    uint32_t byte_count;
    uint32_t *row_offsets;
    uint32_t row_count;
    BdfGlyph *glyphs;
    uint32_t *glyph_indices;
    uint32_t glyph_count;
    int32_t cell_width;
    int32_t cell_height;
    int32_t ascent;
    int32_t descent;
    uint32_t metrics_set;
    uint32_t bits_per_pixel;
    unsigned char have_global_vertical_scalable_width;
    uint32_t code_page;
    uint32_t name_length;
    unsigned char name[FONT_ENGINE_READER_NAME_CAPACITY];
};

typedef struct BdfLine {
    const unsigned char *data;
    uint32_t length;
    uint32_t number;
    uint32_t next_offset;
} BdfLine;

typedef struct BdfCharsetState {
    int have_registry;
    int have_encoding;
    int registry_ibm;
    int registry_iso10646;
    int registry_iso8859;
    int registry_koi8;
    int registry_font_specific;
    uint32_t koi8_encoding;
    uint32_t registry_cjk;
    int encoding_is_number;
    uint32_t encoding_number;
} BdfCharsetState;

int fe_bdf_next_line(const unsigned char *bytes, uint32_t length, uint32_t offset, BdfLine *line);
int fe_bdf_token(const BdfLine *line, uint32_t *position, const unsigned char **start, uint32_t *length);
int fe_bdf_token_equal(const unsigned char *value, uint32_t length, const char *literal);
int fe_bdf_parse_integer(const unsigned char *value, uint32_t length, int32_t *out_value);
int fe_bdf_read_size(const BdfLine *line, uint32_t position, int greymap, uint32_t *bits_per_pixel);
int fe_bdf_read_values(const BdfLine *line, uint32_t position, int32_t *values, uint32_t count);
int fe_bdf_read_number_values(const BdfLine *line, uint32_t position, double *values, uint32_t count);
int fe_bdf_valid_property(const BdfLine *line);
int fe_bdf_read_integer_property(const BdfLine *line, const char *name, int32_t *value);
int fe_bdf_read_charset_property(const BdfLine *line, BdfCharsetState *state);
int fe_bdf_read_charset_string(const unsigned char *name, uint32_t name_length,
                                const unsigned char *value, uint32_t value_length, BdfCharsetState *state);
int fe_bdf_resolve_charset(const BdfCharsetState *state, uint32_t *code_page);
uint32_t fe_bdf_codepage_unicode(uint32_t code_page, int32_t code);
int fe_bdf_decode_encoding(uint32_t code_page, int32_t *codepoint);
uint32_t fe_bdf_iso8859_unicode(uint32_t part, uint32_t byte_code);
int fe_bdf_valid_scalar(int32_t value);
int fe_bdf_mark_unique_field(uint32_t *fields, uint32_t field);
int fe_bdf_valid_hex_row(const unsigned char *bytes, uint32_t length);
int fe_bdf_read_attributes(const BdfLine *line, uint32_t position, uint32_t *attributes);
int fe_bdf_valid_keyword_scope(const unsigned char *key, uint32_t length, int in_glyph);
int fe_bdf_no_arguments(const BdfLine *line, uint32_t position);
int fe_bdf_read_encoding(const BdfLine *line, uint32_t position, uint32_t code_page,
                          BdfGlyph *glyph, uint32_t *fields);
uint32_t fe_bdf_named_codepoint(const unsigned char *name, uint32_t length);
int fe_bdf_compare_glyphs(const void *left, const void *right);
void fe_bdf_release_view(FontEngineBdfView *view);
int fe_bdf_has_trailing_data(const unsigned char *bytes, uint32_t length, uint32_t offset);

#endif
