#include "fontengine/reader/SfntGpos.h"
#include <stdlib.h>

static uint16_t read_be16(const unsigned char *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

int fe_sfnt_gpos_feature_enabled(const SfntGposPlan *plan, uint32_t cluster)
{
    uint32_t at = plan->feature_override_count;
    /* A base plan has no requested feature tag; its overrides are for kerning. */
    if (plan->feature_tag == 0u)
        return 1;
    if (at == 0u)
        return plan->feature_end == 0u || (cluster >= plan->feature_start && cluster < plan->feature_end);
    while (at != 0u) {
        const FontEngineFeature *f = &plan->feature_overrides[--at];
        if (f->tag == plan->feature_tag && ((f->start == 0u && f->end == 0u) ||
            (cluster >= f->start && cluster < f->end)))
            return f->value != 0u;
    }
    return 0;
}

int fe_sfnt_gpos_default_feature_enabled(const SfntGposPlan *plan, uint32_t tag, uint32_t cluster)
{
    uint32_t at = plan->default_feature_override_count;
    while (at != 0u) {
        const FontEngineFeature *f = &plan->default_feature_overrides[--at];
        if (f->tag == tag && ((f->start == 0u && f->end == 0u) ||
            (cluster >= f->start && cluster < f->end)))
            return f->value != 0u;
    }
    return 1;
}

int fe_sfnt_gpos_kerning_enabled(const SfntGposPlan *plan, int vertical, uint32_t cluster)
{
    uint32_t at = plan->default_feature_override_count;
    uint32_t tag = vertical ? 0x766b726eu : 0x6b65726eu;
    while (at != 0u) {
        const FontEngineFeature *f = &plan->default_feature_overrides[--at];
        if (f->tag == tag && ((f->start == 0u && f->end == 0u) ||
            (cluster >= f->start && cluster < f->end)))
            return f->value != 0u;
    }
    return plan->default_feature_override_count == 0u || plan->kerning_default_enabled;
}

void fe_sfnt_gpos_set_feature_overrides(SfntGposPlan *plan, const FontEngineFeature *features,
                                         uint32_t count, int vertical, int default_kerning)
{
    uint32_t index, tag = vertical ? 0x766b726eu : 0x6b65726eu;
    plan->default_feature_overrides = features;
    plan->default_feature_override_count = count;
    plan->kerning_default_enabled = default_kerning;
    if (plan->ordered_active || plan->required_active || !(vertical ? plan->vertical_active : plan->active))
        return;
    for (index = 0u; index < count; ++index)
        if (features[index].tag == tag) {
            plan->kerning_range_active = 1;
            plan->contextual_active = 1u;
            plan->vertical_contextual_active = 1u;
            return;
        }
}

FontEngineStatus fe_sfnt_gpos_feature_plan_init(const SfntGposPlan *base,
                                                    const FontEngineFeature *feature,
                                                    SfntGposPlan *out_plan)
{
    uint16_t count, index, capacity = 0u, required;
    FontEngineStatus status;
    if (base == 0 || feature == 0 || out_plan == 0 || base == out_plan)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_plan = *base;
    out_plan->lookup_indices = 0;
    out_plan->feature_lookup_count = 0u;
    out_plan->ordered_active = 1u;
    out_plan->contextual_active = 1u;
    out_plan->vertical_lookup_indices = 0;
    out_plan->vertical_lookup_count = 0u;
    out_plan->vertical_contextual_active = 1u;
    out_plan->feature_start = feature->start;
    out_plan->feature_end = feature->end;
    out_plan->feature_tag = feature->tag;
    if (base->bytes == 0 || base->langsys_offset == 0u)
        return FONT_ENGINE_OK;
    required = read_be16(base->bytes + base->langsys_offset + 2u);
    count = read_be16(base->bytes + base->langsys_offset + 4u);
    for (index = 0u; index < count; ++index) {
        uint16_t feature_index = read_be16(base->bytes + base->langsys_offset + 6u + (uint32_t)index * 2u);
        if (feature_index == required)
            continue;
        status = fe_sfnt_gpos_append_feature_lookups(base->bytes, base->length, base->feature_list_offset, base->lookup_count,
            base->feature_substitution_offset, feature_index, feature->tag, &out_plan->lookup_indices,
            &out_plan->feature_lookup_count, &capacity);
        if (status != FONT_ENGINE_OK) {
            fe_sfnt_gpos_feature_plan_dispose(out_plan);
            return status;
        }
    }
    out_plan->vertical_lookup_indices = out_plan->lookup_indices;
    out_plan->vertical_lookup_count = out_plan->feature_lookup_count;
    for (index = 1u; index < out_plan->feature_lookup_count; ++index) {
        uint16_t value = out_plan->lookup_indices[index], at = index;
        while (at != 0u && out_plan->lookup_indices[at - 1u] > value) {
            out_plan->lookup_indices[at] = out_plan->lookup_indices[at - 1u];
            --at;
        }
        out_plan->lookup_indices[at] = value;
    }
    return FONT_ENGINE_OK;
}

void fe_sfnt_gpos_feature_plan_dispose(SfntGposPlan *plan)
{
    free(plan->lookup_indices);
    plan->lookup_indices = 0;
    plan->vertical_lookup_indices = 0;
}

