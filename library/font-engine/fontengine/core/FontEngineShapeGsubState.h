#ifndef FONT_ENGINE_SHAPE_GSUB_STATE_H
#define FONT_ENGINE_SHAPE_GSUB_STATE_H

#include "fontengine/reader/SfntGsub.h"
#include "fontengine/core/FontEngineShapeArabic.h"

typedef struct FontEngineShapeGsubState {
    FontEngineGlyph *glyph_snapshot;
    uint32_t *component_counts;
    uint32_t *component_snapshot;
    uint32_t capacity;
    uint32_t previous_count;
    uint32_t active;
} FontEngineShapeGsubState;

FontEngineStatus font_engine_shape_gsub_state_apply_required(
    FontEngineShapeGsubState *state, const SfntGsubPlan *plan, FontEngineTextDirection direction,
    int arabic, int *liga, int *small_caps, FontEngineGlyph *glyphs, uint32_t *count, uint32_t capacity,
    int *out_applied);

FontEngineStatus font_engine_shape_gsub_state_init(FontEngineShapeGsubState *state,
                                                          uint32_t capacity, uint32_t glyph_count,
                                                          int active);
void font_engine_shape_gsub_state_dispose(FontEngineShapeGsubState *state);
uint32_t font_engine_shape_gsub_remove_join_controls(FontEngineShapeGsubState *state,
                                                         const uint32_t *text, uint32_t text_length,
                                                         FontEngineGlyph *glyphs, uint32_t count);
FontEngineStatus font_engine_shape_gsub_state_apply_caps(FontEngineShapeGsubState *state,
                                                                const SfntGsubPlan *plan, int enabled,
                                                                const uint32_t *text, uint32_t text_length,
                                                                FontEngineGlyph *glyphs, uint32_t *count,
                                                                uint32_t capacity);
FontEngineStatus font_engine_shape_gsub_state_apply_contextual(
    FontEngineShapeGsubState *state, const SfntGsubPlan *plan, FontEngineTextDirection direction,
    int arabic, FontEngineGlyph *glyphs, uint32_t *count, uint32_t capacity, int *out_applied);
FontEngineStatus font_engine_shape_gsub_state_apply_clig(FontEngineShapeGsubState *state,
                                                                const SfntGsubPlan *plan,
                                                                uint32_t font_flags,
                                                                FontEngineTextDirection direction,
                                                                FontEngineGlyph *glyphs, uint32_t *count,
                                                                uint32_t capacity, int *out_applied);
FontEngineStatus font_engine_shape_gsub_state_apply_requested(
    FontEngineShapeGsubState *state, const SfntGsubPlan *plan, const FontEngineFeature *features,
    uint32_t feature_count, FontEngineTextDirection direction, int arabic, FontEngineGlyph *glyphs,
    uint32_t *count, uint32_t capacity);
FontEngineStatus font_engine_shape_gsub_state_apply_feature(
    FontEngineShapeGsubState *state, const SfntGsubPlan *plan, uint32_t feature_tag,
    FontEngineGlyph *glyphs, uint32_t *glyph_count, uint32_t glyph_capacity);
FontEngineStatus font_engine_shape_gsub_state_apply_liga(FontEngineShapeGsubState *state,
                                                                const SfntGsubPlan *plan,
                                                                FontEngineGlyph *glyphs,
                                                                uint32_t glyph_count, uint32_t *out_count,
                                                                uint32_t glyph_capacity);
FontEngineStatus font_engine_shape_gsub_state_apply_arabic_forms(
    FontEngineShapeGsubState *state, const SfntGsubPlan *plan, const uint32_t *text,
    uint32_t text_length, FontEngineGlyph *glyphs, uint32_t *glyph_count, uint32_t glyph_capacity);
FontEngineStatus font_engine_shape_gsub_state_apply_small_caps(FontEngineShapeGsubState *state,
                                                                      const SfntGsubPlan *plan,
                                                                      FontEngineGlyph *glyphs,
                                                                      uint32_t glyph_count,
                                                                      uint32_t *out_count);

#endif
