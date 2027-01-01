#ifndef FONT_ENGINE_INTERNAL_H
#define FONT_ENGINE_INTERNAL_H
#include "fontengine/abi/FontEngineAbi.h"
#include "fontengine/abi/FontEngineReaderAbi.h"
#include "fontengine/core/FontEngineBitmapGlyph.h"
#include "fontengine/core/FontEngineGlyphImageCache.h"
#include "fontengine/core/FontEngineGlyphMetrics.h"
#include "fontengine/core/FontEngineGlyphMetricsCache.h"
#include "fontengine/core/FontEngineFaceCatalog.h"
#include "fontengine/core/FontEnginePostscriptMap.h"
#include "fontengine/core/FontEngineAfmLigatures.h"
#include "fontengine/core/FontEngineScriptPlanCache.h"
#include "fontengine/core/FontEngineSourceCache.h"
#include "fontengine/core/FontEngineSourceKind.h"
#include "fontengine/core/FontEngineShpMap.h"
#include "fontengine/core/FontEngineType3Metrics.h"
#include "fontengine/core/FontEngineType1.h"
#include "fontengine/reader/PostscriptGlyphName.h"
#define FONT_ENGINE_INTERNAL_FILL_EVEN_ODD 0x80000000u
#define FONT_ENGINE_INTERNAL_SCANLINE 0x40000000u
#define FONT_ENGINE_INTERNAL_EXACT_FILL 0x20000000u
#define FONT_ENGINE_INTERNAL_SCANLINE_CENTER 0x10000000u
#define FONT_ENGINE_RESOURCE_PAYLOAD_SPAN 1u
#define FONT_ENGINE_RESOURCE_PAYLOAD_MAC_POST 2u
#define FONT_ENGINE_RESOURCE_CONTAINER_BINHEX 1u
struct FontEngine {
    FontEngineHostAbi host;
    uint64_t catalog_generation;
    uint64_t next_face_identity;
    FontEngineFaceCountEntry *face_counts;
    uint32_t face_count_size;
    uint32_t face_count_capacity;
    FontEngineSourceBytesEntry *source_bytes;
    uint32_t source_bytes_size;
    uint32_t source_bytes_capacity;
    uint32_t source_bytes_total;
    FontEngineResolveSourceHandoff *resolve_source_handoff;
    FontEngineEotView *catalog_eot_view;
    uint64_t catalog_eot_identity;
};
int font_engine_host_abi_valid(const FontEngineHostAbi *host);
FontEngineStatus font_engine_pfm_family_name(const FontEngineCachedFace *face, uint32_t code_page,
                                                    uint16_t *buffer, uint32_t capacity,
                                                    uint32_t *out_length);
