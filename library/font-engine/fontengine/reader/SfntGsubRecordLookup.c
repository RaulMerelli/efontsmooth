#include "fontengine/reader/SfntGsub.h"

static uint16_t u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

FontEngineStatus fe_sfnt_gsub_apply_record_lookup_depth_at(
    const SfntGsubPlan *plan, uint16_t lookup_index, FontEngineGlyph *glyphs, uint32_t *glyph_count,
    uint32_t glyph_capacity, uint32_t glyph_index, int32_t *out_delta, uint16_t nesting_depth)
{
    uint32_t lookup;
    uint16_t type;
    uint32_t removed = 0u, added = 0u;
    FontEngineStatus status;
    if (plan == 0 || glyphs == 0 || glyph_count == 0 || out_delta == 0 || glyph_index >= *glyph_count ||
        lookup_index >= plan->lookup_count ||
        !range(plan->length, plan->lookup_list_offset, 2u + (uint32_t)plan->lookup_count * 2u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_delta = 0;
    if (fe_sfnt_gsub_feature_value_at(plan, glyphs[glyph_index].cluster_start) == 0u)
        return FONT_ENGINE_OK;
    lookup = plan->lookup_list_offset +
             u16(plan->bytes + plan->lookup_list_offset + 2u + (uint32_t)lookup_index * 2u);
    if (!range(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    type = u16(plan->bytes + lookup);
    if (type == 5u || type == 6u) {
        uint32_t before = *glyph_count;
        if (nesting_depth >= plan->lookup_count)
            return FONT_ENGINE_UNSUPPORTED;
        status = fe_sfnt_gsub_apply_context_lookup_depth_at(plan, lookup_index, glyphs, glyph_count,
                                                             glyph_capacity, glyph_index,
                                                             (uint16_t)(nesting_depth + 1u));
        if (status == FONT_ENGINE_OK)
            *out_delta =
                *glyph_count >= before ? (int32_t)(*glyph_count - before) : -(int32_t)(before - *glyph_count);
        return status;
    }
    if (type == 2u) {
        status = fe_sfnt_gsub_apply_multiple_lookup_at(plan, lookup_index, glyphs, glyph_count,
                                                        glyph_capacity, glyph_index, &added);
        if (status == FONT_ENGINE_OK)
            *out_delta = (int32_t)added;
        return status;
    }
    if (type == 3u)
        return fe_sfnt_gsub_apply_alternate_lookup_at(plan, lookup_index, glyphs, *glyph_count, glyph_index);
    if (type == 1u)
        return fe_sfnt_gsub_apply_single_lookup_at(plan, lookup_index, glyphs, *glyph_count, glyph_index);
    if (type == 4u) {
        status = fe_sfnt_gsub_apply_ligature_lookup_at(plan, lookup_index, glyphs, glyph_count, glyph_index,
                                                        &removed);
        if (status == FONT_ENGINE_OK)
            *out_delta = -(int32_t)removed;
        return status;
    }
    if (type == 8u)
        return fe_sfnt_gsub_apply_reverse_chain_lookup_at(plan, lookup_index, glyphs, *glyph_count,
                                                           glyph_index);
    if (type == 7u) {
        uint32_t sub;
        uint16_t subcount, extension_type;
        if (!range(plan->length, lookup, 8u))
            return FONT_ENGINE_INVALID_FONT;
        subcount = u16(plan->bytes + lookup + 4u);
        if (subcount == 0u || subcount > (plan->length - lookup - 6u) / 2u)
            return subcount == 0u ? FONT_ENGINE_UNSUPPORTED : FONT_ENGINE_INVALID_FONT;
        sub = lookup + u16(plan->bytes + lookup + 6u);
        if (!range(plan->length, sub, 8u) || u16(plan->bytes + sub) != 1u)
            return FONT_ENGINE_INVALID_FONT;
        extension_type = u16(plan->bytes + sub + 2u);
        if (extension_type == 5u || extension_type == 6u) {
            uint32_t before = *glyph_count;
            if (nesting_depth >= plan->lookup_count)
                return FONT_ENGINE_UNSUPPORTED;
            status = fe_sfnt_gsub_apply_context_lookup_depth_at(plan, lookup_index, glyphs, glyph_count,
                                                                 glyph_capacity, glyph_index,
                                                                 (uint16_t)(nesting_depth + 1u));
            if (status == FONT_ENGINE_OK)
                *out_delta = *glyph_count >= before ? (int32_t)(*glyph_count - before)
                                                    : -(int32_t)(before - *glyph_count);
            return status;
        }
        if (extension_type != 1u && extension_type != 2u && extension_type != 3u && extension_type != 4u &&
            extension_type != 8u)
            return FONT_ENGINE_UNSUPPORTED;
        {
            uint32_t extension_offset = ((uint32_t)plan->bytes[sub + 4u] << 24) |
                                        ((uint32_t)plan->bytes[sub + 5u] << 16) |
                                        ((uint32_t)plan->bytes[sub + 6u] << 8) | plan->bytes[sub + 7u];
            if (extension_offset > plan->length - sub)
                return FONT_ENGINE_INVALID_FONT;
        }
        if (extension_type == 1u)
            return fe_sfnt_gsub_apply_single_lookup_at(plan, lookup_index, glyphs, *glyph_count,
                                                        glyph_index);
        if (extension_type == 3u)
            return fe_sfnt_gsub_apply_alternate_lookup_at(plan, lookup_index, glyphs, *glyph_count,
                                                           glyph_index);
        if (extension_type == 2u) {
            status = fe_sfnt_gsub_apply_multiple_lookup_at(plan, lookup_index, glyphs, glyph_count,
                                                            glyph_capacity, glyph_index, &added);
            if (status == FONT_ENGINE_OK)
                *out_delta = (int32_t)added;
            return status;
        }
        if (extension_type == 8u)
            return fe_sfnt_gsub_apply_reverse_chain_lookup_at(plan, lookup_index, glyphs, *glyph_count,
                                                               glyph_index);
        status = fe_sfnt_gsub_apply_ligature_lookup_at(plan, lookup_index, glyphs, glyph_count, glyph_index,
                                                        &removed);
        if (status == FONT_ENGINE_OK)
            *out_delta = -(int32_t)removed;
        return status;
    }
    return FONT_ENGINE_UNSUPPORTED;
}

FontEngineStatus fe_sfnt_gsub_apply_record_lookup_at(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                         FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                         uint32_t glyph_capacity, uint32_t glyph_index,
                                                         int32_t *out_delta)
{
    return fe_sfnt_gsub_apply_record_lookup_depth_at(plan, lookup_index, glyphs, glyph_count, glyph_capacity,
                                                      glyph_index, out_delta, 0u);
}
