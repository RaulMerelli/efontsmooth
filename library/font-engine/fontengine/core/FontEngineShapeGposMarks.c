#include "fontengine/core/FontEngineShapeGposMarks.h"
#include "fontengine/core/FontEngineShapeGpos.h"
#include "fontengine/core/FontEngineUnicodeMark.h"
#include <stdlib.h>

uint32_t *font_engine_shape_gpos_mark_parents_create(uint32_t count)
{
    uint32_t index, *parents;
    if ((size_t)count > (size_t)-1 / sizeof(*parents))
        return 0;
    parents = (uint32_t *)malloc((size_t)count * sizeof(*parents));
    if (parents != 0)
        for (index = 0u; index < count; ++index)
            parents[index] = count;
    return parents;
}

void font_engine_shape_gpos_mark_parents_resolve(FontEngineGlyph *glyphs, uint32_t count,
                                                     const uint32_t *parents, int vertical)
{
    uint32_t index;
    if (parents == 0)
        return;
    for (index = 1u; index < count; ++index) {
        uint32_t parent = parents[index];
        if (parent < index) {
            if (vertical)
                glyphs[index].offset_y += glyphs[parent].offset_y;
            else
                glyphs[index].offset_x += glyphs[parent].offset_x;
        }
    }
}

uint32_t font_engine_ligature_mark_component(const uint32_t *text, uint32_t text_length,
                                                 const FontEngineGlyph *base,
                                                 const FontEngineGlyph *mark, uint32_t components)
{
    uint32_t i, preceding = 0u;
    if (components <= 1u)
        return 0u;
    if (text == 0 || base->cluster_start >= text_length || mark->cluster_start >= text_length)
        return components - 1u;
    /* A mark skipped by GSUB can remain after the ligature in the glyph
       stream while belonging to an earlier source component. */
    for (i = base->cluster_start; i < mark->cluster_start; ++i) {
        uint32_t cp = text[i];
        if (font_engine_unicode_mark_class(cp) != 0 || cp == 0x200cu || cp == 0x200du ||
            (cp >= 0xfe00u && cp <= 0xfe0fu) || (cp >= 0xe0100u && cp <= 0xe01efu))
            continue;
        if (++preceding >= components)
            return components - 1u;
    }
    return preceding == 0u ? 0u : preceding - 1u;
}

int font_engine_shape_glyph_is_mark(const SfntGposPlan *plan, const uint32_t *text,
                                        uint32_t text_length, const FontEngineGlyph *glyph)
{
    uint16_t glyph_class = 0u;
    /* Thai/Lao missing marks retain the .notdef advance and do not attach. */
    if (glyph->glyph_id == 0u && glyph->cluster_start < text_length &&
        text[glyph->cluster_start] >= 0x0e00u && text[glyph->cluster_start] <= 0x0effu)
        return 0;
    /* Normalization can merge a mark's source cluster with its base. GDEF
     * still identifies the actual glyph after composition and substitution. */
    if (plan != 0 && fe_sfnt_gpos_glyph_class(plan, glyph->glyph_id, &glyph_class) == FONT_ENGINE_OK &&
        glyph_class != 0u)
        return glyph_class == 3u;
    return glyph->cluster_start < text_length &&
           font_engine_unicode_mark_class(text[glyph->cluster_start]) != 0;
}

void font_engine_shape_gpos_mark_displacement(const FontEngineGlyph *glyphs, uint32_t base,
                                                  uint32_t mark, int reversed, double *x, double *y)
{
    uint32_t index, end;
    *x = 0.0;
    *y = 0.0;
    /* GPOS runs in logical order. In a reversed run the pen reaches the
       mark before its base, so the distance is measured from the other end. */
    index = reversed ? base + 1u : base;
    end = reversed ? mark + 1u : mark;
    for (; index < end; ++index) {
        *x += glyphs[index].advance_x;
        *y += glyphs[index].advance_y;
    }
}

