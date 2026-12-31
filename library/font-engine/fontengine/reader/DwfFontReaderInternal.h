#ifndef FE_DWF_FONT_READER_INTERNAL_H
#define FE_DWF_FONT_READER_INTERNAL_H

#include "fontengine/abi/FontEngineDwfReaderAbi.h"

enum {
    FE_DWF_VARIANT_COMPX10 = FONT_ENGINE_DWF_COMPX10,
    FE_DWF_VARIANT_TERMINAL = FONT_ENGINE_DWF_TERMINAL,
    FE_DWF_VARIANT_LEGACY = FONT_ENGINE_DWF_LEGACY,
    FE_DWF_VARIANT_MIT_X11 = FONT_ENGINE_DWF_MIT_X11
};

enum {
    FE_DWF_BITS_ROW_MSB = 1,
    FE_DWF_BITS_STREAM_LSB = 2,
    FE_DWF_BITS_STREAM_MSB = 3,
    FE_DWF_BITS_ROW_MSB_PADDED = 4,
    FE_DWF_BITS_ROW_MSB_MIRRORED = 5
};

typedef struct DwfGlyphRecord {
    uint32_t codepoint;
    uint32_t bitmap_offset;
    uint32_t bitmap_size;
    uint32_t bit_format;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
} DwfGlyphRecord;

typedef struct DwfParsedFont {
    uint32_t variant;
    uint32_t glyph_count;
    uint32_t first_codepoint;
    uint32_t last_codepoint;
    uint32_t fixed_width;
    int32_t font_width;
    int32_t font_height;
    int32_t ascent;
    int32_t descent;
    uint32_t name_offset;
    uint32_t name_length;
    DwfGlyphRecord glyphs[256];
} DwfParsedFont;

struct FontEngineDwfView {
    const unsigned char *bytes;
    uint32_t byte_count;
    DwfParsedFont font;
};

uint16_t fe_dwf_read_le16(const unsigned char *bytes, uint32_t offset);
uint32_t fe_dwf_read_le32(const unsigned char *bytes, uint32_t offset);
int32_t fe_dwf_read_signed_le16(const unsigned char *bytes, uint32_t offset);
int32_t fe_dwf_read_signed8(const unsigned char *bytes, uint32_t offset);
int fe_dwf_range_fits(uint64_t offset, uint64_t length, uint32_t byte_count);
int fe_dwf_add_glyph(DwfParsedFont *font, const DwfGlyphRecord *glyph);
int fe_dwf_parse_compx10(const unsigned char *bytes, uint32_t byte_count, DwfParsedFont *out_font);
int fe_dwf_parse_terminal(const unsigned char *bytes, uint32_t byte_count, DwfParsedFont *out_font);
int fe_dwf_parse_legacy(const unsigned char *bytes, uint32_t byte_count, DwfParsedFont *out_font);
int fe_dwf_parse_mit_x11(const unsigned char *bytes, uint32_t byte_count, DwfParsedFont *out_font);

#endif
