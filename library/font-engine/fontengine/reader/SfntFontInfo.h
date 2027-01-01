#ifndef FE_SFNT_FONT_INFO_H
#define FE_SFNT_FONT_INFO_H

#include "fontengine/reader/SfntDirectory.h"
#include "fontengine/abi/FontEngineSfntReaderAbi.h"

#define FE_SFNT_NAME_CAPACITY 256u

enum {
    FE_SFNT_INFO_UNICODE = 1u,
    FE_SFNT_INFO_OUTLINE = 2u,
    FE_SFNT_INFO_BITMAP = 4u,
    FE_SFNT_INFO_COLOR = 8u,
    FE_SFNT_INFO_VARIABLE = 16u,
    FE_SFNT_INFO_METADATA_ONLY = 32u
};

typedef struct SfntFontInfo {
    uint16_t units_per_em;
    uint16_t glyph_count;
    uint16_t horizontal_metric_count;
    uint16_t cmap_format;
    uint16_t cmap_windows_codepage;
    unsigned char cmap_iso;
    unsigned char cmap_custom;
    unsigned char cmap_symbol;
    unsigned char cmap_mac;
    unsigned char cmap_mac_encoding;
    uint32_t cmap_offset;
    uint32_t cmap_length;
    uint32_t cmap_variation_offset;
    uint32_t cmap_variation_length;
    uint32_t hmtx_offset;
    uint32_t hmtx_length;
    uint32_t glyf_offset;
    uint32_t glyf_length;
    uint32_t loca_offset;
    uint32_t loca_length;
    uint16_t loca_format;
    unsigned char has_glyf;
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
    uint16_t weight_class;
    uint16_t width_class;
    uint16_t selection_flags;
    uint16_t mac_style;
    uint32_t flags;
    uint16_t family_length;
    uint16_t style_length;
    uint16_t full_name_length;
    uint16_t postscript_name_length;
    int16_t typographic_ascent;
    int16_t typographic_descent;
    int16_t typographic_line_gap;
    unsigned char has_typographic_metrics;
    uint16_t windows_ascent;
    uint16_t windows_descent;
    unsigned char has_windows_metrics;
    uint16_t family[FE_SFNT_NAME_CAPACITY];
    uint16_t style[FE_SFNT_NAME_CAPACITY];
    uint16_t full_name[FE_SFNT_NAME_CAPACITY];
    uint16_t postscript_name[FE_SFNT_NAME_CAPACITY];
} SfntFontInfo;

void font_engine_copy_sfnt_info(const SfntFontInfo *source, FontEngineSfntInfo *out_info);

/* Catalog-only callers may pack the metadata payloads into a smaller buffer.
   Outline offsets, lengths and optional table presence come from layout.
   Rendering requires a full view with a single coordinate space. */
int fe_sfnt_catalog_info(const SfntDirectory *directory, const SfntDirectory *layout,
                         int measure_advances, SfntFontInfo *out_info);
int fe_sfnt_font_info_parse(const SfntDirectory *directory, SfntFontInfo *out_info);
int fe_sfnt_cmap_select(const SfntDirectory *directory, const SfntTable *cmap,
                         SfntFontInfo *out_info);
int fe_sfnt_cmap_validate(const SfntDirectory *directory, uint32_t offset, uint32_t table_length,
                           uint16_t *out_format);
int fe_sfnt_cmap_glyph_for_codepoint(const SfntDirectory *directory, const SfntFontInfo *info,
                                      uint32_t codepoint, uint16_t *out_glyph);
int fe_sfnt_cmap_glyph_for_encoded(const SfntDirectory *directory, const SfntFontInfo *info,
                                   uint32_t code, uint16_t *out_glyph);
int fe_sfnt_cmap_glyph_for_variation(const SfntDirectory *directory, const SfntFontInfo *info,
                                      uint32_t codepoint, uint32_t selector, uint16_t *out_glyph);
int fe_sfnt_advance_for_glyph(const SfntDirectory *directory, const SfntFontInfo *info, uint32_t glyph,
                               uint16_t *out_advance);

#endif
