#ifndef FE_SFNT_GPOS_H
#define FE_SFNT_GPOS_H

#include "fontengine/abi/FontEngineTypes.h"
#include "fontengine/reader/SfntDirectory.h"
#include "fontengine/reader/SfntGdef.h"
#include "fontengine/reader/SfntVariation.h"

typedef struct SfntGposAdjustment {
    double x_placement[2];
    double y_placement[2];
    double x_advance[2];
    double y_advance[2];
} SfntGposAdjustment;

typedef struct SfntGposGlyphAdjustment {
    double x_placement;
    double y_placement;
    double x_advance;
    double y_advance;
} SfntGposGlyphAdjustment;

typedef struct SfntGposDeferredAction {
    uint32_t glyph_index;
    uint16_t lookup_index;
    uint16_t lookup_type;
    uint16_t nesting_depth;
} SfntGposDeferredAction;

typedef struct SfntGposDeferredActions {
    SfntGposDeferredAction *items;
    uint32_t count;
    uint32_t capacity;
    uint16_t nesting_depth;
} SfntGposDeferredActions;

typedef struct SfntGposPointCache SfntGposPointCache;

typedef struct SfntGposPlan {
    const SfntDirectory *directory;
    const double *axis_coordinates;
    uint16_t axis_count;
    uint16_t device_ppem;
    double device_delta_scale;
    SfntGposPointCache *point_cache;
    const unsigned char *bytes;
    uint32_t length;
    SfntGdef gdef;
    SfntHvar *variation_store;
    uint32_t lookup_list_offset;
    uint32_t feature_substitution_offset;
    uint32_t feature_list_offset;
    uint32_t langsys_offset;
    uint32_t feature_start;
    uint32_t feature_end;
    const FontEngineFeature *feature_overrides;
    uint32_t feature_override_count;
    const FontEngineFeature *default_feature_overrides;
    uint32_t default_feature_override_count;
    int kerning_default_enabled;
    int kerning_range_active;
    uint32_t feature_tag;
    uint16_t lookup_count;
    uint16_t feature_lookup_count;
    uint16_t *lookup_indices;
    uint16_t vertical_lookup_count;
    uint16_t *vertical_lookup_indices;
    uint16_t mark_lookup_count;
    uint16_t *mark_lookup_indices;
    uint16_t mark_to_mark_lookup_count;
    uint16_t *mark_to_mark_lookup_indices;
    uint16_t cursive_lookup_count;
    uint16_t *cursive_lookup_indices;
    uint16_t active;
    uint16_t indic_active;
    uint16_t ordered_active;
    uint16_t required_active;
    uint16_t vertical_active;
    uint16_t mark_active;
    uint16_t mark_to_mark_active;
    uint16_t cursive_active;
    uint16_t glyph_filtering_active;
    uint16_t vertical_glyph_filtering_active;
    uint16_t contextual_active;
    uint16_t vertical_contextual_active;
    uint16_t single_position_active;
    uint16_t vertical_single_position_active;
    uint16_t pair_skip_second_active;
    uint16_t vertical_pair_skip_second_active;
} SfntGposPlan;

FontEngineStatus fe_sfnt_gpos_plan_init(const SfntDirectory *directory, const double *axis_coordinates,
                                            uint16_t axis_count, uint32_t script_tag, uint32_t language_tag,
                                            SfntGposPlan *out_plan);
FontEngineStatus fe_sfnt_gpos_append_feature_lookups(
    const unsigned char *bytes, uint32_t length, uint32_t feature_list, uint32_t lookup_count,
    uint32_t substitution, uint16_t feature_index, uint32_t wanted_tag, uint16_t **indices,
    uint16_t *index_count, uint16_t *index_capacity);
int fe_sfnt_gpos_feature_enabled(const SfntGposPlan *plan, uint32_t cluster);
int fe_sfnt_gpos_default_feature_enabled(const SfntGposPlan *plan, uint32_t tag, uint32_t cluster);
int fe_sfnt_gpos_kerning_enabled(const SfntGposPlan *plan, int vertical, uint32_t cluster);
void fe_sfnt_gpos_set_feature_overrides(SfntGposPlan *plan, const FontEngineFeature *features,
                                         uint32_t count, int vertical, int default_kerning);
FontEngineStatus fe_sfnt_gpos_feature_plan_init(const SfntGposPlan *base,
                                                    const FontEngineFeature *feature,
                                                    SfntGposPlan *out_plan);