struct FontEngineFont {
    uint32_t extra_references;
    uint64_t face_identity;
    uint64_t source_identity;
    uint32_t face_index;
    uint32_t matched_family_index;
    FontEngineFaceInfo face_info;
    double em_size;
    double device_pixels_per_unit;
    double point_size;
    double letter_spacing;
    double word_spacing;
    double oblique_angle_degrees;
    uint32_t code_page;
    FontEngineSnfBitmapFormat snf_bitmap_format;
    int has_snf_bitmap_format;
    struct FontEngineFallbackState *fallback;
    uint32_t flags;
    FontEngineFontStyle style;
    double synthetic_slant;
    int synthetic_bold;
    FontEngineMetrics sfnt_metrics;
    int has_sfnt_metrics;
    FontEngineCodepointRange *codepoint_ranges;
    uint32_t codepoint_range_count;
    int has_codepoint_range_override;
    FontEngineSourceBlob *source_blob;
    unsigned char *source_bytes;
    uint32_t source_byte_count;
    FontEngineSourceKind source_kind;
    FontEngineSfntView *sfnt_view;
    FontEngineSfntView *sfnt_default_view;
    uint16_t sfnt_gasp_behavior;
    uint16_t sfnt_gasp_version;
    int has_sfnt_gasp_behavior;
    int has_sfnt_variation;
    FontEngineEotView *eot_view;
    FontEngineFont *eudc_font;
    FontEngineSvgFontView *svg_font_view;
    struct SvgFontPaintDocument *svg_paint_document;
    uint32_t svg_max_unicode_scalars;
    int svg_small_caps;
    FontEngineType1View *type1_view;
    uint32_t type1_paint_type;
    double type1_stroke_width;
    FontEngineType1MapEntry *type1_map;
    uint32_t type1_map_count;
    FontEnginePostscriptSequenceMap type1_sequence_map;
    uint32_t type1_notdef_index;
    double type1_notdef_advance;
    double type1_notdef_advance_y;
    FontEngineType3View *type3_view;
    FontEngineType3MapEntry *type3_map;
    uint32_t type3_map_count;
    uint32_t type3_notdef_index;
    double type3_notdef_advance, type3_notdef_advance_y;
    double type3_notdef_secondary_advance_x, type3_notdef_secondary_advance_y;
    double type3_notdef_secondary_origin_x, type3_notdef_secondary_origin_y;
    FontEngineAfmView *afm_view;
    unsigned char *type1_afm_bytes;
    uint32_t *type1_afm_indices;
    uint32_t *type1_afm_glyphs;
    FontEnginePfmView *pfm_view;
    uint32_t pfm_default_glyph;
    double pfm_default_advance;
    int has_pfm_default_glyph;
    FontEnginePkView *pk_view;
    FontEnginePkInfo pk_info;
    FontEngineAfmMapEntry *afm_map;
    uint32_t afm_map_count;
    FontEnginePostscriptSequenceMap afm_sequence_map;
    AfmLigaturePair *afm_ligatures;
    uint32_t afm_ligature_count;
    FontEngineBdfView *bdf_view;
    FontEnginePsfView *psf_view;
    FontEnginePsfInfo psf_info;
    FontEngineMacNfntView *mac_nfnt_view;
    FontEngineMacNfntInfo mac_nfnt_info;
    int mac_nfnt_script;
    int mac_nfnt_symbol;
    unsigned char *mac_nfnt_color_table_bytes;
    uint32_t mac_nfnt_color_table_byte_count;
    uint32_t mac_nfnt_color_rgba[256];
    unsigned char mac_nfnt_color_present[32];
    uint32_t mac_nfnt_color_count;
    FontEngineMacFondKernPair *mac_fond_pairs;
    uint32_t mac_fond_pair_count;
    FontEngineVfontView *vfont_view;
    FontEngineVfontInfo vfont_info;
    FontEngineBmfView *bmf_view;
    FontEnginePcfView *pcf_view;
    FontEnginePcfInfo pcf_info;
    FontEngineWindowsFntView *windows_fnt_view;
    FontEngineWindowsFntInfo windows_fnt_info;
    FontEngineOs2View *os2_view;
    FontEngineOs2Info os2_info;
    FontEngineDwfView *dwf_view;
    FontEngineDwfInfo dwf_info;
    FontEngineSunNewsView *sun_news_view;
    FontEngineSunNewsInfo sun_news_info;
    FontEngineFzxView *fzx_view;
    FontEngineFzxInfo fzx_info;
    int latin_plan_ready;
    FontEngineStatus gsub_plan_status;
    FontEngineStatus gpos_plan_status;
    SfntGsubPlan gsub_plan;
    SfntGposPlan gpos_plan;
    FontEngineScriptPlanCache script_plan_cache;
    FontEngineAmigaStrikeView *amiga_view;
    FontEngineAmigaBitmapStrikeInfo amiga_info;
    FontEngineAmigaAnimView *amiga_anim_view;
    FontEngineAmigaAnimInfo amiga_anim_info;
    FontEngineAmigaAnimFontMapView *amiga_animfont_map_view;
    FontEngineAmigaAnimFontMapInfo amiga_animfont_map_info;
    FontEngineSfnView *sfn_view;
    FontEngineSfnInfo sfn_info;
    FontEngineShpView *shp_view;
    FontEngineShpInfo shp_info;
    FontEngineShpMapEntry *shp_map;
    uint32_t shp_map_count;
    uint32_t shp_notdef_index;
    double shp_notdef_advance;
    FontEngineSnfView *snf_view;
    FontEngineSnfInfo snf_info;
    FontEngineGlyphImageCacheEntry *glyph_image_cache;
    uint32_t glyph_image_cache_size;
    uint32_t glyph_image_cache_bytes;
    uint32_t glyph_image_cache_age;
    FontEnginePendingOutline pending_outline;
    FontEngineGlyphMetricsCache glyph_metrics_cache;
    FontEngineHorizontalCacheEntry *horizontal_cache;
};
FontEngineStatus font_engine_bitmap_source_info(const unsigned char *bytes, uint32_t byte_count,
                                                       const FontEngineReaderAbi *reader,
                                                       FontEngineCachedFace *out_face);
