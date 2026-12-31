#include "fontengine/core/FontEngineShapeSfnt.h"
#include "fontengine/core/FontEngineShapeArabic.h"
#include "fontengine/core/FontEngineShapeIndic.h"
#include "fontengine/core/FontEngineShapeGpos.h"
#include "fontengine/core/FontEngineShapeGposMarks.h"
#include "fontengine/core/FontEngineShapeGsubState.h"
#include "fontengine/core/FontEngineUnicodeMark.h"
#include "fontengine/core/FontEngineUnicodeJoining.h"
#include "fontengine/reader/SfntGsub.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include "fontengine/reader/SfntOutline.h"
#include <stdlib.h>
#include <string.h>
static int is_variation_selector(uint32_t codepoint)
{
    return (codepoint >= 0xfe00u && codepoint <= 0xfe0fu) || (codepoint >= 0xe0100u && codepoint <= 0xe01efu);
}
static int is_join_control(uint32_t codepoint)
{
    return codepoint == 0x200cu || codepoint == 0x200du;
}
FontEngineStatus font_engine_shape_sfnt_once(
    const FontEngineFont *font, const uint32_t *text, uint32_t text_length,
    FontEngineTextDirection direction, int liga_enabled, int kerning_enabled, int vertical_kerning_enabled,
    int small_caps_enabled, const SfntGsubPlan *gsub_plan, FontEngineStatus gsub_plan_status,
    const SfntGposPlan *gpos_plan, FontEngineStatus gpos_plan_status,
    const FontEngineFeature *features, uint32_t feature_count, FontEngineGlyphRun *in_out_run)
{
    const FontEngineReaderAbi *reader;
    struct ShapeInputGlyph { uint32_t id, start, length; double advance; } original[64];
    int compare_original, has_join_controls, unchanged_glyphs;
    uint32_t original_count;
    SfntGsubPlan overridden_plan;
    SfntGposPlan overridden_gpos;
    FontEngineGlyph *glyph_storage;
    FontEngineGlyph *temporary_glyphs;
    FontEngineGlyph *caller_glyphs;
    FontEngineShapeGsubState gsub_state;
    FontEngineStatus status;
    uint32_t index, output_count, pre_liga_count, pre_small_caps_count, feature_index;
    uint32_t glyph_capacity;
    int default_features_applied, has_marks, has_spacing_marks, position_marks, vertical, arabic_script,
        indic;
    int vert_override, vrt2_override;
    double scale, flow_sign;
    uint32_t vertical_feature_tag;
    if (feature_count != 0u) {
        overridden_plan = *gsub_plan;
        overridden_plan.feature_overrides = features;
        overridden_plan.feature_override_count = feature_count;
        gsub_plan = &overridden_plan;
        overridden_gpos = *gpos_plan;
        fe_sfnt_gpos_set_feature_overrides(&overridden_gpos, features, feature_count,
                                            direction == FONT_ENGINE_DIRECTION_TTB ||
                                                direction == FONT_ENGINE_DIRECTION_BTT,
                                            (font->flags & FONT_ENGINE_FONT_KERNING) != 0u);
        gpos_plan = &overridden_gpos;
    }
    temporary_glyphs = 0;
    memset(&gsub_state, 0, sizeof(gsub_state));
    default_features_applied = 0;
    has_marks = 0;
    has_spacing_marks = 0;
    has_join_controls = 0;
    compare_original = direction == FONT_ENGINE_DIRECTION_LTR &&
                       gsub_plan->script_tag == 0x6c61746eu && feature_count == 0u &&
                       !small_caps_enabled && text_length <= 64u;
    vertical = direction == FONT_ENGINE_DIRECTION_TTB || direction == FONT_ENGINE_DIRECTION_BTT;
    flow_sign = direction == FONT_ENGINE_DIRECTION_TTB ? -1.0 : 1.0;
    vert_override = -1;
    vrt2_override = -1;
    vertical_feature_tag = 0u;
    arabic_script = gsub_plan->script_tag == 0x61726162u || gsub_plan->script_tag == 0x73797263u;
    indic = font_engine_shape_is_indic_script(gsub_plan->script_tag);
    for (feature_index = 0u; feature_index < feature_count; ++feature_index) {
        if (features[feature_index].start != 0u || features[feature_index].end != 0u)
            continue;
        if (features[feature_index].tag == 0x76657274u)
            vert_override = features[feature_index].value != 0u;
        else if (features[feature_index].tag == 0x76727432u)
            vrt2_override = features[feature_index].value != 0u;
    }
    for (index = 0u; index < text_length; ++index) {
        const int mark_class =
            is_variation_selector(text[index]) ? 0 : font_engine_unicode_mark_class(text[index]);
        if (is_join_control(text[index]))
            has_join_controls = 1;
        if (mark_class == 1)
            has_marks = 1;
        else if (mark_class == 2)
            has_spacing_marks = 1;
    }
    caller_glyphs = in_out_run->glyphs;
    if (has_marks != 0 && gpos_plan_status != FONT_ENGINE_OK)
        return gpos_plan_status;
    position_marks = gpos_plan_status == FONT_ENGINE_OK && gpos_plan != 0 &&
                     (gpos_plan->mark_active != 0u || gpos_plan->mark_to_mark_active != 0u) &&
                     (has_marks != 0 || has_spacing_marks != 0);
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    if (reader == 0 || reader->glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (vertical && reader->sfnt_vertical_advance == 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (font->face_info.units_per_em <= 0.0 || font->em_size <= 0.0)
        return FONT_ENGINE_INVALID_FONT;
    scale = font->em_size / font->face_info.units_per_em;
    output_count = 0u;
    glyph_storage = caller_glyphs;
    glyph_capacity = in_out_run->glyph_capacity;
    if (glyph_capacity < text_length)
        glyph_capacity = text_length;
    if (in_out_run->glyph_capacity < text_length) {
        if ((size_t)glyph_capacity > ((size_t)-1) / sizeof(*glyph_storage))
            return FONT_ENGINE_OUT_OF_MEMORY;
        temporary_glyphs = (FontEngineGlyph *)malloc((size_t)glyph_capacity * sizeof(*glyph_storage));
        if (temporary_glyphs == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        glyph_storage = temporary_glyphs;
    }
    for (index = 0u; index < text_length; ++index) {
        uint32_t input_index = index;
        uint32_t codepoint = text[input_index];
        uint32_t glyph_id = 0u, consumed = 1u;
        double advance = 0.0;
        FontEngineGlyph *glyph;
        if (is_variation_selector(codepoint)) {
            uint32_t variation_glyph;
            if (output_count == 0u || glyph_storage[output_count - 1u].cluster_start +
                                              glyph_storage[output_count - 1u].cluster_length !=
                                          input_index) {
                status = FONT_ENGINE_INVALID_ARGUMENT;
                goto shape_failure;
            }
            glyph = &glyph_storage[output_count - 1u];
            status = font_engine_sfnt_view_glyph_for_variation(
                font->sfnt_view, text[glyph->cluster_start], codepoint, &variation_glyph, &advance);
            if (status == FONT_ENGINE_OK) {
                glyph->glyph_id = variation_glyph;
                glyph->advance_x =
                    advance * scale + (text[glyph->cluster_start] == 0x0020u ? font->word_spacing : 0.0);
            } else if (status != FONT_ENGINE_NOT_FOUND) {
                goto shape_failure;
            }
            ++glyph->cluster_length;
            continue;
        }
        if (arabic_script && is_join_control(codepoint))
            continue;
        glyph = &glyph_storage[output_count];
        status = font_engine_shape_sfnt_glyph_for_text(font, reader, text + index, text_length - index,
                                                         &consumed, &glyph_id, &advance);
        if (status == FONT_ENGINE_NOT_FOUND &&
            indic && is_join_control(codepoint))
            status = reader->glyph(font->sfnt_view, 0x0020u, &glyph_id, &advance);
        if (status == FONT_ENGINE_NOT_FOUND) {
            glyph_id = 0u;
            status = font_engine_sfnt_view_notdef_advance(font->sfnt_view, &advance);
        }
        if (status != FONT_ENGINE_OK)
            goto shape_failure;
        glyph->glyph_id = glyph_id;
        glyph->face_identity = font->face_identity;
        glyph->cluster_start = input_index;
        glyph->cluster_length = consumed;
        glyph->advance_x = advance * scale + (codepoint == 0x0020u ? font->word_spacing : 0.0);
        glyph->advance_y = 0.0;
        glyph->offset_x = 0.0;
        glyph->offset_y = 0.0;
        if (compare_original) {
            original[output_count].id = glyph_id;
            original[output_count].start = input_index;
            original[output_count].length = consumed;
            original[output_count].advance = glyph->advance_x;
        }
        ++output_count;
        index += consumed - 1u;
    }
    original_count = output_count;
    status = font_engine_shape_gsub_state_init(&gsub_state, glyph_capacity, output_count, position_marks);
    if (status != FONT_ENGINE_OK)
        goto shape_failure;
    status = font_engine_shape_gsub_state_apply_required(
        &gsub_state, gsub_plan, direction, arabic_script, &liga_enabled, &small_caps_enabled, glyph_storage,
        &output_count, glyph_capacity, &default_features_applied);
    if (status != FONT_ENGINE_OK)
        goto shape_failure;
    if (arabic_script && direction == FONT_ENGINE_DIRECTION_RTL) {
        if (gsub_plan_status != FONT_ENGINE_OK && gsub_plan->bytes != 0) {
            status = gsub_plan_status;
            goto shape_failure;
        }
        if (gsub_plan->ccmp_active != 0u) {
            status = font_engine_shape_gsub_state_apply_feature(
                &gsub_state, gsub_plan, 0x63636d70u, glyph_storage, &output_count, glyph_capacity);
            if (status != FONT_ENGINE_OK)
                goto shape_failure;
            default_features_applied = 1;
        }
        if (gsub_plan->locl_active != 0u) {
            status = font_engine_shape_gsub_state_apply_feature(
                &gsub_state, gsub_plan, 0x6c6f636cu, glyph_storage, &output_count, glyph_capacity);
            if (status != FONT_ENGINE_OK)
                goto shape_failure;
            default_features_applied = 1;
        }
        status = font_engine_shape_gsub_state_apply_arabic_forms(
            &gsub_state, gsub_plan, text, text_length, glyph_storage, &output_count, glyph_capacity);
        if (status != FONT_ENGINE_OK)
            goto shape_failure;
        if (gsub_plan->isol_active != 0u || gsub_plan->init_active != 0u || gsub_plan->medi_active != 0u ||
            gsub_plan->fina_active != 0u || gsub_plan->fin2_active != 0u ||
            gsub_plan->fin3_active != 0u || gsub_plan->med2_active != 0u)
            default_features_applied = 1;
        if (gsub_plan->rlig_active != 0u) {
            status = font_engine_shape_gsub_state_apply_feature(
                &gsub_state, gsub_plan, 0x726c6967u, glyph_storage, &output_count, glyph_capacity);
            if (status != FONT_ENGINE_OK)
                goto shape_failure;
            default_features_applied = 1;
        }
        if (gsub_plan->calt_active != 0u) {
            status = font_engine_shape_gsub_state_apply_feature(
                &gsub_state, gsub_plan, 0x63616c74u, glyph_storage, &output_count, glyph_capacity);
            if (status != FONT_ENGINE_OK)
                goto shape_failure;
            default_features_applied = 1;
        }
    }
    if (!(arabic_script && direction == FONT_ENGINE_DIRECTION_RTL) && gsub_plan->ccmp_active != 0u) {
        default_features_applied = 1;
        status = font_engine_shape_gsub_state_apply_feature(&gsub_state, gsub_plan, 0x63636d70u,
                                                                glyph_storage, &output_count, glyph_capacity);
        if (status != FONT_ENGINE_OK)
            goto shape_failure;
    }
    if (!(arabic_script && direction == FONT_ENGINE_DIRECTION_RTL) && gsub_plan->locl_active != 0u) {
        default_features_applied = 1;
        status = font_engine_shape_gsub_state_apply_feature(&gsub_state, gsub_plan, 0x6c6f636cu,
                                                                glyph_storage, &output_count, glyph_capacity);
        if (status != FONT_ENGINE_OK)
            goto shape_failure;
    }
    if (indic && direction == FONT_ENGINE_DIRECTION_LTR) {
        status = font_engine_shape_indic(gsub_plan, text, text_length, glyph_storage, &output_count,
                                             glyph_capacity);
        if (status != FONT_ENGINE_OK)
            goto shape_failure;
        default_features_applied = 1;
    }
    if (!(arabic_script && direction == FONT_ENGINE_DIRECTION_RTL) && gsub_plan->rlig_active != 0u) {
        default_features_applied = 1;
        status = font_engine_shape_gsub_state_apply_feature(&gsub_state, gsub_plan, 0x726c6967u,
                                                                glyph_storage, &output_count, glyph_capacity);
        if (status != FONT_ENGINE_OK)
            goto shape_failure;
    }
    if (vertical) {
        if (vrt2_override == 1)
            vertical_feature_tag = 0x76727432u;
        else if (vert_override == 1)
            vertical_feature_tag = 0x76657274u;
        else if (vrt2_override == 0) {
            if (vert_override == 1 || (vert_override < 0 && gsub_plan->vert_active != 0u))
                vertical_feature_tag = 0x76657274u;
        } else if (vert_override == 0) {
            if (gsub_plan->vrt2_active != 0u)
                vertical_feature_tag = 0x76727432u;
        } else if (gsub_plan->vrt2_active != 0u)
            vertical_feature_tag = 0x76727432u;
        else if (gsub_plan->vert_active != 0u)
            vertical_feature_tag = 0x76657274u;
        if (vertical_feature_tag != 0u) {
            if (gsub_plan_status != FONT_ENGINE_OK) {
                status = gsub_plan_status;
                goto shape_failure;
            }
            status = font_engine_shape_gsub_state_apply_feature(
                &gsub_state, gsub_plan, vertical_feature_tag, glyph_storage, &output_count, glyph_capacity);
            if (status != FONT_ENGINE_OK)
                goto shape_failure;
            default_features_applied = 1;
        }
    }
    in_out_run->advance_x = 0.0;
    for (index = 0u; index < output_count; ++index) {
        glyph_storage[index].advance_x += index + 1u < output_count ? font->letter_spacing : 0.0;
        in_out_run->advance_x += glyph_storage[index].advance_x;
    }
    pre_small_caps_count = output_count;
    status = font_engine_shape_gsub_state_apply_caps(&gsub_state, gsub_plan, small_caps_enabled, text,
                                                         text_length, glyph_storage, &output_count,
                                                         glyph_capacity);
    if (status != FONT_ENGINE_OK)
        goto shape_failure;
    if (output_count != pre_small_caps_count) {
        status = FONT_ENGINE_INVALID_FONT;
        goto shape_failure;
    }
    pre_liga_count = output_count;
    if ((direction == FONT_ENGINE_DIRECTION_LTR ||
         (arabic_script && direction == FONT_ENGINE_DIRECTION_RTL)) &&
        liga_enabled != 0) {
        if (gsub_plan_status != FONT_ENGINE_OK) {
            status = gsub_plan_status;
            goto shape_failure;
        }
        if (feature_count != 0u)
            status = font_engine_shape_gsub_state_apply_feature(
                &gsub_state, gsub_plan, 0x6c696761u, glyph_storage, &output_count, glyph_capacity);
        else
            status = font_engine_shape_gsub_state_apply_liga(&gsub_state, gsub_plan, glyph_storage,
                                                                 output_count, &output_count, glyph_capacity);
        if (status != FONT_ENGINE_OK) {
            goto shape_failure;
        }
    }
    status = font_engine_shape_gsub_state_apply_clig(&gsub_state, gsub_plan, font->flags, direction,
                                                         glyph_storage, &output_count, glyph_capacity,
                                                         &default_features_applied);
    if (status != FONT_ENGINE_OK)
        goto shape_failure;
    if (direction == FONT_ENGINE_DIRECTION_LTR && gsub_plan->calt_active != 0u) {
        default_features_applied = 1;
        status = font_engine_shape_gsub_state_apply_feature(&gsub_state, gsub_plan, 0x63616c74u,
                                                                glyph_storage, &output_count, glyph_capacity);
        if (status != FONT_ENGINE_OK)
            goto shape_failure;
    }
    status = font_engine_shape_gsub_state_apply_contextual(&gsub_state, gsub_plan, direction,
                                                               arabic_script, glyph_storage, &output_count,
                                                               glyph_capacity, &default_features_applied);
    if (status != FONT_ENGINE_OK)
        goto shape_failure;
    if (feature_count != 0u) {
        if (gsub_plan_status != FONT_ENGINE_OK) {
            status = gsub_plan_status;
            goto shape_failure;
        }
        status = font_engine_shape_gsub_state_apply_requested(
            &gsub_state, gsub_plan, features, feature_count, direction, arabic_script, glyph_storage,
            &output_count, glyph_capacity);
        if (status != FONT_ENGINE_OK)
            goto shape_failure;
    }
    if (!arabic_script && !indic && has_join_controls) {
        uint32_t count = font_engine_shape_gsub_remove_join_controls(&gsub_state, text, text_length,
                                                                         glyph_storage, output_count);
        if (count != output_count)
            default_features_applied = 1;
        output_count = count;
    }
    /* Substitution lookups can be active without changing this run. Preserve
       the already resolved advances when the resulting glyphs and clusters agree. */
    unchanged_glyphs = compare_original && !has_marks && !has_spacing_marks &&
                       original_count == text_length && output_count == original_count;
    if (unchanged_glyphs) {
        for (index = 0u; index < output_count; ++index) {
            if (glyph_storage[index].glyph_id != original[index].id ||
                glyph_storage[index].cluster_start != original[index].start ||
                glyph_storage[index].cluster_length != original[index].length) {
                unchanged_glyphs = 0;
                break;
            }
        }
    }
    if (unchanged_glyphs) {
        in_out_run->advance_x = 0.0;
        for (index = 0u; index < output_count; ++index) {
            glyph_storage[index].advance_x = original[index].advance +
                (index + 1u < output_count ? font->letter_spacing : 0.0);
            in_out_run->advance_x += glyph_storage[index].advance_x;
        }
    }
    if (!unchanged_glyphs && (vertical || default_features_applied != 0 || has_marks != 0 || has_spacing_marks != 0 ||
        small_caps_enabled != 0 || output_count != pre_liga_count || feature_count != 0u ||
        ((direction == FONT_ENGINE_DIRECTION_LTR ||
          (arabic_script && direction == FONT_ENGINE_DIRECTION_RTL)) &&
         liga_enabled != 0 && gsub_plan->active != 0u))) {
        status = font_engine_shape_sfnt_recalculate_advances(font, reader, text, text_length,
                                                                 glyph_storage, output_count, vertical, indic,
                                                                 gpos_plan, flow_sign, scale, in_out_run);
        if (status != FONT_ENGINE_OK)
            goto shape_failure;
    }
    status = font_engine_shape_sfnt_position(
        font, gpos_plan, gpos_plan_status, glyph_storage, output_count, text, text_length,
        gsub_state.component_counts, direction, vertical, indic, arabic_script, position_marks,
        kerning_enabled, vertical_kerning_enabled, scale, gsub_plan, features, feature_count, in_out_run);
    if (status != FONT_ENGINE_OK)
        goto shape_failure;
    if (indic) {
        status =
            font_engine_indic_finish(font->sfnt_view, text, text_length, glyph_storage, output_count);
        if (status != FONT_ENGINE_OK)
            goto shape_failure;
    }
    status = font_engine_shape_sfnt_finish_direction(font, reader, text, text_length, gsub_plan->script_tag,
                                                         direction, glyph_storage, &output_count, glyph_capacity);
    if (status != FONT_ENGINE_OK)
        goto shape_failure;
    if (output_count > in_out_run->glyph_capacity) {
        in_out_run->glyph_count = output_count;
        in_out_run->advance_x = 0.0;
        in_out_run->advance_y = 0.0;
        font_engine_shape_gsub_state_dispose(&gsub_state);
        free(temporary_glyphs);
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    if (temporary_glyphs != 0)
        memcpy(caller_glyphs, temporary_glyphs, (size_t)output_count * sizeof(*glyph_storage));
    font_engine_shape_gsub_state_dispose(&gsub_state);
    free(temporary_glyphs);
    in_out_run->glyph_count = output_count;
    return FONT_ENGINE_OK;
shape_failure:
    in_out_run->glyph_count = status == FONT_ENGINE_BUFFER_TOO_SMALL ? output_count : 0u;
    in_out_run->advance_x = 0.0;
    font_engine_shape_gsub_state_dispose(&gsub_state);
    free(temporary_glyphs);
    return status;
}
