#ifndef FONT_ENGINE_SHAPE_SFNT_INTERNAL_H
#define FONT_ENGINE_SHAPE_SFNT_INTERNAL_H

#include "fontengine/core/FontEngineShapeSfnt.h"

FontEngineStatus font_engine_shape_sfnt_once(
    const FontEngineFont *font, const uint32_t *text, uint32_t text_length,
    FontEngineTextDirection direction, int liga_enabled, int kerning_enabled, int vertical_kerning_enabled,
    int small_caps_enabled, const SfntGsubPlan *gsub_plan, FontEngineStatus gsub_plan_status,
    const SfntGposPlan *gpos_plan, FontEngineStatus gpos_plan_status,
    const FontEngineFeature *features, uint32_t feature_count, FontEngineGlyphRun *in_out_run);

#endif
