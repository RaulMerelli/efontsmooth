#include "fontengine/reader/SfntGsub.h"
#include "fontengine/core/FontEngineUnicodeUpper.h"
#include "fontengine/reader/SfntFeatureVariations.h"

static uint16_t u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t tag(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

static FontEngineStatus apply_single_subtable(const unsigned char *bytes, uint32_t length,
                                                 uint32_t subtable, FontEngineGlyph *glyph,
                                                 uint32_t *replacement, int *out_matched)
{
    uint32_t coverage;
    uint16_t format, coverage_id, count;
    FontEngineStatus status;
    *out_matched = 0;
    if (!range(length, subtable, 6u))
        return FONT_ENGINE_INVALID_FONT;
    format = u16(bytes + subtable);
    if ((uint32_t)u16(bytes + subtable + 2u) > length - subtable)
        return FONT_ENGINE_INVALID_FONT;
    coverage = subtable + u16(bytes + subtable + 2u);
    status = fe_sfnt_gsub_coverage_index(bytes, length, coverage, glyph->glyph_id, &coverage_id);
    if (status == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        return status;
    *out_matched = 1;
    if (format == 1u) {
        int32_t delta = u16(bytes + subtable + 4u);
        int32_t mapped;
        if (delta >= 0x8000)
            delta -= 0x10000;
        mapped = (int32_t)glyph->glyph_id + delta;
        if (mapped < 0)
            mapped += 0x10000;
        else if (mapped > 0xffff)
            mapped -= 0x10000;
        *replacement = (uint16_t)mapped;
        return FONT_ENGINE_OK;
    }
    if (format != 2u)
        return FONT_ENGINE_UNSUPPORTED;
    count = u16(bytes + subtable + 4u);
    if (coverage_id >= count || count > (length - subtable - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    *replacement = u16(bytes + subtable + 6u + (uint32_t)coverage_id * 2u);
    return FONT_ENGINE_OK;
}

static FontEngineStatus apply_single_lookup(const SfntGsubPlan *plan, uint16_t index,
                                               FontEngineGlyph *glyphs, uint32_t glyph_count)
{
    const unsigned char *bytes = plan->bytes;
    uint32_t lookup, suboffsets, glyph_index;
    uint16_t type, flags, subcount, subindex;
    if (index >= plan->lookup_count ||
        !range(plan->length, plan->lookup_list_offset, 2u + (uint32_t)plan->lookup_count * 2u))
        return FONT_ENGINE_INVALID_FONT;
    lookup = plan->lookup_list_offset + u16(bytes + plan->lookup_list_offset + 2u + (uint32_t)index * 2u);
    if (!range(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    type = u16(bytes + lookup);
    flags = u16(bytes + lookup + 2u);
    subcount = u16(bytes + lookup + 4u);
    if ((flags & (uint16_t)~0xff1fu) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (type != 1u && type != 7u)
        return FONT_ENGINE_UNSUPPORTED;
    if (subcount > (plan->length - lookup - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    suboffsets = lookup + 6u;
    for (glyph_index = 0u; glyph_index < glyph_count; ++glyph_index) {
        int ignored;
        FontEngineStatus status =
            fe_sfnt_gsub_lookup_ignores_glyph(plan, index, glyphs[glyph_index].glyph_id, &ignored);
        if (status != FONT_ENGINE_OK)
            return status;
        if (ignored)
            continue;
        /* A lookup stops at the first matching subtable for each glyph. */
        for (subindex = 0u; subindex < subcount; ++subindex) {
            uint32_t subtable = lookup + u16(bytes + suboffsets + (uint32_t)subindex * 2u);
            uint32_t actual_subtable = subtable, replacement = 0u;
            int matched = 0;
            if (type == 7u) {
                uint32_t extension_offset;
                if (!range(plan->length, subtable, 8u) || u16(bytes + subtable) != 1u)
                    return FONT_ENGINE_INVALID_FONT;
                if (u16(bytes + subtable + 2u) != 1u)
                    return FONT_ENGINE_UNSUPPORTED;
                extension_offset = ((uint32_t)bytes[subtable + 4u] << 24) |
                                   ((uint32_t)bytes[subtable + 5u] << 16) |
                                   ((uint32_t)bytes[subtable + 6u] << 8) | bytes[subtable + 7u];
                if (extension_offset > plan->length - subtable)
                    return FONT_ENGINE_INVALID_FONT;
                actual_subtable += extension_offset;
            }
            status = apply_single_subtable(bytes, plan->length, actual_subtable, &glyphs[glyph_index],
                                           &replacement, &matched);
            if (status != FONT_ENGINE_OK)
                return status;
            if (matched) {
                glyphs[glyph_index].glyph_id = replacement;
                break;
            }
        }
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus apply_reverse_lookup(const SfntGsubPlan *plan, uint16_t index,
                                                 FontEngineGlyph *glyphs, uint32_t glyph_count)
{
    uint32_t index_in_run = glyph_count;
    while (index_in_run != 0u) {
        FontEngineStatus status =
            fe_sfnt_gsub_apply_reverse_chain_lookup_at(plan, index, glyphs, glyph_count, --index_in_run);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gsub_apply_single_lookup_at(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                         FontEngineGlyph *glyphs, uint32_t glyph_count,
                                                         uint32_t glyph_index)
{
    uint32_t lookup;
    uint16_t type;
    if (plan == 0 || glyphs == 0 || glyph_index >= glyph_count || lookup_index >= plan->lookup_count ||
        !range(plan->length, plan->lookup_list_offset, 2u + (uint32_t)plan->lookup_count * 2u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    lookup = plan->lookup_list_offset +
             u16(plan->bytes + plan->lookup_list_offset + 2u + (uint32_t)lookup_index * 2u);
    if (!range(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    type = u16(plan->bytes + lookup);
    if (type != 1u && type != 7u)
        return FONT_ENGINE_UNSUPPORTED;
    return apply_single_lookup(plan, lookup_index, &glyphs[glyph_index], 1u);
}

uint32_t fe_sfnt_gsub_feature_value_at(const SfntGsubPlan *plan, uint32_t cluster_start)
{
    uint32_t index;
    if (plan->feature_range_active &&
        (cluster_start < plan->feature_start || cluster_start >= plan->feature_end))
        return 0u;
    if (plan->feature_default_tag == plan->required_feature_tag && plan->required_feature_tag != 0u)
        return 1u;
    for (index = plan->feature_override_count; index != 0u;) {
        const FontEngineFeature *feature = &plan->feature_overrides[--index];
        if (feature->tag == plan->feature_default_tag &&
            ((feature->start == 0u && feature->end == 0u) ||
             (cluster_start >= feature->start && cluster_start < feature->end)))
            return feature->value;
    }
    if (plan->feature_default_tag == 0x736d6370u && plan->caps_text != 0 &&
        (cluster_start >= plan->caps_text_length || !font_engine_unicode_is_lowercase(plan->caps_text[cluster_start])))
        return 0u;
    return plan->feature_default_disabled ? 0u : 1u;
}

static FontEngineStatus apply_ranged_lookup(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                FontEngineGlyph *glyphs, uint32_t *count, uint32_t capacity)
{
    uint32_t at = 0u, lookup;
    uint16_t type;
    int reverse;
    if (lookup_index >= plan->lookup_count ||
        !range(plan->length, plan->lookup_list_offset, 2u + (uint32_t)plan->lookup_count * 2u))
        return FONT_ENGINE_INVALID_FONT;
    lookup = plan->lookup_list_offset + u16(plan->bytes + plan->lookup_list_offset + 2u + lookup_index * 2u);
    if (!range(plan->length, lookup, 8u))
        return FONT_ENGINE_INVALID_FONT;
    type = u16(plan->bytes + lookup);
    if (type == 7u) {
        uint32_t sub = lookup + u16(plan->bytes + lookup + 6u);
        if (!range(plan->length, sub, 8u))
            return FONT_ENGINE_INVALID_FONT;
        type = u16(plan->bytes + sub + 2u);
    }
    reverse = type == 8u;
    if (reverse)
        at = *count;
    while (reverse ? at != 0u : at < *count) {
        uint32_t index = reverse ? --at : at;
        int32_t delta = 0;
        FontEngineStatus status = FONT_ENGINE_OK;
        if (fe_sfnt_gsub_feature_value_at(plan, glyphs[index].cluster_start) != 0u)
            status = fe_sfnt_gsub_apply_record_lookup_at(plan, lookup_index, glyphs, count, capacity, index, &delta);
        if (status != FONT_ENGINE_OK)
            return status;
        if (!reverse)
            at += delta > 0 ? (uint32_t)delta + 1u : 1u;
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus apply_feature_index(const SfntGsubPlan *plan, uint16_t feature_index,
                                               uint32_t wanted_tag, FontEngineGlyph *glyphs,
                                               uint32_t *glyph_count, uint32_t glyph_capacity)
{
    uint32_t feature, feature_count, lookup_count, index;
    if (!range(plan->length, plan->feature_list_offset, 2u))
        return FONT_ENGINE_INVALID_FONT;
    feature_count = u16(plan->bytes + plan->feature_list_offset);
    if (feature_index >= feature_count ||
        feature_count > (plan->length - plan->feature_list_offset - 2u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    feature = plan->feature_list_offset + 2u + (uint32_t)feature_index * 6u;
    if (tag(plan->bytes + feature) != wanted_tag)
        return FONT_ENGINE_OK;
    {
        uint32_t alternate;
        FontEngineStatus status =
            fe_sfnt_feature_variation_alternate(plan->bytes, plan->length, plan->feature_substitution_offset,
                                                 feature_index, (uint16_t)feature_count, &alternate);
        if (status != FONT_ENGINE_OK)
            return status;
        feature = alternate != 0u ? alternate : plan->feature_list_offset + u16(plan->bytes + feature + 4u);
    }
    if (!range(plan->length, feature, 4u))
        return FONT_ENGINE_INVALID_FONT;
    lookup_count = u16(plan->bytes + feature + 2u);
    if (lookup_count > (plan->length - feature - 4u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < lookup_count; ++index) {
        FontEngineStatus status;
        uint16_t lookup_index = u16(plan->bytes + feature + 4u + index * 2u);
        status = (plan->feature_range_active || plan->feature_override_count != 0u || plan->caps_text != 0) ?
            apply_ranged_lookup(plan, lookup_index, glyphs, glyph_count, glyph_capacity) :
            fe_sfnt_gsub_apply_feature_lookup(plan, lookup_index, glyphs, glyph_count, glyph_capacity);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gsub_apply_feature(const SfntGsubPlan *plan, uint32_t feature_tag,
                                                FontEngineGlyph *glyphs, uint32_t *in_out_count,
                                                uint32_t glyph_capacity)
{
    uint16_t required, count, index;
    FontEngineStatus status;
    if (plan == 0 || in_out_count == 0 || (*in_out_count != 0u && glyphs == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (plan->bytes == 0)
        return FONT_ENGINE_OK;
    if (!range(plan->length, plan->langsys_offset, 6u))
        return FONT_ENGINE_INVALID_FONT;
    required = u16(plan->bytes + plan->langsys_offset + 2u);
    count = u16(plan->bytes + plan->langsys_offset + 4u);
    if (count > (plan->length - plan->langsys_offset - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    if (required != 0xffffu) {
        status = apply_feature_index(plan, required, feature_tag, glyphs, in_out_count, glyph_capacity);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    for (index = 0u; index < count; ++index) {
        uint16_t feature_index = u16(plan->bytes + plan->langsys_offset + 6u + (uint32_t)index * 2u);
        status = apply_feature_index(plan, feature_index, feature_tag, glyphs, in_out_count, glyph_capacity);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gsub_apply_small_caps(const SfntGsubPlan *plan, FontEngineGlyph *glyphs,
                                                   uint32_t glyph_count, uint32_t *out_count)
{
    uint16_t index;
    FontEngineStatus status;
    if (plan == 0 || out_count == 0 || (glyph_count != 0u && glyphs == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = glyph_count;
    if (plan->small_caps_active == 0u)
        return FONT_ENGINE_OK;
    for (index = 0u; index < plan->small_caps_lookup_count; ++index) {
        status = apply_single_lookup(plan, plan->small_caps_lookup_indices[index], glyphs, glyph_count);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gsub_apply_feature_lookup(const SfntGsubPlan *plan, uint16_t index,
                                                       FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                       uint32_t glyph_capacity)
{
    uint32_t lookup;
    uint16_t type, flags, subcount;
    if (plan == 0 || glyph_count == 0 || (*glyph_count != 0u && glyphs == 0) || index >= plan->lookup_count ||
        !range(plan->length, plan->lookup_list_offset, 2u + (uint32_t)plan->lookup_count * 2u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    lookup =
        plan->lookup_list_offset + u16(plan->bytes + plan->lookup_list_offset + 2u + (uint32_t)index * 2u);
    if (!range(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    type = u16(plan->bytes + lookup);
    flags = u16(plan->bytes + lookup + 2u);
    subcount = u16(plan->bytes + lookup + 4u);
    if (type == 2u) {
        uint32_t glyph_index = 0u;
        while (glyph_index < *glyph_count) {
            uint32_t added = 0u;
            FontEngineStatus status = fe_sfnt_gsub_apply_multiple_lookup_at(
                plan, index, glyphs, glyph_count, glyph_capacity, glyph_index, &added);
            if (status != FONT_ENGINE_OK)
                return status;
            glyph_index += added + 1u;
        }
        return FONT_ENGINE_OK;
    }
    if (type == 3u) {
        uint32_t glyph_index;
        for (glyph_index = 0u; glyph_index < *glyph_count; ++glyph_index) {
            FontEngineStatus status =
                fe_sfnt_gsub_apply_alternate_lookup_at(plan, index, glyphs, *glyph_count, glyph_index);
            if (status != FONT_ENGINE_OK)
                return status;
        }
        return FONT_ENGINE_OK;
    }
    if (type == 1u)
        return apply_single_lookup(plan, index, glyphs, *glyph_count);
    if (type == 4u)
        return fe_sfnt_gsub_apply_lookup(plan, index, glyphs, glyph_count, glyph_capacity);
    if (type == 5u) {
        if ((flags & (uint16_t)~0xff1fu) != 0u)
            return FONT_ENGINE_UNSUPPORTED;
        return fe_sfnt_gsub_apply_context_lookup(plan, index, glyphs, glyph_count, glyph_capacity);
    }
    if (type == 6u) {
        if ((flags & (uint16_t)~0xff1fu) != 0u)
            return FONT_ENGINE_UNSUPPORTED;
        return fe_sfnt_gsub_apply_context_lookup(plan, index, glyphs, glyph_count, glyph_capacity);
    }
    if (type == 8u) {
        return apply_reverse_lookup(plan, index, glyphs, *glyph_count);
    }
    if (type == 7u) {
        uint32_t sub;
        if (subcount == 0u || subcount > (plan->length - lookup - 6u) / 2u)
            return subcount == 0u ? FONT_ENGINE_UNSUPPORTED : FONT_ENGINE_INVALID_FONT;
        sub = lookup + u16(plan->bytes + lookup + 6u);
        if (!range(plan->length, sub, 8u) || u16(plan->bytes + sub) != 1u)
            return FONT_ENGINE_INVALID_FONT;
        if (u16(plan->bytes + sub + 2u) == 1u)
            return apply_single_lookup(plan, index, glyphs, *glyph_count);
        if (u16(plan->bytes + sub + 2u) == 2u) {
            uint32_t glyph_index = 0u;
            while (glyph_index < *glyph_count) {
                uint32_t added = 0u;
                FontEngineStatus status = fe_sfnt_gsub_apply_multiple_lookup_at(
                    plan, index, glyphs, glyph_count, glyph_capacity, glyph_index, &added);
                if (status != FONT_ENGINE_OK)
                    return status;
                glyph_index += added + 1u;
            }
            return FONT_ENGINE_OK;
        }
        if (u16(plan->bytes + sub + 2u) == 3u) {
            uint32_t glyph_index;
            for (glyph_index = 0u; glyph_index < *glyph_count; ++glyph_index) {
                FontEngineStatus status =
                    fe_sfnt_gsub_apply_alternate_lookup_at(plan, index, glyphs, *glyph_count, glyph_index);
                if (status != FONT_ENGINE_OK)
                    return status;
            }
            return FONT_ENGINE_OK;
        }
        if (u16(plan->bytes + sub + 2u) == 4u)
            return fe_sfnt_gsub_apply_lookup(plan, index, glyphs, glyph_count, glyph_capacity);
        if (u16(plan->bytes + sub + 2u) == 5u) {
            if ((flags & (uint16_t)~0xff1fu) != 0u)
                return FONT_ENGINE_UNSUPPORTED;
            return fe_sfnt_gsub_apply_context_lookup(plan, index, glyphs, glyph_count, glyph_capacity);
        }
        if (u16(plan->bytes + sub + 2u) == 6u) {
            if ((flags & (uint16_t)~0xff1fu) != 0u)
                return FONT_ENGINE_UNSUPPORTED;
            return fe_sfnt_gsub_apply_context_lookup(plan, index, glyphs, glyph_count, glyph_capacity);
        }
        if (u16(plan->bytes + sub + 2u) == 8u) {
            return apply_reverse_lookup(plan, index, glyphs, *glyph_count);
        }
    }
    return FONT_ENGINE_UNSUPPORTED;
}