FontEngineStatus font_engine_snf_source_info(const unsigned char *bytes, uint32_t byte_count,
                                                    const FontEngineReaderAbi *reader,
                                                    FontEngineCachedFace *out_face);
FontEngineStatus font_engine_count_sfnt_faces(const unsigned char *bytes, uint32_t byte_count,
                                                     uint32_t *out_count,
                                                     FontEngineCachedFace **out_faces);
FontEngineStatus font_engine_mac_resource_fork_source_faces(const unsigned char *bytes,
                                                                   uint32_t byte_count,
                                                                   const FontEngineReaderAbi *reader,
                                                                   uint32_t *out_count,
                                                                   FontEngineCachedFace **out_faces);
FontEngineStatus font_engine_mac_post_resource_pfb(const unsigned char *bytes, uint32_t byte_count,
                                                          const FontEngineReaderAbi *reader,
                                                          unsigned char **out_bytes,
                                                          uint32_t *out_byte_count);
FontEngineStatus font_engine_mac_post_source_faces(const unsigned char *bytes, uint32_t byte_count,
                                                          const FontEngineReaderAbi *reader,
                                                          uint32_t *out_count,
                                                          FontEngineCachedFace **out_faces);
FontEngineStatus font_engine_sfn_source_faces(const unsigned char *bytes, uint32_t byte_count,
                                                     const FontEngineReaderAbi *reader,
                                                     uint32_t *out_count,
                                                     FontEngineCachedFace **out_faces);
FontEngineStatus font_engine_sfn_open_resolved_font(FontEngineFont *font,
                                                           const FontEngineReaderAbi *reader);
FontEngineStatus font_engine_sfn_supports_character(const FontEngineFont *font,
                                                           const FontEngineReaderAbi *reader,
                                                           uint32_t codepoint, int *out_supported);
FontEngineStatus font_engine_sfn_shape(const FontEngineFont *font,
                                              const FontEngineReaderAbi *reader, const uint32_t *text,
                                              uint32_t text_length, FontEngineTextDirection direction,
                                              int liga_enabled, int kerning_enabled,
                                              FontEngineGlyphRun *run);
FontEngineStatus font_engine_sfn_glyph_outline(const FontEngineFont *font,
                                                      const FontEngineReaderAbi *reader, uint32_t glyph_id,
                                                      FontEngineOutlineCommand *commands,
                                                      uint32_t capacity, uint32_t *out_count);
FontEngineStatus font_engine_sfn_glyph_image(const FontEngineFont *font,
                                                    const FontEngineReaderAbi *reader, uint32_t glyph_id,
                                                    const FontEngineGlyphRenderOptions *options,
                                                    FontEngineGlyphImageInfo *in_out_info,
                                                    unsigned char *rgba, uint32_t capacity);
