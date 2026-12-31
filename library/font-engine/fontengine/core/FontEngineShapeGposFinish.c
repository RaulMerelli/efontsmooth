#include "fontengine/core/FontEngineShapeGpos.h"
#include "fontengine/core/FontEngineShapeGposMarks.h"

FontEngineStatus font_engine_shape_gpos_finish(
    const SfntGposPlan *plan, FontEngineGlyph *glyphs, uint32_t count, const uint32_t *text,
    uint32_t text_length, const uint32_t *components, FontEngineTextDirection direction,
    int position_marks, int indic, int ordered_marks, int vertical, double scale, FontEngineGlyphRun *run,
    const FontEngineFeature *features, uint32_t feature_count, FontEngineStatus plan_status)
{
    FontEngineStatus status = FONT_ENGINE_OK;
    if (feature_count != 0u) {
        if (plan_status != FONT_ENGINE_OK)
            return plan_status;
        status =
            font_engine_shape_gpos_apply_requested(plan, features, feature_count, glyphs, count, text,
                                                       text_length, components, direction, scale, run);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    if (plan->cursive_active != 0u && plan->required_active == 0u)
        status = font_engine_shape_gpos_apply_cursive_run_adjustments(plan, glyphs, count, text,
                                                                          text_length, direction, scale, run);
    if (status == FONT_ENGINE_OK && position_marks && ordered_marks && !plan->ordered_active)
        status =
            font_engine_shape_gpos_apply_mark_features(plan, glyphs, count, text, text_length, components,
                                                           direction, scale, run, features, feature_count);
    else if (status == FONT_ENGINE_OK && position_marks && !indic && !plan->ordered_active)
        status = font_engine_shape_gpos_apply_marks(plan, glyphs, count, text, text_length, components,
                                                        vertical, direction == FONT_ENGINE_DIRECTION_RTL,
                                                        scale);
    return status;
}

FontEngineStatus
font_engine_shape_gpos_apply_requested(const SfntGposPlan *base, const FontEngineFeature *features,
                                           uint32_t feature_count, FontEngineGlyph *glyphs,
                                           uint32_t glyph_count, const uint32_t *text, uint32_t text_length,
                                           const uint32_t *components, FontEngineTextDirection direction,
                                           double scale, FontEngineGlyphRun *run)
{
    uint32_t index;
    for (index = 0u; index < feature_count; ++index) {
        SfntGposPlan feature_plan;
        FontEngineStatus status;
        uint32_t tag = features[index].tag;
        uint32_t previous;
        /* These are already included in the standard positioning plan. */
        if (tag == 0x6b65726eu || tag == 0x766b726eu || tag == 0x6d61726bu || tag == 0x6d6b6d6bu ||
            tag == 0x63757273u)
            continue;
        for (previous = 0u; previous < index; ++previous)
            if (features[previous].tag == tag)
                break;
        if (previous != index)
            continue;
        status = fe_sfnt_gpos_feature_plan_init(base, &features[index], &feature_plan);
        if (status != FONT_ENGINE_OK)
            return status;
        feature_plan.feature_overrides = features;
        feature_plan.feature_override_count = feature_count;
        feature_plan.feature_end = 0u;
        if (feature_plan.feature_lookup_count != 0u)
            status = font_engine_shape_gpos_apply_context_run_adjustments(
                &feature_plan, glyphs, glyph_count, text, text_length, components, direction, scale, run);
        fe_sfnt_gpos_feature_plan_dispose(&feature_plan);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}
