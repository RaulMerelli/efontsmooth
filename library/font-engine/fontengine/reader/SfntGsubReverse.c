#include "fontengine/reader/SfntGsub.h"

static uint16_t u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

static int relative_offset(const SfntGsubPlan *plan, uint32_t subtable, uint32_t field,
                           uint32_t *out_offset)
{
    uint16_t relative;
    if (!range(plan->length, field, 2u))
        return 0;
    relative = u16(plan->bytes + field);
    if (relative == 0u || relative > plan->length - subtable)
        return 0;
    *out_offset = subtable + relative;
    return 1;
}

static FontEngineStatus coverage_matches(const SfntGsubPlan *plan, uint32_t subtable, uint32_t offset,
                                            uint32_t glyph_id, int *out_matches)
{
    uint16_t coverage_index;
    uint32_t coverage;
    FontEngineStatus status;
    if (!relative_offset(plan, subtable, offset, &coverage))
        return FONT_ENGINE_INVALID_FONT;
    status = fe_sfnt_gsub_coverage_index(plan->bytes, plan->length, coverage, glyph_id, &coverage_index);
    if (status == FONT_ENGINE_NOT_FOUND) {
        *out_matches = 0;
        return FONT_ENGINE_OK;
    }
    *out_matches = status == FONT_ENGINE_OK;
    return status;
}