FontEngineStatus font_engine_glyph_image_uncached(FontEngine *engine, const FontEngineFont *font,
                                                         uint64_t face_identity, uint32_t glyph_id,
                                                         const FontEngineGlyphRenderOptions *options,
                                                         FontEngineGlyphImageInfo *in_out_info,
                                                         unsigned char *rgba, uint32_t capacity);
FontEngineStatus font_engine_svg_source_faces(const unsigned char *bytes, uint32_t byte_count,
                                                     const FontEngineReaderAbi *reader,
                                                     uint32_t *out_count,
                                                     FontEngineCachedFace **out_faces);
FontEngineStatus font_engine_svg_open_resolved_font(FontEngineFont *font,
                                                           const FontEngineReaderAbi *reader);
FontEngineStatus font_engine_type3_source_faces(const unsigned char *bytes, uint32_t byte_count,
                                                       const FontEngineReaderAbi *reader,
                                                       uint32_t *out_count,
                                                       FontEngineCachedFace **out_faces);
FontEngineStatus font_engine_type3_open_resolved_font(FontEngineFont *font,
                                                             const FontEngineReaderAbi *reader);
FontEngineStatus font_engine_type3_prepare_map(FontEngineFont *font,
                                                      const FontEngineReaderAbi *reader);
FontEngineStatus font_engine_type3_supports_character(const FontEngineFont *font,
                                                             uint32_t codepoint, int *out_supported);
FontEngineStatus font_engine_shp_source_faces(const unsigned char *bytes, uint32_t byte_count,
                                                     const FontEngineReaderAbi *reader,
                                                     uint32_t *out_count,
                                                     FontEngineCachedFace **out_faces);
FontEngineStatus font_engine_shp_open_resolved_font(FontEngineFont *font,
                                                           const FontEngineReaderAbi *reader);
FontEngineStatus font_engine_shp_prepare_map(FontEngineFont *font,
                                                    const FontEngineReaderAbi *reader);
FontEngineStatus font_engine_shp_supports_character(const FontEngineFont *font, uint32_t codepoint,
                                                           int *out_supported);
FontEngineStatus font_engine_shp_shape(const FontEngineFont *font, const uint32_t *text,
                                              const FontEngineReaderAbi *reader, uint32_t text_length,
                                              FontEngineTextDirection direction,
                                              FontEngineGlyphRun *run);
FontEngineStatus font_engine_validate_outline_options(const FontEngineFont *font,
                                                             const FontEngineGlyphRenderOptions *options);
FontEngineStatus font_engine_shp_vertical_vector(const FontEngineFont *font, uint32_t glyph_id,
                                                        FontEngineVectorCommand **out_commands,
                                                        uint32_t *out_count);
FontEngineStatus font_engine_shp_glyph_bounds(FontEngine *engine, const FontEngineFont *font,
                                                     uint64_t face_identity, uint32_t glyph_id, double *left,
                                                     double *top, double *right, double *bottom);
FontEngineStatus font_engine_shp_image_bounds(FontEngine *engine, const FontEngineFont *font,
                                                     uint64_t face_identity, uint32_t glyph_id, int vertical,
                                                     double *left, double *top, double *right,
                                                     double *bottom);
FontEngineStatus font_engine_shp_rasterize(FontEngine *engine, const FontEngineFont *font,
                                                  uint64_t face_identity, uint32_t glyph_id,
                                                  double device_scale, double subpixel_x, double subpixel_y,
                                                  const FontEngineGlyphRenderOptions *options,
                                                  unsigned char *coverage, int width, int height, int stride,
                                                  int *out_origin_x, int *out_origin_y);
FontEngineStatus font_engine_shp_rasterize_image(FontEngine *engine, const FontEngineFont *font,
                                                        uint64_t face_identity, uint32_t glyph_id,
                                                        const FontEngineGlyphRenderOptions *options,
                                                        unsigned char *coverage, int width, int height,
                                                        int stride, int *out_origin_x, int *out_origin_y);
FontEngineStatus font_engine_type3_shape(const FontEngineFont *font, const uint32_t *text,
                                                uint32_t text_length, FontEngineTextDirection direction,
                                                FontEngineGlyphRun *run);
