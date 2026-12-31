#include "fontengine/core/FontEngineShapeGsubState.h"

#include <stdlib.h>
#include <string.h>

static void snapshot(FontEngineShapeGsubState *state, const FontEngineGlyph *glyphs,
                     uint32_t glyph_count)
{
    if (state == 0 || state->active == 0u)
        return;
    if (glyph_count != 0u) {
        memcpy(state->glyph_snapshot, glyphs, (size_t)glyph_count * sizeof(*glyphs));
        memcpy(state->component_snapshot, state->component_counts,
               (size_t)glyph_count * sizeof(*state->component_counts));
    }
    state->previous_count = glyph_count;
}

static void reconcile(FontEngineShapeGsubState *state, const FontEngineGlyph *glyphs,
                      uint32_t glyph_count)
{
    uint32_t input_index = 0u;
    uint32_t output_index;
    uint32_t last_start = 0u, last_length = 0u, last_components = 0u;
    int has_last_span = 0;
    if (state == 0 || state->active == 0u)
        return;
    for (output_index = 0u; output_index < glyph_count; ++output_index) {
        const FontEngineGlyph *output = &glyphs[output_index];
        uint32_t search_index = input_index;
        uint32_t input_end;
        uint32_t span_length = 0u;
        uint32_t components = 0u;
        int matched = 0;
        while (search_index < state->previous_count &&
               (state->glyph_snapshot[search_index].cluster_start != output->cluster_start ||
                state->glyph_snapshot[search_index].cluster_length != output->cluster_length))
            ++search_index;
        if (search_index < state->previous_count) {
            components = state->component_snapshot[search_index];
            input_index = search_index + 1u;
            matched = 1;
        } else if (has_last_span != 0 && output->cluster_start == last_start &&
                   output->cluster_length == last_length) {
            components = last_components;
            matched = 1;
        } else if (output->cluster_length != 0u) {
            search_index = input_index;
            while (search_index < state->previous_count &&
                   state->glyph_snapshot[search_index].cluster_start != output->cluster_start)
                ++search_index;
            if (search_index == state->previous_count) {
                search_index = 0u;
                while (search_index < input_index &&
                       state->glyph_snapshot[search_index].cluster_start != output->cluster_start)
                    ++search_index;
            }
            input_end = search_index;
            while (input_end < state->previous_count && span_length < output->cluster_length) {
                uint32_t length = state->glyph_snapshot[input_end].cluster_length;
                if (length == 0u || length > output->cluster_length - span_length)
                    break;
                span_length += length;
                if (state->component_snapshot[input_end] > (uint32_t)-1 - components)
                    components = (uint32_t)-1;
                else
                    components += state->component_snapshot[input_end];
                ++input_end;
            }
            if (search_index < input_end && span_length == output->cluster_length) {
                input_index = input_end;
                matched = 1;
            }
        }
        if (matched == 0 || components == 0u)
            components = 1u;
        state->component_counts[output_index] = components;
        last_start = output->cluster_start;
        last_length = output->cluster_length;
        last_components = components;
        has_last_span = 1;
    }
}

