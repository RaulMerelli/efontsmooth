#ifndef FONT_ENGINE_READER_ABI_H
#define FONT_ENGINE_READER_ABI_H

#include <stddef.h>

#include "fontengine/abi/FontEngineTypes.h"
#include "fontengine/abi/FontEngineExport.h"
#include "fontengine/abi/FontEngineMacReaderAbi.h"
#include "fontengine/abi/FontEngineDwfReaderAbi.h"
#include "fontengine/abi/FontEngineSunNewsReaderAbi.h"
#include "fontengine/abi/FontEngineSpecializedReaderAbi.h"
#include "fontengine/abi/FontEngineType1ReaderAbi.h"
#include "fontengine/abi/FontEngineType3ReaderAbi.h"
#include "fontengine/abi/FontEngineShpReaderAbi.h"
#include "fontengine/abi/FontEngineWindowsFntReaderAbi.h"
#include "fontengine/abi/FontEngineWindowsFonReaderAbi.h"
#include "fontengine/abi/FontEnginePfmReaderAbi.h"
#include "fontengine/abi/FontEngineSfntReaderAbi.h"
#include "fontengine/abi/FontEngineBdfReaderTypes.h"
#include "fontengine/abi/FontEngineSnfReaderAbi.h"
#include "fontengine/abi/FontEngineAfmAbi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FONT_ENGINE_READER_ABI_VERSION 68u

enum {
    FONT_ENGINE_SFNT_INFO_UNICODE = 1u,
    FONT_ENGINE_SFNT_INFO_OUTLINE = 2u,
    FONT_ENGINE_SFNT_INFO_BITMAP = 4u,
    FONT_ENGINE_SFNT_INFO_COLOR = 8u,
    FONT_ENGINE_SFNT_INFO_VARIABLE = 16u,
    FONT_ENGINE_SFNT_INFO_METADATA_ONLY = 32u
};

typedef struct FontEngineSfntView FontEngineSfntView;
typedef struct FontEngineOs2View FontEngineOs2View;
typedef struct FontEngineBdfView FontEngineBdfView;
typedef struct FontEnginePsfView FontEnginePsfView;
typedef struct FontEngineVfontView FontEngineVfontView;
typedef struct FontEngineBmfView FontEngineBmfView;
typedef struct FontEngineFzxView FontEngineFzxView;
typedef struct FontEnginePcfView FontEnginePcfView;
typedef struct FontEngineSnfView FontEngineSnfView;
typedef struct FontEngineAfmView FontEngineAfmView;
typedef struct FontEnginePkView FontEnginePkView;
typedef struct FontEngineWindowsFntView FontEngineWindowsFntView;

typedef struct FontEngineOs2Info {
    uint32_t struct_size;
    uint32_t version;
    uint32_t code_page;
    uint32_t first_character;
    uint32_t last_character;
    uint32_t default_character;
    uint32_t break_character;
    uint32_t glyph_count;
    int32_t em_units;
    int32_t ascent;
    int32_t descent;
    int32_t cell_height;
    int32_t default_cell_width;
    int32_t default_advance;
    uint16_t cell_record_size;
    uint16_t definition_flags;
    uint16_t family_length;
    unsigned char family_raw[32];
} FontEngineOs2Info;

typedef struct FontEngineOs2GlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t codepoint;
    uint32_t required_pixel_count;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t advance;
} FontEngineOs2GlyphInfo;

typedef struct FontEnginePsfInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t glyph_count;
    uint32_t version_number;
    uint32_t has_unicode_table;
    int32_t width;
    int32_t height;
    uint32_t bytes_per_glyph;
} FontEnginePsfInfo;

typedef struct FontEnginePsfGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t codepoint;
    uint32_t required_pixel_count;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
} FontEnginePsfGlyphInfo;

typedef struct FontEngineVfontInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t glyph_count;
    uint32_t big_endian;
    int32_t maximum_width;
    int32_t maximum_height;
    int32_t ascent;
    int32_t descent;
} FontEngineVfontInfo;

typedef struct FontEngineVfontGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t codepoint;
    uint32_t required_pixel_count;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
} FontEngineVfontGlyphInfo;

