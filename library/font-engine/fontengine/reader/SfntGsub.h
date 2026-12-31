#ifndef FE_SFNT_GSUB_H
#define FE_SFNT_GSUB_H

#include "fontengine/abi/FontEngineTypes.h"
#include "fontengine/reader/SfntDirectory.h"
#include "fontengine/reader/SfntGdef.h"

typedef struct SfntGsubPlan {
    const unsigned char *bytes;
    uint32_t script_tag;
    uint32_t length;
    SfntGdef gdef;
    uint32_t lookup_list_offset;
    uint32_t feature_list_offset;
    uint32_t feature_substitution_offset;
    uint32_t langsys_offset;
    uint32_t required_feature_tag;
    uint32_t alternate_value;
    uint32_t feature_start;
    uint32_t feature_end;
    uint32_t feature_range_active;
    const FontEngineFeature *feature_overrides;
    uint32_t feature_override_count;
    uint32_t feature_default_tag;
    uint32_t feature_default_disabled;
    const uint32_t *caps_text;
    uint32_t caps_text_length;
    uint16_t lookup_count;
    uint16_t feature_lookup_count;
    uint16_t *lookup_indices;
    uint16_t small_caps_lookup_count;
    uint16_t *small_caps_lookup_indices;
    uint16_t rvrn_active;
    uint16_t rclt_active;
    uint16_t locl_active;
    uint16_t ccmp_active;
    uint16_t isol_active;
    uint16_t init_active;
    uint16_t medi_active;
    uint16_t fina_active;
    uint16_t fin2_active, fin3_active, med2_active;
    uint16_t rlig_active;
    uint16_t calt_active;
    uint16_t clig_active;
    uint16_t vert_active;
    uint16_t vrt2_active;
    uint16_t active;
    uint16_t small_caps_active;
} SfntGsubPlan;

typedef struct SfntGsubContextCursor {
    uint32_t start;
    uint32_t advance;
    int matched;
} SfntGsubContextCursor;

uint32_t fe_sfnt_gsub_feature_value_at(const SfntGsubPlan *plan, uint32_t cluster_start);
FontEngineStatus fe_sfnt_gsub_plan_init(const SfntDirectory *directory, const double *axis_coordinates,
                                            uint16_t axis_count, uint32_t script_tag, uint32_t language_tag,
                                            SfntGsubPlan *out_plan);
void fe_sfnt_gsub_plan_dispose(SfntGsubPlan *plan);
FontEngineStatus fe_sfnt_gsub_apply_liga(const SfntGsubPlan *plan, FontEngineGlyph *glyphs,
                                             uint32_t glyph_count, uint32_t *out_count,
                                             uint32_t glyph_capacity);
FontEngineStatus fe_sfnt_gsub_apply_small_caps(const SfntGsubPlan *plan, FontEngineGlyph *glyphs,
                                                   uint32_t glyph_count, uint32_t *out_count);
FontEngineStatus fe_sfnt_gsub_apply_lookup(const SfntGsubPlan *plan, uint16_t lookup_index,
                                               FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                               uint32_t glyph_capacity);
FontEngineStatus fe_sfnt_gsub_apply_feature(const SfntGsubPlan *plan, uint32_t feature_tag,
                                                FontEngineGlyph *glyphs, uint32_t *in_out_count,
                                                uint32_t glyph_capacity);
FontEngineStatus fe_sfnt_gsub_apply_feature_lookup(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                       FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                       uint32_t glyph_capacity);
FontEngineStatus fe_sfnt_gsub_apply_single_lookup_at(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                         FontEngineGlyph *glyphs, uint32_t glyph_count,
                                                         uint32_t glyph_index);
FontEngineStatus fe_sfnt_gsub_apply_context_lookup_at(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                          FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                          uint32_t glyph_capacity, uint32_t glyph_index);
FontEngineStatus fe_sfnt_gsub_apply_context_lookup(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                       FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                       uint32_t glyph_capacity);
FontEngineStatus fe_sfnt_gsub_apply_context_lookup_depth_at(
    const SfntGsubPlan *plan, uint16_t lookup_index, FontEngineGlyph *glyphs, uint32_t *glyph_count,
    uint32_t glyph_capacity, uint32_t glyph_index, uint16_t nesting_depth);
FontEngineStatus fe_sfnt_gsub_apply_feature_at(const SfntGsubPlan *plan, uint32_t feature_tag,
                                                   FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                   uint32_t glyph_capacity, uint32_t glyph_index);
FontEngineStatus fe_sfnt_gsub_apply_alternate_lookup_at(const SfntGsubPlan *plan,
                                                            uint16_t lookup_index, FontEngineGlyph *glyphs,
                                                            uint32_t glyph_count, uint32_t glyph_index);
FontEngineStatus fe_sfnt_gsub_apply_ligature_lookup_at(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                           FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                           uint32_t glyph_index, uint32_t *out_removed);
FontEngineStatus fe_sfnt_gsub_ligature_subtable_at(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                       uint32_t subtable, FontEngineGlyph *glyphs,
                                                       uint32_t *glyph_count, uint32_t glyph_index,
                                                       uint32_t *out_removed, int *out_matched);
FontEngineStatus fe_sfnt_gsub_apply_multiple_lookup_at(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                           FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                           uint32_t glyph_capacity, uint32_t glyph_index,
                                                           uint32_t *out_added);
FontEngineStatus fe_sfnt_gsub_apply_record_lookup_at(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                         FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                         uint32_t glyph_capacity, uint32_t glyph_index,
                                                         int32_t *out_delta);
