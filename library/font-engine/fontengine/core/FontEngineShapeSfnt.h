#ifndef FONT_ENGINE_SHAPE_SFNT_H
#define FONT_ENGINE_SHAPE_SFNT_H

#include "fontengine/core/FontEngineInternal.h"

int font_engine_shape_sfnt_supports_feature(uint32_t feature_tag);
FontEngineStatus font_engine_shape_sfnt_finish_direction(
    const FontEngineFont *font, const FontEngineReaderAbi *reader, const uint32_t *text,
    uint32_t text_length, uint32_t script_tag, FontEngineTextDirection direction,
    FontEngineGlyph *glyphs, uint32_t *count, uint32_t capacity);
int font_engine_shape_feature_range_valid(const FontEngineFeature *feature, uint32_t length);
int font_engine_shape_features_overlap(const FontEngineFeature *first,
                                           const FontEngineFeature *second);
uint32_t font_engine_shape_run_features(const FontEngineShapeRequest *parent, uint32_t start,
                                            uint32_t length, FontEngineFeature *features);
void font_engine_shape_run_request(const FontEngineShapeRequest *source, uint32_t script_tag,
                                       unsigned char shaping_rtl, FontEngineShapeRequest *target);
FontEngineStatus font_engine_shape_sfnt_glyph_for_text(
    const FontEngineFont *font, const FontEngineReaderAbi *reader, const uint32_t *text, uint32_t length,
    uint32_t *consumed, uint32_t *glyph, double *advance);
FontEngineStatus font_engine_shape_sfnt_position(
    const FontEngineFont *font, const SfntGposPlan *gpos_plan, FontEngineStatus gpos_plan_status,
    FontEngineGlyph *glyph_storage, uint32_t output_count, const uint32_t *text, uint32_t text_length,
    const uint32_t *components, FontEngineTextDirection direction, int vertical, int indic, int arabic_script,
    int position_marks, int kerning_enabled, int vertical_kerning_enabled, double scale,
    const SfntGsubPlan *gsub_plan, const FontEngineFeature *features, uint32_t feature_count,
    FontEngineGlyphRun *in_out_run);
FontEngineStatus font_engine_shape_sfnt_recalculate_advances(
    const FontEngineFont *font, const FontEngineReaderAbi *reader, const uint32_t *text,
    uint32_t text_length, FontEngineGlyph *glyphs, uint32_t glyph_count, int vertical, int indic,
    const SfntGposPlan *gpos_plan, double flow_sign, double scale, FontEngineGlyphRun *run);
FontEngineStatus font_engine_shape_sfnt_dispatch(
    FontEngineFont *font, const uint32_t *text, uint32_t text_length, FontEngineTextDirection direction,
    int liga_enabled, int kerning_enabled, int vertical_kerning_enabled, int small_caps_enabled,
    uint32_t script_tag, uint32_t language_tag, const FontEngineFeature *features, uint32_t feature_count,
    FontEngineGlyphRun *in_out_run);
FontEngineStatus font_engine_shape_sfnt(
    const FontEngineFont *font, const uint32_t *text, uint32_t text_length,
    FontEngineTextDirection direction, int liga_enabled, int kerning_enabled, int vertical_kerning_enabled,
    int small_caps_enabled, const SfntGsubPlan *gsub_plan, FontEngineStatus gsub_plan_status,
    const SfntGposPlan *gpos_plan, FontEngineStatus gpos_plan_status,
    const FontEngineFeature *features, uint32_t feature_count, FontEngineGlyphRun *in_out_run);

#endif