typedef struct FontEngineBmfInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t format_version;
    uint32_t glyph_count;
    uint32_t alpha_bits;
    uint32_t palette_size;
    uint32_t kerning_count;
    int32_t line_height;
    int32_t ascent;
    int32_t descent;
    int32_t add_space;
    uint32_t name_length;
    unsigned char name[FONT_ENGINE_READER_NAME_CAPACITY];
    /* Peare-compatible packed colors in 0xAARRGGBB form. */
    uint32_t palette_argb[256];
    uint32_t palette_variant_count;
    uint32_t palette_colors_per_variant;
} FontEngineBmfInfo;

#define FONT_ENGINE_BMF_INFO_BASE_SIZE ((uint32_t)offsetof(FontEngineBmfInfo, palette_variant_count))

typedef struct FontEngineBmfGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t codepoint;
    uint32_t required_sample_count;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
} FontEngineBmfGlyphInfo;

typedef struct FontEngineFzxInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t glyph_count;
    int32_t line_height;
    int32_t tracking;
    int32_t maximum_width;
} FontEngineFzxInfo;

typedef struct FontEngineFzxGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t codepoint;
    uint32_t required_pixel_count;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
} FontEngineFzxGlyphInfo;

typedef struct FontEnginePcfBounds {
    int32_t left;
    int32_t right;
    int32_t advance;
    int32_t ascent;
    int32_t descent;
    uint32_t attributes;
} FontEnginePcfBounds;

enum {
    FONT_ENGINE_PCF_ACCEL_NO_OVERLAP = 1u,
    FONT_ENGINE_PCF_ACCEL_CONSTANT_METRICS = 2u,
    FONT_ENGINE_PCF_ACCEL_TERMINAL_FONT = 4u,
    FONT_ENGINE_PCF_ACCEL_CONSTANT_WIDTH = 8u,
    FONT_ENGINE_PCF_ACCEL_INK_INSIDE = 16u,
    FONT_ENGINE_PCF_ACCEL_INK_METRICS = 32u,
    FONT_ENGINE_PCF_ACCEL_DRAW_RIGHT_TO_LEFT = 64u
};

typedef struct FontEnginePcfInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t glyph_count;
    uint32_t mapping_count;
    uint32_t name_length;
    unsigned char name[FONT_ENGINE_READER_NAME_CAPACITY];
    int32_t ascent;
    int32_t descent;
    uint32_t accelerator_table_type;
    uint32_t accelerator_format;
    uint32_t accelerator_flags;
    uint32_t accelerator_has_ink_bounds;
    int32_t accelerator_max_overlap;
    FontEnginePcfBounds min_bounds;
    FontEnginePcfBounds max_bounds;
    FontEnginePcfBounds ink_min_bounds;
    FontEnginePcfBounds ink_max_bounds;
    /* The encoded default character and its physical glyph, or UINT32_MAX when absent. */
    uint32_t default_character;
    uint32_t default_glyph_index;
} FontEnginePcfInfo;

#define FONT_ENGINE_PCF_INFO_V1_SIZE ((uint32_t)offsetof(FontEnginePcfInfo, accelerator_table_type))
#define FONT_ENGINE_PCF_INFO_V2_SIZE ((uint32_t)offsetof(FontEnginePcfInfo, default_character))

typedef struct FontEnginePcfGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t codepoint;
    uint32_t required_pixel_count;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
    uint32_t attributes;
} FontEnginePcfGlyphInfo;

#define FONT_ENGINE_PCF_GLYPH_INFO_V1_SIZE ((uint32_t)offsetof(FontEnginePcfGlyphInfo, attributes))