FontEngineStatus fe_sfnt_gsub_apply_record_lookup_depth_at(
    const SfntGsubPlan *plan, uint16_t lookup_index, FontEngineGlyph *glyphs, uint32_t *glyph_count,
    uint32_t glyph_capacity, uint32_t glyph_index, int32_t *out_delta, uint16_t nesting_depth);
FontEngineStatus fe_sfnt_gsub_coverage_index(const unsigned char *bytes, uint32_t length, uint32_t offset,
                                                 uint32_t glyph, uint16_t *out_index);
FontEngineStatus fe_sfnt_gsub_apply_context_subtable(const SfntGsubPlan *plan, uint16_t lookup_type,
                                                         uint32_t subtable, FontEngineGlyph *glyphs,
                                                         uint32_t *glyph_count, uint32_t glyph_capacity);
FontEngineStatus fe_sfnt_gsub_apply_chain_context_subtable(const SfntGsubPlan *plan, uint32_t subtable,
                                                               FontEngineGlyph *glyphs,
                                                               uint32_t *glyph_count,
                                                               uint32_t glyph_capacity);
FontEngineStatus fe_sfnt_gsub_apply_context_subtable_at(const SfntGsubPlan *plan, uint16_t lookup_type,
                                                            uint32_t subtable, FontEngineGlyph *glyphs,
                                                            uint32_t *glyph_count, uint32_t glyph_capacity,
                                                            uint32_t target_glyph_index);
FontEngineStatus
fe_sfnt_gsub_apply_chain_context_subtable_at(const SfntGsubPlan *plan, uint32_t subtable,
                                              FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                              uint32_t glyph_capacity, uint32_t target_glyph_index);
FontEngineStatus fe_sfnt_gsub_apply_context_subtable_depth_at(
    const SfntGsubPlan *plan, uint16_t lookup_index, uint16_t lookup_type, uint32_t subtable,
    FontEngineGlyph *glyphs, uint32_t *glyph_count, uint32_t glyph_capacity, uint32_t target_glyph_index,
    uint16_t nesting_depth, SfntGsubContextCursor *cursor);
FontEngineStatus fe_sfnt_gsub_apply_chain_context_subtable_depth_at(
    const SfntGsubPlan *plan, uint16_t lookup_index, uint32_t subtable, FontEngineGlyph *glyphs,
    uint32_t *glyph_count, uint32_t glyph_capacity, uint32_t target_glyph_index, uint16_t nesting_depth,
    SfntGsubContextCursor *cursor);
FontEngineStatus fe_sfnt_gsub_apply_chain_format3(const SfntGsubPlan *plan, uint32_t subtable,
                                                      FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                      uint32_t glyph_capacity, uint32_t target_glyph_index,
                                                      uint16_t lookup_index, uint16_t nesting_depth,
                                                      SfntGsubContextCursor *cursor);
FontEngineStatus fe_sfnt_gsub_apply_records_at(const SfntGsubPlan *plan, uint32_t record_offset,
                                                   uint16_t record_count, uint16_t input_count,
                                                   FontEngineGlyph *glyphs, uint32_t at,
                                                   uint32_t *glyph_count, uint32_t glyph_capacity,
                                                   uint32_t target_glyph_index);
FontEngineStatus fe_sfnt_gsub_apply_records_depth_at(const SfntGsubPlan *plan, uint32_t record_offset,
                                                         uint16_t record_count, uint16_t input_count,
                                                         FontEngineGlyph *glyphs, uint32_t at,
                                                         uint32_t *glyph_count, uint32_t glyph_capacity,
                                                         uint32_t target_glyph_index, uint16_t nesting_depth);
FontEngineStatus fe_sfnt_gsub_apply_records_mapped_depth_at(
    const SfntGsubPlan *plan, uint32_t record_offset, uint16_t record_count, uint16_t input_count,
    FontEngineGlyph *glyphs, uint32_t at, const uint32_t *input_positions, uint32_t *glyph_count,
    uint32_t glyph_capacity, uint32_t target_glyph_index, uint16_t nesting_depth);
FontEngineStatus fe_sfnt_gsub_apply_reverse_chain_single(const SfntGsubPlan *plan, uint32_t subtable,
                                                             FontEngineGlyph *glyphs,
                                                             uint32_t glyph_count);
FontEngineStatus fe_sfnt_gsub_apply_reverse_chain_lookup_at(const SfntGsubPlan *plan,
                                                                uint16_t lookup_index,
                                                                FontEngineGlyph *glyphs,
                                                                uint32_t glyph_count, uint32_t glyph_index);
FontEngineStatus fe_sfnt_gsub_class_value(const SfntGsubPlan *plan, uint32_t class_def,
                                              uint32_t glyph_id, uint16_t *out_class);
FontEngineStatus fe_sfnt_gsub_lookup_flags(const SfntGsubPlan *plan, uint16_t lookup_index,
                                               uint16_t *out_flags);
FontEngineStatus fe_sfnt_gsub_lookup_ignores_glyph(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                       uint32_t glyph_id, int *out_ignored);
FontEngineStatus fe_sfnt_gsub_apply_records(const SfntGsubPlan *plan, uint32_t record_offset,
                                                uint16_t record_count, uint16_t input_count,
                                                FontEngineGlyph *glyphs, uint32_t at,
                                                uint32_t *glyph_count, uint32_t glyph_capacity);

#endif
