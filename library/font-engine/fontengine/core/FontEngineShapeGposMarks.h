#ifndef FONT_ENGINE_SHAPE_GPOS_MARKS_H
#define FONT_ENGINE_SHAPE_GPOS_MARKS_H

#include "fontengine/core/FontEngineInternal.h"

uint32_t *font_engine_shape_gpos_mark_parents_create(uint32_t count);
void font_engine_shape_gpos_mark_parents_resolve(FontEngineGlyph *glyphs, uint32_t count,
                                                     const uint32_t *parents, int vertical);
int font_engine_shape_glyph_is_mark(const SfntGposPlan *plan, const uint32_t *text,
                                        uint32_t text_length, const FontEngineGlyph *glyph);
uint32_t font_engine_ligature_mark_component(const uint32_t *text, uint32_t text_length,
                                                 const FontEngineGlyph *base,
                                                 const FontEngineGlyph *mark, uint32_t components);
void font_engine_shape_gpos_mark_displacement(const FontEngineGlyph *glyphs, uint32_t base,
                                                  uint32_t mark, int reversed, double *x, double *y);

FontEngineStatus font_engine_shape_gpos_apply_marks(const SfntGposPlan *plan,
                                                           FontEngineGlyph *glyphs, uint32_t glyph_count,
                                                           const uint32_t *text, uint32_t text_length,
                                                           const uint32_t *ligature_component_counts,
                                                           int vertical, int reversed, double scale);

FontEngineStatus font_engine_shape_gpos_apply_mark_features(
    const SfntGposPlan *plan, FontEngineGlyph *glyphs, uint32_t count, const uint32_t *text,
    uint32_t text_length, const uint32_t *components, FontEngineTextDirection direction, double scale,
    FontEngineGlyphRun *run, const FontEngineFeature *features, uint32_t feature_count);

#endif