enum {
    FONT_ENGINE_PCF_GLYPH_HAS_INK_METRICS = 1u,
    FONT_ENGINE_PCF_GLYPH_HAS_SWIDTH = 2u,
    FONT_ENGINE_PCF_GLYPH_HAS_NAME = 4u
};
typedef struct FontEnginePcfGlyphDetails {
    uint32_t struct_size;
    uint32_t index;
    uint32_t flags;
    FontEnginePcfBounds metrics;
    FontEnginePcfBounds ink_metrics;
    int32_t scalable_width;
    const unsigned char *name; /* Borrowed until close_pcf. */
    uint32_t name_length;
} FontEnginePcfGlyphDetails;
typedef struct FontEnginePkInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t glyph_count;
    uint32_t design_size;
    uint32_t checksum;
    uint32_t horizontal_pixels_per_point;
    uint32_t vertical_pixels_per_point;
    uint32_t comment_length;
    unsigned char comment[FONT_ENGINE_READER_NAME_CAPACITY];
} FontEnginePkInfo;
typedef struct FontEnginePkGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t codepoint;
    uint32_t required_pixel_count;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    int32_t advance;
} FontEnginePkGlyphInfo;
typedef struct FontEngineReaderAbi {
    uint32_t struct_size;
    uint32_t version;
    /* Input bytes remain borrowed and unchanged until close_sfnt returns. face_index selects a TTC face. */
    FontEngineStatus (*open_sfnt)(const unsigned char *bytes, uint32_t byte_count, uint32_t face_index,
                                     FontEngineSfntView **out_view);
    void (*close_sfnt)(FontEngineSfntView *view);
    FontEngineStatus (*sfnt_info)(const FontEngineSfntView *view, FontEngineSfntInfo *out_info);
    FontEngineStatus (*sfnt_set_variation_axes)(FontEngineSfntView *view,
                                                   const FontEngineVariationAxis *axes,
                                                   uint32_t axis_count);
    FontEngineStatus (*sfnt_mvar_delta)(const FontEngineSfntView *view, uint32_t value_tag,
                                           double *out_delta);
    /* Advances are returned in font design units; convert with units_per_em. */
    FontEngineStatus (*glyph)(const FontEngineSfntView *view, uint32_t codepoint, uint32_t *out_glyph,
                                 double *out_advance);
    /* OS/2 resource bytes are borrowed until close_os2 returns. */
    FontEngineStatus (*open_os2)(const unsigned char *bytes, uint32_t byte_count,
                                    FontEngineOs2View **out_view);
    void (*close_os2)(FontEngineOs2View *view);
    FontEngineStatus (*os2_info)(const FontEngineOs2View *view, FontEngineOs2Info *out_info);
    /* Null pixels with zero capacity queries mask bytes; otherwise pixels are row-major 0/255. */
    FontEngineStatus (*os2_glyph)(const FontEngineOs2View *view, uint32_t index,
                                     FontEngineOs2GlyphInfo *out_info, unsigned char *pixels,
                                     uint32_t capacity, uint32_t *out_required);
    /* BDF bytes remain borrowed until close_bdf; output pixels are row-major 0/255 coverage. */
    FontEngineStatus (*open_bdf)(const unsigned char *bytes, uint32_t byte_count,
                                    FontEngineBdfView **out_view);
    void (*close_bdf)(FontEngineBdfView *view);
    FontEngineStatus (*bdf_info)(const FontEngineBdfView *view, FontEngineBdfInfo *out_info);
    FontEngineStatus (*bdf_glyph)(const FontEngineBdfView *view, uint32_t codepoint,
                                     FontEngineBdfGlyphInfo *out_info, unsigned char *pixels,
                                     uint32_t capacity, uint32_t *out_required);
    FontEngineStatus (*open_psf)(const unsigned char *bytes, uint32_t byte_count,
                                    FontEnginePsfView **out_view);
    void (*close_psf)(FontEnginePsfView *view);
    FontEngineStatus (*psf_info)(const FontEnginePsfView *view, FontEnginePsfInfo *out_info);
    FontEngineStatus (*psf_glyph)(const FontEnginePsfView *view, uint32_t codepoint,
                                     FontEnginePsfGlyphInfo *out_info, unsigned char *pixels,
                                     uint32_t capacity, uint32_t *out_required);
    FontEngineStatus (*open_vfont)(const unsigned char *bytes, uint32_t byte_count,
                                      FontEngineVfontView **out_view);
    void (*close_vfont)(FontEngineVfontView *view);
    FontEngineStatus (*vfont_info)(const FontEngineVfontView *view, FontEngineVfontInfo *out_info);
    FontEngineStatus (*vfont_glyph)(const FontEngineVfontView *view, uint32_t codepoint,
                                       FontEngineVfontGlyphInfo *out_info, unsigned char *pixels,
                                       uint32_t capacity, uint32_t *out_required);
    FontEngineStatus (*open_bmf)(const unsigned char *bytes, uint32_t byte_count,
                                    FontEngineBmfView **out_view);
    void (*close_bmf)(FontEngineBmfView *view);
    FontEngineStatus (*bmf_info)(const FontEngineBmfView *view, FontEngineBmfInfo *out_info);
    FontEngineStatus (*bmf_glyph)(const FontEngineBmfView *view, uint32_t codepoint,
                                     FontEngineBmfGlyphInfo *out_info, unsigned char *samples,
                                     uint32_t capacity, uint32_t *out_required);
    FontEngineStatus (*bmf_kerning)(const FontEngineBmfView *view, uint32_t left_codepoint,
                                       uint32_t right_codepoint, int32_t *out_adjustment);
    FontEngineStatus (*open_fzx)(const unsigned char *bytes, uint32_t byte_count,
                                    FontEngineFzxView **out_view);
    void (*close_fzx)(FontEngineFzxView *view);
    FontEngineStatus (*fzx_info)(const FontEngineFzxView *view, FontEngineFzxInfo *out_info);
    FontEngineStatus (*fzx_glyph)(const FontEngineFzxView *view, uint32_t codepoint,
                                     FontEngineFzxGlyphInfo *out_info, unsigned char *pixels,
                                     uint32_t capacity, uint32_t *out_required);
    FontEngineStatus (*open_pcf)(const unsigned char *bytes, uint32_t byte_count,
                                    FontEnginePcfView **out_view);
    void (*close_pcf)(FontEnginePcfView *view);
    FontEngineStatus (*pcf_info)(const FontEnginePcfView *view, FontEnginePcfInfo *out_info);
    FontEngineStatus (*pcf_glyph)(const FontEnginePcfView *view, uint32_t codepoint,
                                     FontEnginePcfGlyphInfo *out_info, unsigned char *pixels,
                                     uint32_t capacity, uint32_t *out_required);
    /* SNF v4 requires caller-supplied server bitmap settings to read glyph pixels. */
    FontEngineStatus (*open_snf)(const unsigned char *bytes, uint32_t byte_count,
                                    FontEngineSnfView **out_view);
    void (*close_snf)(FontEngineSnfView *view);
    FontEngineStatus (*snf_info)(const FontEngineSnfView *view, FontEngineSnfInfo *out_info);
    FontEngineStatus (*snf_glyph)(const FontEngineSnfView *view, uint32_t codepoint,
                                     FontEngineSnfGlyphInfo *out_info);
    /* AFM contains metrics and kerning; glyph output has no outline or bitmap. */
    FontEngineStatus (*open_afm)(const unsigned char *bytes, uint32_t byte_count,
                                    FontEngineAfmView **out_view);
    void (*close_afm)(FontEngineAfmView *view);
    FontEngineStatus (*afm_info)(const FontEngineAfmView *view, FontEngineAfmInfo *out_info);
    FontEngineStatus (*afm_glyph_at)(const FontEngineAfmView *view, uint32_t index,
                                        FontEngineAfmGlyphInfo *out_info);
    FontEngineStatus (*afm_ligature_at)(const FontEngineAfmView *view, uint32_t glyph_index,
                                           uint32_t ligature_index, FontEngineAfmLigatureInfo *out_info);
    FontEngineStatus (*afm_find_glyph)(const FontEngineAfmView *view, uint32_t codepoint,
                                          FontEngineAfmGlyphInfo *out_info);
    FontEngineStatus (*open_pk)(const unsigned char *bytes, uint32_t byte_count,
                                   FontEnginePkView **out_view);
    void (*close_pk)(FontEnginePkView *view);
    FontEngineStatus (*pk_info)(const FontEnginePkView *view, FontEnginePkInfo *out_info);
    FontEngineStatus (*pk_glyph)(const FontEnginePkView *view, uint32_t codepoint,
                                    FontEnginePkGlyphInfo *out_info, unsigned char *pixels,
                                    uint32_t capacity, uint32_t *out_required);
    /* Windows FNT bytes remain borrowed and unchanged until close_windows_fnt. */
    FontEngineStatus (*open_windows_fnt)(const unsigned char *bytes, uint32_t byte_count,
                                            FontEngineWindowsFntView **out_view);
    void (*close_windows_fnt)(FontEngineWindowsFntView *view);
    FontEngineStatus (*windows_fnt_info)(const FontEngineWindowsFntView *view,
                                            FontEngineWindowsFntInfo *out_info);
    FontEngineStatus (*windows_fnt_glyph)(const FontEngineWindowsFntView *view, uint32_t codepoint,
                                             FontEngineWindowsFntGlyphInfo *out_info,
                                             unsigned char *pixels, uint32_t capacity,
                                             uint32_t *out_required);
    /* Vector FNT outline commands use the font's native pixel coordinate space. */
    FontEngineStatus (*windows_fnt_vector_outline)(const FontEngineWindowsFntView *view,
                                                      uint32_t codepoint,
                                                      FontEngineOutlineCommand *commands,
                                                      uint32_t capacity, uint32_t *out_required,
                                                      int32_t *out_advance);
    /* OS/2 GPI outline coordinates and advance are in the font's design units. */
    FontEngineStatus (*os2_outline)(const FontEngineOs2View *view, uint32_t index,
                                       FontEngineOutlineCommand *commands, uint32_t capacity,
                                       uint32_t *out_required, int32_t *out_advance);
    FontEngineMacReaderAbi mac;
    /* DEC DWF supports CompX10, terminal, legacy, and both MIT X11 layouts. */
    FontEngineStatus (*open_dwf)(const unsigned char *bytes, uint32_t byte_count,
                                    FontEngineDwfView **out_view);
    void (*close_dwf)(FontEngineDwfView *view);
    FontEngineStatus (*dwf_info)(const FontEngineDwfView *view, FontEngineDwfInfo *out_info);
    FontEngineStatus (*dwf_glyph)(const FontEngineDwfView *view, uint32_t index,
                                     FontEngineDwfGlyphInfo *out_info, unsigned char *coverage,
                                     uint32_t capacity, uint32_t *out_required);
    FontEngineStatus (*open_sun_news)(const unsigned char *bytes, uint32_t byte_count,
                                         FontEngineSunNewsView **out_view);
    void (*close_sun_news)(FontEngineSunNewsView *view);
    FontEngineStatus (*sun_news_info)(const FontEngineSunNewsView *view,
                                         FontEngineSunNewsInfo *out_info);
    FontEngineStatus (*sun_news_glyph)(const FontEngineSunNewsView *view, uint32_t index,
                                          FontEngineSunNewsGlyphInfo *out_info, unsigned char *coverage,
                                          uint32_t capacity, uint32_t *out_required);
    FontEngineSpecializedReaderAbi specialized;
    /* Type 1 PFA/PFB bytes are borrowed until close returns. */
    FontEngineType1Abi type1;
    FontEngineType3Abi type3;
    FontEngineShpAbi shp;
    FontEngineStatus (*open_pfm)(const unsigned char *bytes, uint32_t byte_count,
                                    FontEnginePfmView **out_view);
    void (*close_pfm)(FontEnginePfmView *view);
    FontEngineStatus (*pfm_info)(const FontEnginePfmView *view, FontEnginePfmInfo *out_info);
    FontEngineStatus (*pfm_glyph_at)(const FontEnginePfmView *view, uint32_t index,
                                        FontEnginePfmGlyphInfo *out_info);
    /* SFNT vertical advance is returned in font design units; requires vhea/vmtx metrics. */
    FontEngineStatus (*sfnt_vertical_advance)(const FontEngineSfntView *view, uint32_t glyph_id,
                                                 double *out_advance);
    /* SFNT vertical-origin Y is returned in font design units. */
    FontEngineStatus (*sfnt_vertical_origin_y)(const FontEngineSfntView *view, uint32_t glyph_id,
                                                  double *out_origin_y);
    FontEngineStatus (*afm_kerning)(const FontEngineAfmView *view, uint32_t left_glyph,
                                       uint32_t right_glyph, uint32_t direction, double *out_x,
                                       double *out_y);
    FontEngineStatus (*pfm_kerning)(const FontEnginePfmView *view, uint32_t left_glyph,
                                       uint32_t right_glyph, double *out_adjustment);
    FontEngineWindowsFonReaderAbi windows_fon;
    /* Pixels are row-major 0/255; format settings describe the SNF source server. */
    FontEngineStatus (*snf_glyph_pixels)(const FontEngineSnfView *view, uint32_t codepoint,
                                            const FontEngineSnfBitmapFormat *format,
                                            FontEngineSnfGlyphInfo *out_info, unsigned char *pixels,
                                            uint32_t capacity, uint32_t *out_required);
    /* PSF scalar and sequence lookup return physical glyph indices for shaping. */
    FontEngineStatus (*psf_find_glyph)(const FontEnginePsfView *view, uint32_t codepoint,
                                          uint32_t *out_glyph_index);
    /* Returns the longest PSF Unicode sequence matching the start of text. */
    FontEngineStatus (*psf_match_sequence)(const FontEnginePsfView *view, const uint32_t *text,
                                              uint32_t text_length, uint32_t *out_glyph_index,
                                              uint32_t *out_matched_length);
    /* Physical PSF glyph indices are the glyph IDs emitted by the shaper. */
    FontEngineStatus (*psf_glyph_index)(const FontEnginePsfView *view, uint32_t glyph_index,
                                           FontEnginePsfGlyphInfo *out_info, unsigned char *pixels,
                                           uint32_t capacity, uint32_t *out_required);
    FontEngineStatus (*afm_track_kern_count)(const FontEngineAfmView *view, uint32_t *out_count);
    FontEngineStatus (*afm_track_kern_at)(const FontEngineAfmView *view, uint32_t index,
                                             FontEngineAfmTrackKernInfo *out_info);
    /* Returns AFM track displacement in points, clamped outside the sample point-size interval. */
    FontEngineStatus (*afm_track_kern_value)(const FontEngineAfmView *view, int32_t degree,
                                                double point_size, double *out_value);
    FontEngineStatus (*afm_composite_count)(const FontEngineAfmView *view, uint32_t *out_count);
    FontEngineStatus (*afm_composite_at)(const FontEngineAfmView *view, uint32_t index,
                                            FontEngineAfmCompositeInfo *out_info);
    FontEngineStatus (*afm_composite_part_at)(const FontEngineAfmView *view, uint32_t composite_index,
                                                 uint32_t part_index,
                                                 FontEngineAfmCompositePartInfo *out_info);
    /* BDF physical indices include unencoded and alternate glyphs. */
    FontEngineStatus (*bdf_glyph_at)(const FontEngineBdfView *view, uint32_t index,
                                        FontEngineBdfGlyphInfo *out_info, unsigned char *pixels,
                                        uint32_t capacity, uint32_t *out_required);
    FontEngineStatus (*bdf_find_glyph)(const FontEngineBdfView *view, uint32_t codepoint,
                                          uint32_t *out_glyph_id);
    /* Physical PCF indices include unencoded glyphs. */
    FontEngineStatus (*pcf_glyph_at)(const FontEnginePcfView *view, uint32_t index,
                                        FontEnginePcfGlyphInfo *out_info, unsigned char *pixels,
                                        uint32_t capacity, uint32_t *out_required);
    FontEngineStatus (*pcf_glyph_details)(const FontEnginePcfView *view, uint32_t index,
                                             FontEnginePcfGlyphDetails *out_info);
    FontEngineStatus (*pcf_find_glyph)(const FontEnginePcfView *view, uint32_t codepoint,
                                          uint32_t *out_glyph_id);
    /* Intrinsic color FNT pixels in straight RGBA8 order, top-down. Capacity and required are bytes. */
    FontEngineStatus (*windows_fnt_glyph_rgba)(const FontEngineWindowsFntView *view, uint32_t codepoint,
                                                  FontEngineWindowsFntGlyphInfo *out_info,
                                                  unsigned char *pixels, uint32_t capacity,
                                                  uint32_t *out_required);
    /* HAM frames return straight RGBA8 bytes. Indexed frames return UNSUPPORTED.
       Frame pixel indices contain HAM commands only when this operation is supported. */
    FontEngineStatus (*amiga_anim_frame_rgba)(const FontEngineAmigaAnimView *view, uint32_t index,
                                                 unsigned char *pixels, uint32_t capacity,
                                                 uint32_t *out_required);
    /* Dual-orientation SHP/SHX, using the final downward displacement as advance.
       Returns UNSUPPORTED for nonvertical final displacement or a horizontal-only font. */
    FontEngineStatus (*shp_glyph_vector_vertical)(const FontEngineShpView *view, uint32_t glyph_index,
                                                     FontEngineVectorCommand *commands, uint32_t capacity,
                                                     uint32_t *out_count, double *out_advance);
    FontEnginePfmExtendedAbi pfm_extended;
} FontEngineReaderAbi;
FE_FONTENGINE_API const FontEngineReaderAbi *font_engine_reader_get_abi(uint32_t requested_version);
#ifdef __cplusplus
}
#endif
#endif