void fe_sfnt_gpos_feature_plan_dispose(SfntGposPlan *plan);
void fe_sfnt_gpos_plan_dispose(SfntGposPlan *plan);
FontEngineStatus fe_sfnt_gpos_pair_adjustment(const SfntGposPlan *plan, uint32_t first_glyph,
                                                  uint32_t second_glyph,
                                                  SfntGposAdjustment *out_adjustment);
FontEngineStatus fe_sfnt_gpos_pair_lookup_adjustment(const SfntGposPlan *plan, uint16_t lookup_index,
                                                         uint32_t first_glyph, uint32_t second_glyph,
                                                         SfntGposAdjustment *out_adjustment);
FontEngineStatus fe_sfnt_gpos_pair_lookup_adjustment_next(const SfntGposPlan *plan, uint16_t lookup_index,
                                                              uint32_t first_glyph, uint32_t second_glyph,
                                                              SfntGposAdjustment *out_adjustment,
                                                              int *out_consume_second);
FontEngineStatus fe_sfnt_gpos_pair_check_consumption(const SfntGposPlan *plan, const uint16_t *indices,
                                                          uint16_t count, uint16_t *out_active);
FontEngineStatus fe_sfnt_gpos_pair_run_adjustments(const SfntGposPlan *plan,
                                                       const FontEngineGlyph *glyphs, uint32_t glyph_count,
                                                       int vertical,
                                                       SfntGposGlyphAdjustment *out_adjustments);
FontEngineStatus fe_sfnt_gpos_context_run_adjustments(const SfntGposPlan *plan,
                                                          const FontEngineGlyph *glyphs,
                                                          uint32_t glyph_count, int vertical,
                                                          SfntGposGlyphAdjustment *out_adjustments,
                                                          SfntGposDeferredActions *out_deferred_actions);
FontEngineStatus fe_sfnt_gpos_validate_glyph_classes(const SfntGposPlan *plan);
FontEngineStatus fe_sfnt_gpos_glyph_class(const SfntGposPlan *plan, uint32_t glyph_id,
                                              uint16_t *out_class);
FontEngineStatus fe_sfnt_gpos_mark_attachment_class(const SfntGposPlan *plan, uint32_t glyph_id,
                                                        uint16_t *out_class);
FontEngineStatus fe_sfnt_gpos_mark_filtering_set_contains(const SfntGposPlan *plan, uint16_t set_index,
                                                              uint32_t glyph_id, int *out_contains);
void fe_sfnt_gpos_deferred_actions_dispose(SfntGposDeferredActions *actions);
FontEngineStatus fe_sfnt_gpos_vertical_pair_adjustment(const SfntGposPlan *plan, uint32_t first_glyph,
                                                           uint32_t second_glyph,
                                                           SfntGposAdjustment *out_adjustment);
FontEngineStatus fe_sfnt_gpos_single_lookup_adjustment(const SfntGposPlan *plan, uint16_t lookup_index,
                                                           uint32_t glyph,
                                                           SfntGposAdjustment *out_adjustment,
                                                           uint16_t *out_flags);
FontEngineStatus fe_sfnt_gpos_single_run_adjustments(const SfntGposPlan *plan, uint16_t lookup_index,
                                                         const FontEngineGlyph *glyphs,
                                                         uint32_t glyph_count,
                                                         SfntGposGlyphAdjustment *out_adjustments);
FontEngineStatus fe_sfnt_gpos_mark_to_base(const SfntGposPlan *plan, uint32_t base_glyph,
                                               uint32_t mark_glyph, double *out_x, double *out_y);
FontEngineStatus fe_sfnt_gpos_mark_to_mark(const SfntGposPlan *plan, uint32_t first_mark_glyph,
                                               uint32_t second_mark_glyph, double *out_x, double *out_y);
FontEngineStatus fe_sfnt_gpos_mark_to_ligature(const SfntGposPlan *plan, uint32_t ligature_glyph,
                                                   uint32_t mark_glyph, uint32_t component_index,
                                                   double *out_x, double *out_y);
FontEngineStatus fe_sfnt_gpos_mark_lookup_adjustment(const SfntGposPlan *plan, uint16_t lookup_index,
                                                         uint16_t expected_type, uint32_t base_glyph,
                                                         uint32_t mark_glyph, uint32_t component_index,
                                                         double *out_x, double *out_y, uint16_t *out_flags,
                                                         uint16_t *out_mark_filtering_set, int *out_found);
FontEngineStatus fe_sfnt_gpos_cursive_adjustment(const SfntGposPlan *plan, uint16_t lookup_index,
                                                     uint32_t first_glyph, uint32_t second_glyph,
                                                     double *out_x, double *out_y, uint16_t *out_flags);

#endif