FontEngineStatus font_engine_type3_glyph_outline(const FontEngineFont *font,
                                                        const FontEngineReaderAbi *reader,
                                                        uint32_t glyph_id,
                                                        FontEngineOutlineCommand *commands,
                                                        uint32_t capacity, uint32_t *out_count);
uint32_t font_engine_jis0208_unicode(uint32_t code, int extended);
FontEngineStatus font_engine_afm_glyph_metrics(const FontEngineFont *font, uint32_t glyph_id,
                                                      FontEngineGlyphMetrics *out_metrics);
FontEngineStatus font_engine_afm_source_face(const unsigned char *bytes, uint32_t byte_count,
                                                    const FontEngineReaderAbi *reader,
                                                    FontEngineCachedFace *out_face);
FontEngineStatus font_engine_afm_open_resolved_font(FontEngineFont *font,
                                                           const FontEngineReaderAbi *reader);
FontEngineStatus font_engine_afm_prepare_map(FontEngineFont *font,
                                                    const FontEngineReaderAbi *reader);
const FontEngineAfmMapEntry *font_engine_afm_find_entry(const FontEngineFont *font,
                                                               uint32_t codepoint);
FontEngineStatus font_engine_afm_supports_character(const FontEngineFont *font, uint32_t codepoint,
                                                           int *out_supported);
FontEngineStatus font_engine_afm_shape(const FontEngineFont *font, const uint32_t *text,
                                              uint32_t text_length, FontEngineTextDirection direction,
                                              int kerning_enabled, int ligatures, FontEngineGlyphRun *run);
FontEngineStatus font_engine_pfm_source_face(const unsigned char *bytes, uint32_t byte_count,
                                                    const FontEngineReaderAbi *reader,
                                                    FontEngineCachedFace *out_face);
FontEngineStatus font_engine_pfm_open_resolved_font(FontEngineFont *font,
                                                           const FontEngineReaderAbi *reader);
FontEngineStatus font_engine_pfm_prepare_map(FontEngineFont *font,
                                                    const FontEngineReaderAbi *reader);
FontEngineStatus font_engine_svg_supports_character(const FontEngineFont *font,
                                                           const FontEngineReaderAbi *reader,
                                                           uint32_t codepoint, int *out_supported);
FontEngineStatus font_engine_svg_shape(const FontEngineFont *font,
                                              const FontEngineReaderAbi *reader, const uint32_t *text,
                                              uint32_t text_length, FontEngineTextDirection direction,
                                              int kerning_enabled, int vertical_kerning_enabled,
                                              int ligatures_enabled, const char *language,
                                              uint32_t language_length, FontEngineGlyphRun *run);
FontEngineStatus font_engine_svg_glyph_outline(const FontEngineFont *font,
                                                      const FontEngineReaderAbi *reader, uint32_t glyph_id,
                                                      FontEngineOutlineCommand *commands,
                                                      uint32_t capacity, uint32_t *out_count);
FontEngineStatus font_engine_shape_bitmap_extended(const FontEngineFont *font, const uint32_t *text,
                                                          uint32_t text_length,
                                                          FontEngineTextDirection direction,
                                                          int kerning_enabled, FontEngineGlyphRun *run);
FontEngineStatus font_engine_shape_windows_fnt(const FontEngineFont *font, const uint32_t *text,
                                                      uint32_t text_length,
                                                      FontEngineTextDirection direction,
                                                      FontEngineGlyphRun *run);
FontEngineStatus font_engine_shape_snf(const FontEngineFont *font, const uint32_t *text,
                                              uint32_t text_length, FontEngineTextDirection direction,
                                              FontEngineGlyphRun *run);
