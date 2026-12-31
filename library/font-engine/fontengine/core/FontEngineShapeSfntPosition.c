#include "fontengine/core/FontEngineShapeSfnt.h"
#include "fontengine/core/FontEngineShapeGpos.h"
#include "fontengine/core/FontEngineUnicodeMark.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"

FontEngineStatus font_engine_shape_sfnt_position(
    const FontEngineFont *font, const SfntGposPlan *gpos_plan, FontEngineStatus gpos_plan_status,
    FontEngineGlyph *glyph_storage, uint32_t output_count, const uint32_t *text, uint32_t text_length,
    const uint32_t *components, FontEngineTextDirection direction, int vertical, int indic, int arabic_script,
    int position_marks, int kerning_enabled, int vertical_kerning_enabled, double scale,
    const SfntGsubPlan *gsub_plan, const FontEngineFeature *features, uint32_t feature_count,
    FontEngineGlyphRun *in_out_run)
{
    FontEngineStatus status;
    uint32_t index;
    if (kerning_enabled != 0 || (vertical != 0 && vertical_kerning_enabled != 0) || indic ||
        gpos_plan->required_active != 0u || (vertical == 0 && gpos_plan->ordered_active)) {
        if (gpos_plan_status != FONT_ENGINE_OK) {
            in_out_run->advance_x = 0.0;
            return gpos_plan_status;
        }
        if ((vertical != 0 && (vertical_kerning_enabled != 0 || gpos_plan->required_active != 0u) &&
             gpos_plan->vertical_contextual_active != 0u) ||
            (vertical == 0 && gpos_plan->contextual_active != 0u)) {
            status = font_engine_shape_gpos_apply_context_run_adjustments(
                gpos_plan, glyph_storage, output_count, text, text_length, components,
                direction, scale, in_out_run);
            if (status != FONT_ENGINE_OK) {
                in_out_run->glyph_count = 0u;
                in_out_run->advance_x = 0.0;
                in_out_run->advance_y = 0.0;
                return status;
            }
        }
        if (!gpos_plan->ordered_active && !gpos_plan->kerning_range_active &&
            ((vertical != 0 && vertical_kerning_enabled != 0 &&
              (gpos_plan->vertical_glyph_filtering_active != 0u ||
               gpos_plan->vertical_contextual_active != 0u ||
               gpos_plan->vertical_pair_skip_second_active != 0u ||
               gpos_plan->vertical_single_position_active != 0u)) ||
             (vertical == 0 && gpos_plan->glyph_filtering_active != 0u) ||
             (vertical == 0 && gpos_plan->contextual_active != 0u) ||
             (vertical == 0 && gpos_plan->pair_skip_second_active != 0u) ||
             (vertical == 0 && gpos_plan->single_position_active != 0u))) {
            status = font_engine_shape_gpos_apply_pair_run_adjustments(
                gpos_plan, glyph_storage, output_count, vertical, scale, in_out_run);
            if (status != FONT_ENGINE_OK) {
                in_out_run->glyph_count = 0u;
                in_out_run->advance_x = 0.0;
                in_out_run->advance_y = 0.0;
                return status;
            }
        } else if (!gpos_plan->ordered_active && !gpos_plan->kerning_range_active) {
            for (index = 1u; index < output_count; ++index) {
                int32_t adjustment;
                FontEngineGlyph *previous = &glyph_storage[index - 1u];
                FontEngineGlyph *current = &glyph_storage[index];
                if (font_engine_unicode_mark_class(text[previous->cluster_start]) != 0 ||
                    font_engine_unicode_mark_class(text[current->cluster_start]) != 0)
                    continue;
                if (vertical != 0) {
                    if (vertical_kerning_enabled != 0 && gpos_plan->vertical_active != 0u) {
                        SfntGposAdjustment pair_adjustment;
                        status = fe_sfnt_gpos_vertical_pair_adjustment(gpos_plan, previous->glyph_id,
                                                                        current->glyph_id, &pair_adjustment);
                        if (status == FONT_ENGINE_OK) {
                            previous->offset_x += (double)pair_adjustment.x_placement[0] * scale;
                            previous->offset_y += (double)pair_adjustment.y_placement[0] * scale;
                            previous->advance_x += (double)pair_adjustment.x_advance[0] * scale;
                            previous->advance_y += (double)pair_adjustment.y_advance[0] * scale;
                            current->offset_x += (double)pair_adjustment.x_placement[1] * scale;
                            current->offset_y += (double)pair_adjustment.y_placement[1] * scale;
                            current->advance_x += (double)pair_adjustment.x_advance[1] * scale;
                            current->advance_y += (double)pair_adjustment.y_advance[1] * scale;
                            in_out_run->advance_x +=
                                (double)(pair_adjustment.x_advance[0] + pair_adjustment.x_advance[1]) * scale;
                            in_out_run->advance_y +=
                                (double)(pair_adjustment.y_advance[0] + pair_adjustment.y_advance[1]) * scale;
                        }
                    } else {
                        status = FONT_ENGINE_OK;
                    }
                } else if (gpos_plan->active != 0u) {
                    SfntGposAdjustment pair_adjustment;
                    status = fe_sfnt_gpos_pair_adjustment(gpos_plan, previous->glyph_id, current->glyph_id,
                                                           &pair_adjustment);
                    if (status == FONT_ENGINE_OK) {
                        previous->offset_x += (double)pair_adjustment.x_placement[0] * scale;
                        previous->offset_y += (double)pair_adjustment.y_placement[0] * scale;
                        previous->advance_x += (double)pair_adjustment.x_advance[0] * scale;
                        previous->advance_y += (double)pair_adjustment.y_advance[0] * scale;
                        current->offset_x += (double)pair_adjustment.x_placement[1] * scale;
                        current->offset_y += (double)pair_adjustment.y_placement[1] * scale;
                        current->advance_x += (double)pair_adjustment.x_advance[1] * scale;
                        current->advance_y += (double)pair_adjustment.y_advance[1] * scale;
                        in_out_run->advance_x +=
                            (double)(pair_adjustment.x_advance[0] + pair_adjustment.x_advance[1]) * scale;
                        in_out_run->advance_y +=
                            (double)(pair_adjustment.y_advance[0] + pair_adjustment.y_advance[1]) * scale;
                    }
                } else if (direction != FONT_ENGINE_DIRECTION_RTL) {
                    if (!fe_sfnt_gpos_kerning_enabled(gpos_plan, 0, current->cluster_start))
                        continue;
                    status = font_engine_sfnt_view_kern_adjustment(font->sfnt_view, previous->glyph_id,
                                                                       current->glyph_id, &adjustment);
                    if (status == FONT_ENGINE_OK) {
                        previous->advance_x += (double)adjustment * scale;
                        in_out_run->advance_x += (double)adjustment * scale;
                    }
                } else {
                    status = FONT_ENGINE_OK;
                }
                if (status != FONT_ENGINE_OK) {
                    in_out_run->glyph_count = 0u;
                    in_out_run->advance_x = 0.0;
                    return status;
                }
            }
        }
    }
    status = font_engine_shape_gpos_finish(
        gpos_plan, glyph_storage, output_count, text, text_length, components, direction,
        position_marks, indic, arabic_script || gsub_plan->script_tag == 0x68656272u, vertical, scale,
        in_out_run, features, feature_count, gpos_plan_status);
    if (status != FONT_ENGINE_OK)
        return status;
    return FONT_ENGINE_OK;
}