FontEngineStatus font_engine_shape_gsub_state_init(FontEngineShapeGsubState *state,
                                                          uint32_t capacity, uint32_t glyph_count, int active)
{
    uint32_t index;
    if (state == 0 || glyph_count > capacity)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(state, 0, sizeof(*state));
    if (active == 0 || capacity == 0u)
        return FONT_ENGINE_OK;
    if ((size_t)capacity > (size_t)-1 / sizeof(*state->glyph_snapshot) ||
        (size_t)capacity > (size_t)-1 / sizeof(*state->component_counts))
        return FONT_ENGINE_OUT_OF_MEMORY;
    state->glyph_snapshot = (FontEngineGlyph *)malloc((size_t)capacity * sizeof(*state->glyph_snapshot));
    state->component_counts = (uint32_t *)malloc((size_t)capacity * sizeof(*state->component_counts));
    state->component_snapshot = (uint32_t *)malloc((size_t)capacity * sizeof(*state->component_snapshot));
    if (state->glyph_snapshot == 0 || state->component_counts == 0 || state->component_snapshot == 0) {
        font_engine_shape_gsub_state_dispose(state);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    state->capacity = capacity;
    state->active = 1u;
    for (index = 0u; index < glyph_count; ++index)
        state->component_counts[index] = 1u;
    return FONT_ENGINE_OK;
}

void font_engine_shape_gsub_state_dispose(FontEngineShapeGsubState *state)
{
    if (state == 0)
        return;
    free(state->glyph_snapshot);
    free(state->component_counts);
    free(state->component_snapshot);
    memset(state, 0, sizeof(*state));
}

uint32_t font_engine_shape_gsub_remove_join_controls(FontEngineShapeGsubState *state,
                                                         const uint32_t *text, uint32_t text_length,
                                                         FontEngineGlyph *glyphs, uint32_t count)
{
    uint32_t read, write = 0u;
    for (read = 0u; read < count; ++read) {
        uint32_t start = glyphs[read].cluster_start;
        if (start < text_length && (text[start] == 0x200cu || text[start] == 0x200du))
            continue;
        if (write != read)
            glyphs[write] = glyphs[read];
        if (state->active != 0u)
            state->component_counts[write] = state->component_counts[read];
        ++write;
    }
    return write;
}

FontEngineStatus font_engine_shape_gsub_state_apply_required(
    FontEngineShapeGsubState *state, const SfntGsubPlan *plan, FontEngineTextDirection direction,
    int arabic, int *liga, int *small_caps, FontEngineGlyph *glyphs, uint32_t *count, uint32_t capacity,
    int *out_applied)
{
    uint32_t tag = plan->required_feature_tag;
    int vertical = direction == FONT_ENGINE_DIRECTION_TTB || direction == FONT_ENGINE_DIRECTION_BTT;
    int ltr = direction == FONT_ENGINE_DIRECTION_LTR;
    FontEngineStatus status;
    if (plan->rvrn_active != 0u) {
        status =
            font_engine_shape_gsub_state_apply_feature(state, plan, 0x7276726eu, glyphs, count, capacity);
        if (status != FONT_ENGINE_OK)
            return status;
        *out_applied = 1;
    }
    if (tag == 0u || tag == 0x7276726eu)
        return FONT_ENGINE_OK;
    if (tag == 0x6c696761u && ltr) {
        *liga = 1;
        return FONT_ENGINE_OK;
    }
    if (tag == 0x736d6370u) {
        *small_caps = 1;
        return FONT_ENGINE_OK;
    }
    if ((ltr || vertical || arabic) && (tag == 0x63636d70u || tag == 0x6c6f636cu || tag == 0x726c6967u))
        return FONT_ENGINE_OK;
    if ((ltr || arabic) && tag == 0x63616c74u)
        return FONT_ENGINE_OK;
    if (ltr && tag == 0x636c6967u)
        return FONT_ENGINE_OK;
    if ((ltr || arabic) && tag == 0x72636c74u)
        return FONT_ENGINE_OK;
    if (arabic && (tag == 0x69736f6cu || tag == 0x696e6974u || tag == 0x6d656469u || tag == 0x66696e61u))
        return FONT_ENGINE_OK;
    if (vertical && (tag == 0x76657274u || tag == 0x76727432u))
        return FONT_ENGINE_OK;
    status = font_engine_shape_gsub_state_apply_feature(state, plan, tag, glyphs, count, capacity);
    if (status == FONT_ENGINE_OK)
        *out_applied = 1;
    return status;
}

FontEngineStatus font_engine_shape_gsub_state_apply_feature(
    FontEngineShapeGsubState *state, const SfntGsubPlan *plan, uint32_t feature_tag,
    FontEngineGlyph *glyphs, uint32_t *glyph_count, uint32_t glyph_capacity)
{
    FontEngineStatus status;
    SfntGsubPlan feature_plan = *plan;
    feature_plan.feature_default_tag = feature_tag;
    if (state != 0 && state->active != 0u)
        snapshot(state, glyphs, *glyph_count);
    status = fe_sfnt_gsub_apply_feature(&feature_plan, feature_tag, glyphs, glyph_count, glyph_capacity);
    if (status == FONT_ENGINE_OK)
        reconcile(state, glyphs, *glyph_count);
    return status;
}

FontEngineStatus font_engine_shape_gsub_state_apply_caps(FontEngineShapeGsubState *state,
                                                                const SfntGsubPlan *plan, int enabled,
                                                                const uint32_t *text, uint32_t text_length,
                                                                FontEngineGlyph *glyphs, uint32_t *count,
                                                                uint32_t capacity)
{
    SfntGsubPlan caps = *plan;
    if (enabled) {
        caps.caps_text = text;
        caps.caps_text_length = text_length;
    }
    if (!enabled && plan->required_feature_tag != 0x736d6370u)
        caps.feature_default_disabled = 1u;
    if (!enabled && plan->feature_override_count == 0u && plan->required_feature_tag != 0x736d6370u)
        return FONT_ENGINE_OK;
    return font_engine_shape_gsub_state_apply_feature(state, &caps, 0x736d6370u, glyphs, count, capacity);
}

FontEngineStatus font_engine_shape_gsub_state_apply_clig(FontEngineShapeGsubState *state,
                                                                const SfntGsubPlan *plan,
                                                                uint32_t font_flags,
                                                                FontEngineTextDirection direction,
                                                                FontEngineGlyph *glyphs, uint32_t *count,
                                                                uint32_t capacity, int *out_applied)
{
    FontEngineStatus status;
    uint32_t i;
    int enabled = (font_flags & FONT_ENGINE_FONT_NO_OPTIONAL_LIGATURES) == 0u ||
                  plan->required_feature_tag == 0x636c6967u;
    for (i = 0u; !enabled && i < plan->feature_override_count; ++i)
        if (plan->feature_overrides[i].tag == 0x636c6967u && plan->feature_overrides[i].value != 0u)
            enabled = 1;
    if ((direction != FONT_ENGINE_DIRECTION_LTR &&
         !(direction == FONT_ENGINE_DIRECTION_RTL &&
           (plan->script_tag == 0x61726162u || plan->script_tag == 0x73797263u))) ||
        plan->clig_active == 0u || !enabled)
        return FONT_ENGINE_OK;
    status =
        font_engine_shape_gsub_state_apply_feature(state, plan, 0x636c6967u, glyphs, count, capacity);
    if (status == FONT_ENGINE_OK)
        *out_applied = 1;
    return status;
}

FontEngineStatus font_engine_shape_gsub_state_apply_contextual(
    FontEngineShapeGsubState *state, const SfntGsubPlan *plan, FontEngineTextDirection direction,
    int arabic, FontEngineGlyph *glyphs, uint32_t *count, uint32_t capacity, int *out_applied)
{
    FontEngineStatus status;
    if (plan->rclt_active == 0u || (direction != FONT_ENGINE_DIRECTION_LTR &&
                                    !(arabic && direction == FONT_ENGINE_DIRECTION_RTL)))
        return FONT_ENGINE_OK;
    status =
        font_engine_shape_gsub_state_apply_feature(state, plan, 0x72636c74u, glyphs, count, capacity);
    if (status == FONT_ENGINE_OK)
        *out_applied = 1;
    return status;
}

static int feature_is_default(uint32_t tag, FontEngineTextDirection direction, int arabic)
{
    int ltr = direction == FONT_ENGINE_DIRECTION_LTR;
    int vertical = direction == FONT_ENGINE_DIRECTION_TTB || direction == FONT_ENGINE_DIRECTION_BTT;
    int arabic_rtl = arabic && direction == FONT_ENGINE_DIRECTION_RTL;
    if (tag == 0x63636d70u || tag == 0x6c6f636cu || tag == 0x726c6967u)
        return ltr || vertical || arabic_rtl;
    if (tag == 0x63616c74u)
        return ltr || arabic_rtl;
    if (tag == 0x7276726eu)
        return 1;
    return ((tag == 0x636c6967u || tag == 0x6c696761u) && (ltr || arabic_rtl)) ||
           (tag == 0x72636c74u && (ltr || arabic_rtl));
}

FontEngineStatus font_engine_shape_gsub_state_apply_requested(
    FontEngineShapeGsubState *state, const SfntGsubPlan *plan, const FontEngineFeature *features,
    uint32_t feature_count, FontEngineTextDirection direction, int arabic, FontEngineGlyph *glyphs,
    uint32_t *count, uint32_t capacity)
{
    uint32_t index;
    for (index = 0u; index < feature_count; ++index) {
        SfntGsubPlan feature_plan = *plan;
        FontEngineStatus status;
        uint32_t tag = features[index].tag, previous;
        int vertical =
            direction == FONT_ENGINE_DIRECTION_TTB || direction == FONT_ENGINE_DIRECTION_BTT;
        for (previous = 0u; previous < index; ++previous)
            if (features[previous].tag == tag)
                break;
        if (previous != index || tag == 0x736d6370u || tag == plan->required_feature_tag ||
            feature_is_default(tag, direction, arabic) ||
            (vertical && (tag == 0x76657274u || tag == 0x76727432u)))
            continue;
        feature_plan.feature_default_disabled = 1u;
        status = font_engine_shape_gsub_state_apply_feature(state, &feature_plan, tag, glyphs, count,
                                                                capacity);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shape_gsub_state_apply_liga(FontEngineShapeGsubState *state,
                                                                const SfntGsubPlan *plan,
                                                                FontEngineGlyph *glyphs,
                                                                uint32_t glyph_count, uint32_t *out_count,
                                                                uint32_t glyph_capacity)
{
    FontEngineStatus status;
    if (state != 0 && state->active != 0u)
        snapshot(state, glyphs, glyph_count);
    status = fe_sfnt_gsub_apply_liga(plan, glyphs, glyph_count, out_count, glyph_capacity);
    if (status == FONT_ENGINE_OK)
        reconcile(state, glyphs, *out_count);
    return status;
}

FontEngineStatus font_engine_shape_gsub_state_apply_arabic_forms(
    FontEngineShapeGsubState *state, const SfntGsubPlan *plan, const uint32_t *text,
    uint32_t text_length, FontEngineGlyph *glyphs, uint32_t *glyph_count, uint32_t glyph_capacity)
{
    FontEngineStatus status;
    if (state != 0 && state->active != 0u)
        snapshot(state, glyphs, *glyph_count);
    status = font_engine_shape_arabic_forms(plan, text, text_length, glyphs, glyph_count, glyph_capacity);
    if (status == FONT_ENGINE_OK)
        reconcile(state, glyphs, *glyph_count);
    return status;
}

FontEngineStatus font_engine_shape_gsub_state_apply_small_caps(FontEngineShapeGsubState *state,
                                                                      const SfntGsubPlan *plan,
                                                                      FontEngineGlyph *glyphs,
                                                                      uint32_t glyph_count,
                                                                      uint32_t *out_count)
{
    FontEngineStatus status;
    if (state != 0 && state->active != 0u)
        snapshot(state, glyphs, glyph_count);
    status = fe_sfnt_gsub_apply_small_caps(plan, glyphs, glyph_count, out_count);
    if (status == FONT_ENGINE_OK)
        reconcile(state, glyphs, *out_count);
    return status;
}