FontEngineStatus font_engine_open_cached_bitmap_view(FontEngineFont *font);
FontEngineStatus font_engine_amiga_anim_glyph_image(const FontEngineFont *font,
                                                           const FontEngineReaderAbi *reader,
                                                           uint32_t glyph_id,
                                                           const FontEngineGlyphRenderOptions *options,
                                                           FontEngineGlyphImageInfo *in_out_info,
                                                           unsigned char *rgba, uint32_t capacity);
FontEngineStatus font_engine_shape_amiga_anim(const FontEngineFont *font, const uint32_t *text,
                                                     uint32_t text_length,
                                                     FontEngineTextDirection direction,
                                                     FontEngineGlyphRun *run);
FontEngineStatus font_engine_sun_news_find_glyph(const FontEngineFont *font,
                                                        const FontEngineReaderAbi *reader,
                                                        uint32_t codepoint, uint32_t *out_index,
                                                        FontEngineSunNewsGlyphInfo *out_info);
FontEngineStatus font_engine_shape_sun_news(const FontEngineFont *font, const uint32_t *text,
                                                   uint32_t text_length, FontEngineTextDirection direction,
                                                   FontEngineGlyphRun *run);
FontEngineStatus font_engine_shape_psf(const FontEngineFont *font, const uint32_t *text,
                                              uint32_t text_length, FontEngineTextDirection direction,
                                              FontEngineGlyphRun *run);
int font_engine_psf_sequence_covers_at(const FontEngineFont *font, const uint32_t *text,
                                           uint32_t text_length, uint32_t index, uint32_t *current_end);
uint32_t font_engine_psf_sequence_end_at(const FontEngineFont *font, const uint32_t *text,
                                             uint32_t text_length, uint32_t index, uint32_t current_end);
FontEngineStatus font_engine_shape_mac_nfnt(const FontEngineFont *font, const uint32_t *text,
                                                   uint32_t text_length, FontEngineTextDirection direction,
                                                   int kerning_enabled, FontEngineGlyphRun *run);
FontEngineStatus font_engine_core_read_source(FontEngine *engine, uint64_t identity,
                                                     unsigned char **out_bytes, uint32_t *out_byte_count);
FontEngineStatus font_engine_core_source_face_count(FontEngine *engine, uint64_t identity,
                                                           uint32_t *out_count);
FontEngineStatus font_engine_core_source_face_info(FontEngine *engine, uint64_t identity,
                                                          uint32_t face_index,
                                                          FontEngineFaceInfo *out_info);
FontEngineStatus font_engine_core_source_face_name(FontEngine *engine, uint64_t identity,
                                                          uint32_t face_index, FontEngineNameKind kind,
                                                          uint16_t *buffer, uint32_t capacity,
                                                          uint32_t *out_required);
FontEngineStatus font_engine_set_face_properties(FontEngine *engine, uint64_t identity,
                                                        uint32_t face_index,
                                                        const FontEngineFaceProperties *properties);
void font_engine_clear_face_properties(FontEngineCachedFace *face);
FontEngineStatus font_engine_validate_request(const FontEngineFontRequest *request);
FontEngineStatus font_engine_find_face(FontEngine *engine, const FontEngineFontRequest *request,
                                              uint64_t *out_source, uint32_t *out_face,
                                              FontEngineFaceInfo *out_info, uint32_t *out_family);
FontEngineStatus font_engine_find_generic_face(FontEngine *engine,
                                                      const FontEngineFontRequest *request,
                                                      uint64_t *out_source, uint32_t *out_face,
                                                      FontEngineFaceInfo *out_info);
void font_engine_select_synthetic_style(FontEngineFont *font, const FontEngineFontRequest *request,
                                            const FontEngineCachedFace *cached);
FontEngineStatus font_engine_resolve_font(FontEngine *engine,
                                                 const FontEngineFontRequest *request,
                                                 FontEngineFont **out_font);
FontEngineStatus font_engine_resolve_cached_resource_payload(FontEngineFont *font,
                                                                    const FontEngineCachedFace *cached);
