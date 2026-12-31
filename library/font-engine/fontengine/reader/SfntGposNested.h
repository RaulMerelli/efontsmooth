#ifndef FE_SFNT_GPOS_NESTED_H
#define FE_SFNT_GPOS_NESTED_H

#include "fontengine/reader/SfntGpos.h"

FontEngineStatus fe_sfnt_gpos_coverage_index(const SfntGposPlan *plan, uint32_t coverage,
                                                 uint32_t glyph, uint16_t *out_index);
uint32_t fe_sfnt_gpos_value_record_size(uint16_t format);
FontEngineStatus fe_sfnt_gpos_variation_delta(const SfntGposPlan *plan, uint32_t parent,
                                                  uint16_t offset, double *out_delta);
FontEngineStatus fe_sfnt_gpos_device_delta(const SfntGposPlan *plan, uint32_t parent,
                                               uint16_t offset, double *out_delta);
FontEngineStatus fe_sfnt_gpos_read_anchor(const SfntGposPlan *plan, uint32_t offset, uint32_t glyph_id,
                                              double *out_x, double *out_y);
SfntGposPointCache *fe_sfnt_gpos_point_cache_create(void);
void fe_sfnt_gpos_point_cache_dispose(SfntGposPointCache *cache);
FontEngineStatus fe_sfnt_gpos_read_value_record(const SfntGposPlan *plan, uint32_t subtable,
                                                    uint32_t record, uint16_t format, double values[4]);
FontEngineStatus fe_sfnt_gpos_class_value(const SfntGposPlan *plan, uint32_t class_def, uint32_t glyph,
                                              uint16_t *out_class);
FontEngineStatus fe_sfnt_gpos_apply_position_records(const SfntGposPlan *plan, uint32_t records,
                                                         uint32_t record_count, uint32_t input_count,
                                                         uint32_t start, const FontEngineGlyph *glyphs,
                                                         uint32_t glyph_count,
                                                         SfntGposGlyphAdjustment *adjustments,
                                                         SfntGposDeferredActions *deferred_actions);
FontEngineStatus fe_sfnt_gpos_apply_position_records_mapped(
    const SfntGposPlan *plan, uint32_t records, uint32_t record_count, uint32_t input_count,
    const uint32_t *positions, const FontEngineGlyph *glyphs, uint32_t glyph_count,
    SfntGposGlyphAdjustment *adjustments, SfntGposDeferredActions *deferred_actions);
FontEngineStatus fe_sfnt_gpos_apply_nested_lookup(const SfntGposPlan *plan, uint16_t lookup_index,
                                                      uint32_t first_index, const FontEngineGlyph *glyphs,
                                                      uint32_t glyph_count,
                                                      SfntGposGlyphAdjustment *adjustments,
                                                      SfntGposDeferredActions *deferred_actions);
FontEngineStatus fe_sfnt_gpos_apply_context_format(const SfntGposPlan *plan, uint32_t subtable,
                                                       const FontEngineGlyph *glyphs, uint32_t glyph_count,
                                                       uint32_t start, uint16_t lookup_index,
                                                       SfntGposGlyphAdjustment *adjustments,
                                                       SfntGposDeferredActions *deferred_actions,
                                                       int *out_matched);
FontEngineStatus fe_sfnt_gpos_apply_chain_context_format_one_two(
    const SfntGposPlan *plan, uint32_t subtable, const FontEngineGlyph *glyphs, uint32_t glyph_count,
    uint32_t start, uint16_t lookup_flags, SfntGposGlyphAdjustment *adjustments,
    SfntGposDeferredActions *deferred_actions, int *out_matched);

#endif