static FontEngineStatus apply_reverse_chain_single(const SfntGsubPlan *plan, uint32_t subtable,
                                                      FontEngineGlyph *glyphs, uint32_t glyph_count,
                                                      uint32_t target_index, uint16_t lookup_index,
                                                      int *out_matched)
{
    uint32_t coverage, backtrack_offsets, lookahead_count_offset, lookahead_offsets;
    uint32_t glyph_count_offset, substitutes_offset;
    uint16_t backtrack_count, lookahead_count, substitute_count;
    uint32_t at, index;
    if (plan == 0 || (glyph_count != 0u && glyphs == 0) ||
        (target_index != 0xffffffffu && target_index >= glyph_count))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_matched = 0;
    if (!range(plan->length, subtable, 6u))
        return FONT_ENGINE_INVALID_FONT;
    if (u16(plan->bytes + subtable) != 1u)
        return FONT_ENGINE_UNSUPPORTED;
    if (!relative_offset(plan, subtable, subtable + 2u, &coverage))
        return FONT_ENGINE_INVALID_FONT;
    backtrack_count = u16(plan->bytes + subtable + 4u);
    backtrack_offsets = subtable + 6u;
    if (backtrack_count > (plan->length - backtrack_offsets) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < backtrack_count; ++index) {
        uint32_t ignored;
        if (!relative_offset(plan, subtable, backtrack_offsets + index * 2u, &ignored))
            return FONT_ENGINE_INVALID_FONT;
    }
    lookahead_count_offset = backtrack_offsets + (uint32_t)backtrack_count * 2u;
    if (!range(plan->length, lookahead_count_offset, 2u))
        return FONT_ENGINE_INVALID_FONT;
    lookahead_count = u16(plan->bytes + lookahead_count_offset);
    lookahead_offsets = lookahead_count_offset + 2u;
    if (lookahead_count > (plan->length - lookahead_offsets) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < lookahead_count; ++index) {
        uint32_t ignored;
        if (!relative_offset(plan, subtable, lookahead_offsets + index * 2u, &ignored))
            return FONT_ENGINE_INVALID_FONT;
    }
    glyph_count_offset = lookahead_offsets + (uint32_t)lookahead_count * 2u;
    if (!range(plan->length, glyph_count_offset, 2u))
        return FONT_ENGINE_INVALID_FONT;
    substitute_count = u16(plan->bytes + glyph_count_offset);
    substitutes_offset = glyph_count_offset + 2u;
    if (substitute_count > (plan->length - substitutes_offset) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (at = target_index == 0xffffffffu ? glyph_count : target_index + 1u; at > 0u; --at) {
        uint32_t glyph_index = at - 1u;
        uint16_t coverage_index;
        uint32_t cursor = glyph_index;
        int matches = 1;
        FontEngineStatus status = fe_sfnt_gsub_coverage_index(
            plan->bytes, plan->length, coverage, glyphs[glyph_index].glyph_id, &coverage_index);
        if (status == FONT_ENGINE_NOT_FOUND) {
            if (target_index != 0xffffffffu)
                break;
            continue;
        }
        if (status != FONT_ENGINE_OK)
            return status;
        if (coverage_index >= substitute_count)
            return FONT_ENGINE_INVALID_FONT;
        for (index = 0u; index < backtrack_count; ++index) {
            int matched;
            int ignored = 0;
            do {
                if (cursor == 0u) {
                    matches = 0;
                    break;
                }
                --cursor;
                if (lookup_index != 0xffffu) {
                    status = fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[cursor].glyph_id,
                                                               &ignored);
                    if (status != FONT_ENGINE_OK)
                        return status;
                }
            } while (ignored);
            if (!matches)
                break;
            status = coverage_matches(plan, subtable, backtrack_offsets + index * 2u,
                                      glyphs[cursor].glyph_id, &matched);
            if (status != FONT_ENGINE_OK)
                return status;
            if (!matched) {
                matches = 0;
                break;
            }
        }
        cursor = glyph_index;
        for (index = 0u; matches && index < lookahead_count; ++index) {
            int matched, ignored = 0;
            do {
                ++cursor;
                if (cursor >= glyph_count) {
                    matches = 0;
                    break;
                }
                if (lookup_index != 0xffffu) {
                    status = fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[cursor].glyph_id,
                                                               &ignored);
                    if (status != FONT_ENGINE_OK)
                        return status;
                }
            } while (ignored);
            if (!matches)
                break;
            status = coverage_matches(plan, subtable, lookahead_offsets + index * 2u,
                                      glyphs[cursor].glyph_id, &matched);
            if (status != FONT_ENGINE_OK)
                return status;
            if (!matched) {
                matches = 0;
                break;
            }
        }
        if (matches) {
            glyphs[glyph_index].glyph_id = u16(plan->bytes + substitutes_offset + coverage_index * 2u);
            *out_matched = 1;
        }
        if (target_index != 0xffffffffu)
            break;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gsub_apply_reverse_chain_single(const SfntGsubPlan *plan, uint32_t subtable,
                                                             FontEngineGlyph *glyphs, uint32_t glyph_count)
{
    int matched;
    return apply_reverse_chain_single(plan, subtable, glyphs, glyph_count, 0xffffffffu, 0xffffu, &matched);
}

FontEngineStatus fe_sfnt_gsub_apply_reverse_chain_lookup_at(const SfntGsubPlan *plan,
                                                                uint16_t lookup_index,
                                                                FontEngineGlyph *glyphs,
                                                                uint32_t glyph_count, uint32_t glyph_index)
{
    uint32_t lookup, offset;
    uint16_t type, flags, subcount, index;
    if (plan == 0 || glyphs == 0 || glyph_index >= glyph_count || lookup_index >= plan->lookup_count ||
        !range(plan->length, plan->lookup_list_offset, 2u + (uint32_t)plan->lookup_count * 2u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    lookup = plan->lookup_list_offset +
             u16(plan->bytes + plan->lookup_list_offset + 2u + (uint32_t)lookup_index * 2u);
    if (!range(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    type = u16(plan->bytes + lookup);
    flags = u16(plan->bytes + lookup + 2u);
    subcount = u16(plan->bytes + lookup + 4u);
    if ((type != 8u && type != 7u) || (flags & (uint16_t)~0xff1fu) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (subcount > (plan->length - lookup - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    {
        int ignored;
        FontEngineStatus status =
            fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[glyph_index].glyph_id, &ignored);
        if (status != FONT_ENGINE_OK || ignored)
            return status;
    }
    offset = lookup + 6u;
    for (index = 0u; index < subcount; ++index) {
        uint32_t sub = lookup + u16(plan->bytes + offset + (uint32_t)index * 2u);
        int matched;
        FontEngineStatus status;
        if (type == 7u) {
            uint32_t extension_offset;
            if (!range(plan->length, sub, 8u) || u16(plan->bytes + sub) != 1u)
                return FONT_ENGINE_INVALID_FONT;
            if (u16(plan->bytes + sub + 2u) != 8u)
                return FONT_ENGINE_UNSUPPORTED;
            extension_offset = ((uint32_t)plan->bytes[sub + 4u] << 24) |
                               ((uint32_t)plan->bytes[sub + 5u] << 16) |
                               ((uint32_t)plan->bytes[sub + 6u] << 8) | plan->bytes[sub + 7u];
            if (extension_offset > plan->length - sub)
                return FONT_ENGINE_INVALID_FONT;
            sub += extension_offset;
        }
        status = apply_reverse_chain_single(plan, sub, glyphs, glyph_count, glyph_index, lookup_index, &matched);
        if (status != FONT_ENGINE_OK || matched)
            return status;
    }
    return FONT_ENGINE_OK;
}