void font_engine_release_font(FontEngine *engine, FontEngineFont *font);
FontEngineStatus font_engine_retain_font(FontEngine *engine, FontEngineFont *font);
FontEngineStatus font_engine_font_info(FontEngine *engine, const FontEngineFont *font,
                                              FontEngineFontInfo *out_info);
FontEngineStatus font_engine_font_metrics(FontEngine *engine, const FontEngineFont *font,
                                                 FontEngineMetrics *out_metrics);
FontEngineStatus font_engine_face_metrics(FontEngine *engine, const FontEngineFont *font,
                                                 uint64_t face_identity, FontEngineMetrics *out_metrics);
void font_engine_apply_sfnt_mvar_metrics(FontEngineFont *font);
FontEngineStatus font_engine_supports_character(FontEngine *engine, const FontEngineFont *font,
                                                       uint32_t codepoint, int *out_supported);
FontEngineStatus font_engine_map_character(FontEngine *engine, const FontEngineFont *font,
                                                uint32_t codepoint, uint32_t *out_glyph_id);
FontEngineStatus font_engine_shape_unicode(FontEngine *engine, FontEngineFont *font,
                                                  const uint32_t *text, uint32_t text_length,
                                                  const FontEngineShapeRequest *request,
                                                  FontEngineGlyphRun *in_out_run);
int font_engine_shape_direction_supported(FontEngineSourceKind source_kind,
                                              FontEngineTextDirection direction);
uint32_t font_engine_shape_infer_script_tag(uint32_t codepoint);
int font_engine_shape_is_indic_scalar(uint32_t codepoint, uint32_t script);
int font_engine_shape_is_supported_complex_scalar(uint32_t codepoint, uint32_t script);
int font_engine_shape_is_indic_script(uint32_t script);
int font_engine_shape_needs_mixed(const FontEngineFont *font, const uint32_t *text, uint32_t length,
                                      uint32_t script, FontEngineTextDirection direction, uint32_t ltr,
                                      uint32_t rtl, uint32_t embedding, uint32_t arabic_number,
                                      uint32_t bracket);
int font_engine_shape_requires_complex_shaping(uint32_t codepoint);
FontEngineStatus font_engine_shape_mixed_direction(FontEngine *engine, FontEngineFont *font,
                                                          const uint32_t *text, uint32_t text_length,
                                                          const FontEngineShapeRequest *request,
                                                          FontEngineGlyphRun *in_out_run);
FontEngineStatus font_engine_glyph_image(FontEngine *engine, const FontEngineFont *font,
                                                uint64_t face_identity, uint32_t glyph_id,
                                                const FontEngineGlyphRenderOptions *options,
                                                FontEngineGlyphImageInfo *in_out_info, unsigned char *rgba,
                                                uint32_t capacity);
FontEngineStatus font_engine_glyph_image_view(FontEngine *engine, const FontEngineFont *font,
                                                     uint64_t face_identity, uint32_t glyph_id,
                                                     const FontEngineGlyphRenderOptions *options,
                                                     FontEngineGlyphImageInfo *info,
                                                     unsigned char *scratch, uint32_t capacity,
                                                     const unsigned char **out_pixels);
FontEngineStatus font_engine_bitmap_glyph_image(const FontEngineFont *font,
                                                       const FontEngineReaderAbi *reader,
                                                       uint32_t glyph_id,
                                                       const FontEngineGlyphRenderOptions *options,
                                                       FontEngineGlyphImageInfo *in_out_info,
                                                       unsigned char *rgba, uint32_t capacity);
FontEngineStatus font_engine_outline_glyph_image(FontEngine *engine, const FontEngineFont *font,
                                                        uint64_t face_identity, uint32_t glyph_id,
                                                        const FontEngineGlyphRenderOptions *options,
                                                        FontEngineGlyphImageInfo *in_out_info,
                                                        unsigned char *rgba, uint32_t capacity);
