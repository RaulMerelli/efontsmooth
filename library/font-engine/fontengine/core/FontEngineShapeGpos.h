#ifndef FONT_ENGINE_SHAPE_GPOS_H
#define FONT_ENGINE_SHAPE_GPOS_H

#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_shape_gpos_apply_pair_run_adjustments(const SfntGposPlan *plan,
                                                                          FontEngineGlyph *glyphs,
                                                                          uint32_t glyph_count, int vertical,
                                                                          double scale,
                                                                          FontEngineGlyphRun *run);
FontEngineStatus font_engine_shape_gpos_apply_context_run_adjustments(
    const SfntGposPlan *plan, FontEngineGlyph *glyphs, uint32_t glyph_count, const uint32_t *text,
    uint32_t text_length, const uint32_t *ligature_component_counts, FontEngineTextDirection direction,
    double scale, FontEngineGlyphRun *run);
FontEngineStatus font_engine_shape_gpos_apply_cursive_run_adjustments(
    const SfntGposPlan *plan, FontEngineGlyph *glyphs, uint32_t glyph_count, const uint32_t *text,
    uint32_t text_length, FontEngineTextDirection direction, double scale, FontEngineGlyphRun *run);

FontEngineStatus font_engine_shape_gpos_finish(
    const SfntGposPlan *plan, FontEngineGlyph *glyphs, uint32_t count, const uint32_t *text,
    uint32_t text_length, const uint32_t *components, FontEngineTextDirection direction,
    int position_marks, int indic, int ordered_marks, int vertical, double scale, FontEngineGlyphRun *run,
    const FontEngineFeature *features, uint32_t feature_count, FontEngineStatus plan_status);

FontEngineStatus
font_engine_shape_gpos_apply_requested(const SfntGposPlan *base, const FontEngineFeature *features,
                                           uint32_t feature_count, FontEngineGlyph *glyphs,
                                           uint32_t glyph_count, const uint32_t *text, uint32_t text_length,
                                           const uint32_t *components, FontEngineTextDirection direction,
                                           double scale, FontEngineGlyphRun *run);

#endif