FontEngineStatus font_engine_shape_gpos_apply_marks(const SfntGposPlan *plan,
                                                           FontEngineGlyph *glyphs, uint32_t glyph_count,
                                                           const uint32_t *text, uint32_t text_length,
                                                           const uint32_t *ligature_component_counts,
                                                           int vertical, int reversed, double scale)
{
    uint32_t index;
    if (plan == 0 || (glyph_count != 0u && glyphs == 0) || (text_length != 0u && text == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    for (index = 1u; index < glyph_count; ++index) {
        FontEngineGlyph *mark = &glyphs[index];
        FontEngineGlyph *base;
        double x_adjustment, y_adjustment;
        double advance_x = 0.0, advance_y = 0.0;
        uint32_t base_index;
        uint16_t base_class = 0u;
        FontEngineStatus status;
        if (!font_engine_shape_glyph_is_mark(plan, text, text_length, mark))
            continue;
        base_index = index - 1u;
        base = &glyphs[base_index];
        status = FONT_ENGINE_NOT_FOUND;
        if (font_engine_shape_glyph_is_mark(plan, text, text_length, base) &&
            plan->mark_to_mark_active != 0u &&
            fe_sfnt_gpos_default_feature_enabled(plan, 0x6d6b6d6bu, mark->cluster_start))
            status = fe_sfnt_gpos_mark_to_mark(plan, base->glyph_id, mark->glyph_id, &x_adjustment,
                                                &y_adjustment);
        if (status == FONT_ENGINE_NOT_FOUND) {
            if (!fe_sfnt_gpos_default_feature_enabled(plan, 0x6d61726bu, mark->cluster_start))
                continue;
            /* Mark-to-base and mark-to-ligature search past intervening marks. */
            while (base_index != 0u &&
                   font_engine_shape_glyph_is_mark(plan, text, text_length, &glyphs[base_index]))
                --base_index;
            base = &glyphs[base_index];
            if (font_engine_shape_glyph_is_mark(plan, text, text_length, base))
                continue;
            status = fe_sfnt_gpos_glyph_class(plan, base->glyph_id, &base_class);
            if (status != FONT_ENGINE_OK)
                return status;
            /* A substitution may compose a consonant and a mark into a base.
             * Only infer a ligature from its source span when GDEF has no class. */
            if (base_class == 2u || (base_class == 0u && ligature_component_counts != 0 &&
                                     ligature_component_counts[base_index] > 1u)) {
                uint32_t component_index = 0u;
                if (ligature_component_counts != 0 && ligature_component_counts[base_index] > 0u)
                    component_index = font_engine_ligature_mark_component(
                        text, text_length, base, mark, ligature_component_counts[base_index]);
                status = fe_sfnt_gpos_mark_to_ligature(plan, base->glyph_id, mark->glyph_id, component_index,
                                                        &x_adjustment, &y_adjustment);
            } else {
                status = fe_sfnt_gpos_mark_to_base(plan, base->glyph_id, mark->glyph_id, &x_adjustment,
                                                    &y_adjustment);
            }
        }
        /* GPOS mark attachment is optional for an otherwise valid glyph run.
           An unsupported GPOS format must not discard the base and
           mark glyphs or their advances. */
        if (status == FONT_ENGINE_NOT_FOUND || status == FONT_ENGINE_UNSUPPORTED)
            continue;
        if (status != FONT_ENGINE_OK)
            return status;
        font_engine_shape_gpos_mark_displacement(glyphs, base_index, index, reversed, &advance_x,
                                                     &advance_y);
        if (reversed) {
            advance_x = -advance_x;
            advance_y = -advance_y;
        }
        if (vertical) {
            /* Attachment replaces the mark's own vertical origin with the base's origin. */
            mark->offset_x = base->offset_x + x_adjustment * scale - advance_x;
            mark->offset_y = base->offset_y + y_adjustment * scale - advance_y;
        } else {
            mark->offset_x += base->offset_x + x_adjustment * scale - advance_x;
            mark->offset_y += base->offset_y + y_adjustment * scale - advance_y;
        }
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shape_gpos_apply_mark_features(
    const SfntGposPlan *plan, FontEngineGlyph *glyphs, uint32_t count, const uint32_t *text,
    uint32_t text_length, const uint32_t *components, FontEngineTextDirection direction, double scale,
    FontEngineGlyphRun *run, const FontEngineFeature *features, uint32_t feature_count)
{
    static const uint32_t tags[2] = {0x6d61726bu, 0x6d6b6d6bu};
    FontEngineFeature overrides[65];
    uint32_t index, feature;
    if (feature_count > 64u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    /* Contextual lookups inside mark and mkmk must run after their anchors. */
    for (feature = 0u; feature < 2u; ++feature) {
        SfntGposPlan selected;
        FontEngineStatus status;
        overrides[0].tag = tags[feature];
        overrides[0].value = 1u;
        overrides[0].start = overrides[0].end = 0u;
        for (index = 0u; index < feature_count; ++index)
            overrides[index + 1u] = features[index];
        status = fe_sfnt_gpos_feature_plan_init(plan, &overrides[0], &selected);
        if (status != FONT_ENGINE_OK)
            return status;
        selected.feature_overrides = overrides;
        selected.feature_override_count = feature_count + 1u;
        if (selected.feature_lookup_count != 0u)
            status = font_engine_shape_gpos_apply_context_run_adjustments(
                &selected, glyphs, count, text, text_length, components, direction, scale, run);
        fe_sfnt_gpos_feature_plan_dispose(&selected);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}
