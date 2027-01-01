#include "fontengine/core/FontEngineShapeSfnt.h"
#include "fontengine/reader/SfntOutline.h"
#include <string.h>

void font_engine_shape_run_request(const FontEngineShapeRequest *source, uint32_t script_tag,
                                       unsigned char shaping_rtl, FontEngineShapeRequest *target)
{
    memset(target, 0, sizeof(*target));
    target->struct_size = (uint32_t)sizeof(*target);
    target->version = FONT_ENGINE_ABI_VERSION;
    target->direction = shaping_rtl != 0u ? FONT_ENGINE_DIRECTION_RTL : FONT_ENGINE_DIRECTION_LTR;
    target->script_tag = script_tag;
    if (source == 0)
        return;
    target->language_utf8 = source->language_utf8;
    target->language_length = source->language_length;
    target->features = source->features;
    target->feature_count = source->feature_count;
    if (source->struct_size >= (uint32_t)FONT_ENGINE_SHAPE_LANGUAGE_SIZE) {
        target->language_system_tag_flags = source->language_system_tag_flags;
        target->language_system_tag = source->language_system_tag;
    }
    if (source->struct_size >= FONT_ENGINE_SHAPE_PFM_TRACK_SIZE) {
        target->pfm_track_size_device = source->pfm_track_size_device;
        target->pfm_track_flags = source->pfm_track_flags;
        target->pfm_track_degree = source->pfm_track_degree;
        if (source->struct_size >= FONT_ENGINE_SHAPE_AFM_TRACK_SIZE)
            target->afm_track_degree = source->afm_track_degree;
    }
    if (source->script_tag != 0u)
        target->script_tag = source->script_tag;
}

/* Restrict scalar ranges to the logical run before shaping it. */
uint32_t font_engine_shape_run_features(const FontEngineShapeRequest *parent, uint32_t start,
                                            uint32_t length, FontEngineFeature *features)
{
    uint32_t i, count = 0u, end = start + length;
    for (i = 0u; i < parent->feature_count; ++i) {
        FontEngineFeature feature = parent->features[i];
        if (feature.start != 0u || feature.end != 0u) {
            if (feature.end <= start || feature.start >= end)
                continue;
            feature.start = feature.start > start ? feature.start - start : 0u;
            feature.end = feature.end < end ? feature.end - start : length;
        }
        features[count++] = feature;
    }
    return count;
}

int font_engine_shape_feature_range_valid(const FontEngineFeature *feature, uint32_t length)
{
    uint32_t tag = feature->tag;
    int scalar_switch = tag == 0x6b65726eu || tag == 0x766b726eu;
    if (tag == 0x736d6370u && feature->value > 1u)
        return 0;
    if (scalar_switch && feature->value > 1u)
        return 0;
    if (feature->start == 0u && feature->end == 0u)
        return 1;
    return feature->start < feature->end && feature->end <= length;
}

int font_engine_shape_features_overlap(const FontEngineFeature *first,
                                           const FontEngineFeature *second)
{
    return first->tag == second->tag &&
           ((first->start == 0u && first->end == 0u) || (second->start == 0u && second->end == 0u) ||
            (first->start < second->end && second->start < first->end));
}

int font_engine_shape_sfnt_supports_feature(uint32_t feature_tag)
{
    unsigned int shift;
    for (shift = 0u; shift < 32u; shift += 8u) {
        uint32_t byte = (feature_tag >> shift) & 0xffu;
        if (byte < 0x20u || byte > 0x7eu)
            return 0;
    }
    return 1;
}

FontEngineStatus font_engine_shape_sfnt_dispatch(
    FontEngineFont *font, const uint32_t *text, uint32_t text_length, FontEngineTextDirection direction,
    int liga_enabled, int kerning_enabled, int vertical_kerning_enabled, int small_caps_enabled,
    uint32_t script_tag, uint32_t language_tag, const FontEngineFeature *features, uint32_t feature_count,
    FontEngineGlyphRun *in_out_run)
{
    FontEngineScriptPlanCacheEntry *script_plan = 0;
    const SfntGsubPlan *gsub_plan = &font->gsub_plan;
    const SfntGposPlan *gpos_plan = &font->gpos_plan;
    FontEngineStatus gsub_plan_status;
    FontEngineStatus gpos_plan_status;
    FontEngineStatus status;
    if (script_tag != 0x6c61746eu || language_tag != 0u) {
        status = font_engine_script_plan_cache_get(font, script_tag, language_tag, &script_plan);
        if (status != FONT_ENGINE_OK)
            return status;
        gsub_plan = &script_plan->gsub;
        gpos_plan = &script_plan->gpos;
        gsub_plan_status = script_plan->gsub_status;
        gpos_plan_status = script_plan->gpos_status;
    } else {
        /* IFI glyph and metric requests never need script layout. Build the
           default Latin plans only when a caller actually shapes a run. */
        if (!font->latin_plan_ready && font->sfnt_view != 0) {
            font->gsub_plan_status = font_engine_sfnt_view_gsub_plan_init(
                font->sfnt_view, script_tag, language_tag, &font->gsub_plan);
            font->gpos_plan_status = font_engine_sfnt_view_gpos_plan_init(
                font->sfnt_view, script_tag, language_tag, &font->gpos_plan);
            if (font->gpos_plan_status == FONT_ENGINE_OK)
                font_engine_gpos_plan_set_device_size(font, &font->gpos_plan);
            font->latin_plan_ready = 1;
        }
        gsub_plan_status = font->gsub_plan_status;
        gpos_plan_status = font->gpos_plan_status;
    }
    return font_engine_shape_sfnt(font, text, text_length, direction, liga_enabled, kerning_enabled,
                                      vertical_kerning_enabled, small_caps_enabled, gsub_plan,
                                      gsub_plan_status, gpos_plan, gpos_plan_status, features, feature_count,
                                      in_out_run);
}
