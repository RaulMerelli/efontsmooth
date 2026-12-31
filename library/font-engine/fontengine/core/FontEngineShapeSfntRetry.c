#include "fontengine/core/FontEngineShapeSfntInternal.h"
#include "fontengine/core/FontEngineShapeNormalize.h"
#include "fontengine/core/FontEngineShapeIndic.h"

#include <stdlib.h>
#include <string.h>

static FontEngineStatus
shape_sfnt_normalized(const FontEngineFont *font, const uint32_t *text, uint32_t text_length,
                      FontEngineTextDirection direction, int liga_enabled, int kerning_enabled,
                      int vertical_kerning_enabled, int small_caps_enabled, const SfntGsubPlan *gsub_plan,
                      FontEngineStatus gsub_plan_status, const SfntGposPlan *gpos_plan,
                      FontEngineStatus gpos_plan_status, const FontEngineFeature *features,
                      uint32_t feature_count, FontEngineGlyphRun *in_out_run)
{
    FontEngineGlyphRun work_run;
    FontEngineGlyph *workspace;
    FontEngineGlyph *grown;
    FontEngineStatus status;
    uint32_t capacity, required;
    FontEngineGlyph *output;

    if (in_out_run == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    output = in_out_run->glyphs;
    if (text_length == 0u || (output != 0 && in_out_run->glyph_capacity >= text_length)) {
        status = font_engine_shape_sfnt_once(font, text, text_length, direction, liga_enabled,
                                                 kerning_enabled, vertical_kerning_enabled,
                                                 small_caps_enabled, gsub_plan, gsub_plan_status, gpos_plan,
                                                 gpos_plan_status, features, feature_count, in_out_run);
        if (status != FONT_ENGINE_BUFFER_TOO_SMALL ||
            in_out_run->glyph_count <= in_out_run->glyph_capacity)
            return status;
    }
    capacity = text_length == 0u ? 1u : text_length;
    workspace = 0;
    for (;;) {
        if ((size_t)capacity > (size_t)-1 / sizeof(*workspace)) {
            free(workspace);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        grown = (FontEngineGlyph *)realloc(workspace, (size_t)capacity * sizeof(*workspace));
        if (grown == 0) {
            free(workspace);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        workspace = grown;
        work_run = *in_out_run;
        work_run.glyphs = workspace;
        work_run.glyph_capacity = capacity;
        work_run.glyph_count = 0u;
        status = font_engine_shape_sfnt_once(font, text, text_length, direction, liga_enabled,
                                                 kerning_enabled, vertical_kerning_enabled,
                                                 small_caps_enabled, gsub_plan, gsub_plan_status, gpos_plan,
                                                 gpos_plan_status, features, feature_count, &work_run);
        if (status != FONT_ENGINE_BUFFER_TOO_SMALL || work_run.glyph_count <= capacity)
            break;
        required = work_run.glyph_count;
        if (required <= capacity) {
            if (capacity > (uint32_t)-1 / 2u) {
                free(workspace);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
            required = capacity * 2u;
        }
        capacity = required;
    }
    if (status == FONT_ENGINE_OK) {
        if (work_run.glyph_count > in_out_run->glyph_capacity) {
            in_out_run->glyph_count = work_run.glyph_count;
            in_out_run->advance_x = 0.0;
            in_out_run->advance_y = 0.0;
            free(workspace);
            return FONT_ENGINE_BUFFER_TOO_SMALL;
        }
        if (work_run.glyph_count != 0u && output == 0) {
            in_out_run->glyph_count = 0u;
            in_out_run->advance_x = 0.0;
            in_out_run->advance_y = 0.0;
            free(workspace);
            return FONT_ENGINE_INVALID_ARGUMENT;
        }
        if (work_run.glyph_count != 0u)
            memcpy(output, workspace, (size_t)work_run.glyph_count * sizeof(*workspace));
        in_out_run->glyph_count = work_run.glyph_count;
        in_out_run->advance_x = work_run.advance_x;
        in_out_run->advance_y = work_run.advance_y;
    } else {
        in_out_run->glyph_count = status == FONT_ENGINE_BUFFER_TOO_SMALL ? work_run.glyph_count : 0u;
        in_out_run->advance_x = 0.0;
        in_out_run->advance_y = 0.0;
    }
    free(workspace);
    return status;
}

FontEngineStatus font_engine_shape_sfnt(
    const FontEngineFont *font, const uint32_t *text, uint32_t text_length,
    FontEngineTextDirection direction, int liga_enabled, int kerning_enabled, int vertical_kerning_enabled,
    int small_caps_enabled, const SfntGsubPlan *gsub_plan, FontEngineStatus gsub_plan_status,
    const SfntGposPlan *gpos_plan, FontEngineStatus gpos_plan_status,
    const FontEngineFeature *features, uint32_t feature_count, FontEngineGlyphRun *in_out_run)
{
    FontEngineNormalizedScalar *mapping;
    FontEngineFeature mapped_features[64];
    uint32_t *normalized, count, feature_index;
    FontEngineStatus status;
    status = font_engine_shape_normalize(font, text, text_length,
                                             font_engine_shape_is_indic_script(gsub_plan->script_tag),
                                             &normalized, &mapping, &count);
    if (status != FONT_ENGINE_OK)
        return status;
    if (mapping != 0 && feature_count != 0u) {
        /* Lookup ranges use the caller's scalar indices; shaping uses normalized indices. */
        if (feature_count > 64u) {
            free(normalized);
            free(mapping);
            return FONT_ENGINE_INVALID_ARGUMENT;
        }
        for (feature_index = 0u; feature_index < feature_count; ++feature_index) {
            uint32_t i, first = count, last = count;
            mapped_features[feature_index] = features[feature_index];
            if (features[feature_index].start == 0u && features[feature_index].end == 0u)
                continue;
            for (i = 0u; i < count; ++i) {
                if (mapping[i].start >= features[feature_index].start &&
                    mapping[i].start < features[feature_index].end) {
                    if (first == count)
                        first = i;
                    last = i + 1u;
                }
            }
            mapped_features[feature_index].start = first == count ? 1u : first;
            mapped_features[feature_index].end = first == count ? 1u : last;
        }
        features = mapped_features;
    }
    status = shape_sfnt_normalized(font, normalized != 0 ? normalized : text, count, direction, liga_enabled,
                                   kerning_enabled, vertical_kerning_enabled, small_caps_enabled, gsub_plan,
                                   gsub_plan_status, gpos_plan, gpos_plan_status, features, feature_count,
                                   in_out_run);
    if (status == FONT_ENGINE_OK && mapping != 0)
        font_engine_shape_normalize_clusters(in_out_run->glyphs, in_out_run->glyph_count, mapping, count);
    free(normalized);
    free(mapping);
    return status;
}