FontEngineStatus font_engine_sfnt_color_glyph_image(FontEngine *engine,
                                                           const FontEngineFont *font,
                                                           uint64_t face_identity, uint32_t glyph_id,
                                                           const FontEngineGlyphRenderOptions *options,
                                                           FontEngineGlyphImageInfo *in_out_info,
                                                           unsigned char *rgba, uint32_t capacity);
FontEngineStatus font_engine_sfnt_color_palette_entry(const unsigned char *bytes, uint32_t length,
                                                             uint32_t palette_index, uint16_t palette_entry,
                                                             uint32_t foreground, uint32_t *out_rgba);
FontEngineStatus font_engine_sfnt_mac_bitmap_glyph_image(
    const FontEngineFont *font, uint32_t glyph_id, const FontEngineGlyphRenderOptions *options,
    FontEngineGlyphImageInfo *in_out_info, unsigned char *rgba, uint32_t capacity);
FontEngineStatus font_engine_windows_vector_glyph_image(FontEngine *engine,
                                                               const FontEngineFont *font,
                                                               uint64_t face_identity, uint32_t glyph_id,
                                                               const FontEngineGlyphRenderOptions *options,
                                                               FontEngineGlyphImageInfo *in_out_info,
                                                               unsigned char *rgba, uint32_t capacity);
FontEngineStatus font_engine_glyph_outline(FontEngine *engine, const FontEngineFont *font,
                                                  uint64_t face_identity, uint32_t glyph_id,
                                                  FontEngineOutlineCommand *commands, uint32_t capacity,
                                                  uint32_t *out_count);
FontEngineStatus font_engine_glyph_vector(FontEngine *engine, const FontEngineFont *font,
                                                 uint64_t face_identity, uint32_t glyph_id,
                                                 FontEngineVectorCommand *commands, uint32_t capacity,
                                                 uint32_t *out_count);
FontEngineStatus font_engine_type3_glyph_vector(const FontEngineFont *font,
                                                       const FontEngineReaderAbi *reader,
                                                       uint32_t glyph_id,
                                                       FontEngineVectorCommand *commands,
                                                       uint32_t capacity, uint32_t *out_count);
FontEngineStatus font_engine_glyph_bounds(FontEngine *engine, const FontEngineFont *font,
                                                 uint64_t face_identity, uint32_t glyph_id, double *left,
                                                 double *top, double *right, double *bottom);
FontEngineStatus font_engine_glyph_raster_bounds(FontEngine *engine, const FontEngineFont *font,
                                                        uint64_t face_identity, uint32_t glyph_id,
                                                        double *left, double *top, double *right,
                                                        double *bottom);
FontEngineStatus font_engine_measure_outline(const FontEngineOutlineCommand *commands,
                                                    uint32_t command_count, double *left, double *top,
                                                    double *right, double *bottom);
FontEngineStatus font_engine_load_indexed_bitmap(const FontEngineFont *font,
                                                        const FontEngineReaderAbi *reader,
                                                        uint32_t codepoint, int load_samples,
                                                        FontEngineBitmapGlyph *out_glyph);
FontEngineStatus font_engine_type3_rasterize(FontEngine *engine, const FontEngineFont *font,
                                                    uint64_t face_identity, uint32_t glyph_id,
                                                    double device_scale, double subpixel_x, double subpixel_y,
                                                    int origin_x, int origin_y, unsigned char *coverage,
                                                    int width, int height, int stride, uint32_t flags);
FontEngineStatus font_engine_vector_stroke(const FontEngineVectorCommand *commands, uint32_t count,
                                                  double stroke_width, uint32_t line_cap, uint32_t line_join,
                                                  double miter_limit, double device_scale, double subpixel_x,
                                                  double subpixel_y, int origin_x, int origin_y,
                                                  unsigned char *coverage, int width, int height, int stride,
                                                  uint32_t flags);
FontEngineStatus font_engine_type3_bounds(FontEngine *engine, const FontEngineFont *font,
                                                 uint64_t face_identity, uint32_t glyph_id, double *left, double *top,
                                                 double *right, double *bottom);
#endif
