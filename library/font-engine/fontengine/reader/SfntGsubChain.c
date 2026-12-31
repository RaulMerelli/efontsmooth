#include "fontengine/reader/SfntGsub.h"

#include <stdlib.h>

static uint16_t u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

static int required_offset(const SfntGsubPlan *plan, uint32_t base, uint16_t relative,
                           uint32_t *out_offset)
{
    if (relative == 0u || base > plan->length || relative > plan->length - base)
        return 0;
    *out_offset = base + relative;
    return 1;
}

static FontEngineStatus expected_value(const SfntGsubPlan *plan, uint32_t class_def, uint32_t glyph_id,
                                          uint16_t expected, int use_classes, int *out_matches)
{
    uint16_t actual = (uint16_t)glyph_id;
    FontEngineStatus status;
    if (use_classes) {
        status = fe_sfnt_gsub_class_value(plan, class_def, glyph_id, &actual);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    *out_matches = actual == expected;
    return FONT_ENGINE_OK;
}

static FontEngineStatus
match_chain_rule(const SfntGsubPlan *plan, uint32_t rule, FontEngineGlyph *glyphs,
                 uint32_t *glyph_count, uint32_t at, uint32_t glyph_capacity, uint32_t backtrack_class,
                 uint32_t input_class, uint32_t lookahead_class, int use_classes, uint32_t target_glyph_index,
                 int *out_matched, uint16_t lookup_index, uint16_t nesting_depth, uint32_t *out_advance)
{
    uint32_t backtrack_values, input_count_offset, input_values;
    uint32_t lookahead_count_offset, lookahead_values, record_count_offset;
    uint32_t cursor, *positions;
    uint16_t backtrack_count, input_count, lookahead_count, record_count, index;
    int matches = 1;
    FontEngineStatus status = FONT_ENGINE_OK;
    if (!range(plan->length, rule, 2u))
        return FONT_ENGINE_INVALID_FONT;
    backtrack_count = u16(plan->bytes + rule);
    backtrack_values = rule + 2u;
    if (backtrack_count > (plan->length - backtrack_values) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    input_count_offset = backtrack_values + (uint32_t)backtrack_count * 2u;
    if (!range(plan->length, input_count_offset, 2u))
        return FONT_ENGINE_INVALID_FONT;
    input_count = u16(plan->bytes + input_count_offset);
    input_values = input_count_offset + 2u;
    if (input_count == 0u || input_count - 1u > (plan->length - input_values) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    lookahead_count_offset = input_values + (uint32_t)(input_count - 1u) * 2u;
    if (!range(plan->length, lookahead_count_offset, 2u))
        return FONT_ENGINE_INVALID_FONT;
    lookahead_count = u16(plan->bytes + lookahead_count_offset);
    lookahead_values = lookahead_count_offset + 2u;
    if (lookahead_count > (plan->length - lookahead_values) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    record_count_offset = lookahead_values + (uint32_t)lookahead_count * 2u;
    if (!range(plan->length, record_count_offset, 2u))
        return FONT_ENGINE_INVALID_FONT;
    record_count = u16(plan->bytes + record_count_offset);
    if (record_count > (plan->length - record_count_offset - 2u) / 4u)
        return FONT_ENGINE_INVALID_FONT;
    *out_matched = 0;
    if (at >= *glyph_count)
        return FONT_ENGINE_OK;
    {
        uint16_t lookup_flags;
        status = fe_sfnt_gsub_lookup_flags(plan, lookup_index, &lookup_flags);
        if (status != FONT_ENGINE_OK)
            return status;
        if ((lookup_flags & 0xff1eu) == 0u) {
            if (at < backtrack_count || input_count > *glyph_count - at ||
                lookahead_count > *glyph_count - at - input_count ||
                (target_glyph_index != 0xffffffffu &&
                 (target_glyph_index < at || target_glyph_index - at >= input_count)))
                return FONT_ENGINE_OK;
            for (index = 0u; index < backtrack_count; ++index) {
                int equal;
                status = expected_value(plan, backtrack_class, glyphs[at - index - 1u].glyph_id,
                                        u16(plan->bytes + backtrack_values + (uint32_t)index * 2u),
                                        use_classes, &equal);
                if (status != FONT_ENGINE_OK || !equal)
                    return status;
            }
            for (index = 1u; index < input_count; ++index) {
                int equal;
                status = expected_value(plan, input_class, glyphs[at + index].glyph_id,
                                        u16(plan->bytes + input_values + (uint32_t)(index - 1u) * 2u),
                                        use_classes, &equal);
                if (status != FONT_ENGINE_OK || !equal)
                    return status;
            }
            for (index = 0u; index < lookahead_count; ++index) {
                int equal;
                status = expected_value(plan, lookahead_class, glyphs[at + input_count + index].glyph_id,
                                        u16(plan->bytes + lookahead_values + (uint32_t)index * 2u),
                                        use_classes, &equal);
                if (status != FONT_ENGINE_OK || !equal)
                    return status;
            }
            *out_matched = 1;
            if (out_advance)
                *out_advance = input_count;
            return fe_sfnt_gsub_apply_records_depth_at(plan, record_count_offset + 2u, record_count,
                                                        input_count, glyphs, at, glyph_count, glyph_capacity,
                                                        target_glyph_index, nesting_depth);
        }
    }
    positions = (uint32_t *)malloc((size_t)input_count * sizeof(*positions));
    if (positions == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    positions[0] = at;
    cursor = at;
    for (index = 0u; index < backtrack_count; ++index) {
        int equal;
        int ignored, found = 0;
        while (cursor != 0u) {
            --cursor;
            status =
                fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[cursor].glyph_id, &ignored);
            if (status != FONT_ENGINE_OK)
                goto done;
            if (!ignored) {
                found = 1;
                break;
            }
        }
        if (!found) {
            matches = 0;
            break;
        }
        status =
            expected_value(plan, backtrack_class, glyphs[cursor].glyph_id,
                           u16(plan->bytes + backtrack_values + (uint32_t)index * 2u), use_classes, &equal);
        if (status != FONT_ENGINE_OK)
            goto done;
        if (!equal) {
            matches = 0;
            break;
        }
    }
    for (index = 1u; matches && index < input_count; ++index) {
        int equal;
        int ignored;
        cursor = positions[index - 1u] + 1u;
        while (cursor < *glyph_count) {
            status =
                fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[cursor].glyph_id, &ignored);
            if (status != FONT_ENGINE_OK)
                goto done;
            if (!ignored)
                break;
            ++cursor;
        }
        if (cursor >= *glyph_count) {
            matches = 0;
            break;
        }
        positions[index] = cursor;
        status = expected_value(plan, input_class, glyphs[cursor].glyph_id,
                                u16(plan->bytes + input_values + (uint32_t)(index - 1u) * 2u), use_classes,
                                &equal);
        if (status != FONT_ENGINE_OK)
            goto done;
        matches = equal;
    }
    cursor = positions[input_count - 1u] + 1u;
    for (index = 0u; matches && index < lookahead_count; ++index) {
        int equal;
        int ignored;
        while (cursor < *glyph_count) {
            status =
                fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[cursor].glyph_id, &ignored);
            if (status != FONT_ENGINE_OK)
                goto done;
            if (!ignored)
                break;
            ++cursor;
        }
        if (cursor >= *glyph_count) {
            matches = 0;
            break;
        }
        status =
            expected_value(plan, lookahead_class, glyphs[cursor].glyph_id,
                           u16(plan->bytes + lookahead_values + (uint32_t)index * 2u), use_classes, &equal);
        if (status != FONT_ENGINE_OK)
            goto done;
        matches = equal;
        ++cursor;
    }
    if (matches && target_glyph_index != 0xffffffffu) {
        int found = 0;
        for (index = 0u; index < input_count; ++index)
            if (positions[index] == target_glyph_index)
                found = 1;
        matches = found;
    }
    if (matches) {
        *out_matched = 1;
        if (out_advance)
            *out_advance = positions[input_count - 1u] - at + 1u;
        status = fe_sfnt_gsub_apply_records_mapped_depth_at(
            plan, record_count_offset + 2u, record_count, input_count, glyphs, at, positions, glyph_count,
            glyph_capacity, target_glyph_index, nesting_depth);
    }
done:
    free(positions);
    return status;
}

static FontEngineStatus apply_chain_format1(const SfntGsubPlan *plan, uint32_t subtable,
                                               FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                               uint32_t glyph_capacity, uint32_t target_glyph_index,
                                               uint16_t lookup_index, uint16_t nesting_depth,
                                               SfntGsubContextCursor *cursor)
{
    uint32_t coverage, set_offsets, at;
    uint16_t set_count;
    if (!range(plan->length, subtable, 6u))
        return FONT_ENGINE_INVALID_FONT;
    if (!required_offset(plan, subtable, u16(plan->bytes + subtable + 2u), &coverage))
        return FONT_ENGINE_INVALID_FONT;
    set_count = u16(plan->bytes + subtable + 4u);
    set_offsets = subtable + 6u;
    if (set_count > (plan->length - set_offsets) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (at = cursor ? cursor->start : 0u; at < *glyph_count && (!cursor || at == cursor->start); ++at) {
        uint16_t coverage_index, rule_count, index;
        uint32_t relative, rule_set;
        int ignored;
        FontEngineStatus status =
            fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[at].glyph_id, &ignored);
        if (status != FONT_ENGINE_OK)
            return status;
        if (ignored)
            continue;
        status = fe_sfnt_gsub_coverage_index(plan->bytes, plan->length, coverage, glyphs[at].glyph_id,
                                              &coverage_index);
        if (status == FONT_ENGINE_NOT_FOUND)
            continue;
        if (status != FONT_ENGINE_OK)
            return status;
        if (coverage_index >= set_count)
            return FONT_ENGINE_INVALID_FONT;
        relative = u16(plan->bytes + set_offsets + (uint32_t)coverage_index * 2u);
        if (relative == 0u)
            continue;
        if (relative > plan->length - subtable)
            return FONT_ENGINE_INVALID_FONT;
        rule_set = subtable + relative;
        if (!range(plan->length, rule_set, 2u))
            return FONT_ENGINE_INVALID_FONT;
        rule_count = u16(plan->bytes + rule_set);
        if (rule_count > (plan->length - rule_set - 2u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        for (index = 0u; index < rule_count; ++index) {
            uint32_t rule_relative = u16(plan->bytes + rule_set + 2u + (uint32_t)index * 2u);
            uint32_t rule;
            int matched;
            if (!required_offset(plan, rule_set, (uint16_t)rule_relative, &rule))
                return FONT_ENGINE_INVALID_FONT;
            status = match_chain_rule(plan, rule, glyphs, glyph_count, at, glyph_capacity, 0u, 0u, 0u, 0,
                                      target_glyph_index, &matched, lookup_index, nesting_depth,
                                      cursor ? &cursor->advance : 0);
            if (status != FONT_ENGINE_OK)
                return status;
            if (matched) {
                if (cursor) {
                    cursor->matched = 1;
                    return FONT_ENGINE_OK;
                }
                if (target_glyph_index != 0xffffffffu)
                    return FONT_ENGINE_OK;
                break;
            }
        }
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus apply_chain_format2(const SfntGsubPlan *plan, uint32_t subtable,
                                               FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                               uint32_t glyph_capacity, uint32_t target_glyph_index,
                                               uint16_t lookup_index, uint16_t nesting_depth,
                                               SfntGsubContextCursor *cursor)
{
    uint32_t coverage, backtrack_class, input_class, lookahead_class, set_offsets, at;
    uint16_t set_count;
    if (!range(plan->length, subtable, 12u))
        return FONT_ENGINE_INVALID_FONT;
    if (!required_offset(plan, subtable, u16(plan->bytes + subtable + 2u), &coverage) ||
        !required_offset(plan, subtable, u16(plan->bytes + subtable + 4u), &backtrack_class) ||
        !required_offset(plan, subtable, u16(plan->bytes + subtable + 6u), &input_class) ||
        !required_offset(plan, subtable, u16(plan->bytes + subtable + 8u), &lookahead_class))
        return FONT_ENGINE_INVALID_FONT;
    set_count = u16(plan->bytes + subtable + 10u);
    set_offsets = subtable + 12u;
    if (set_count > (plan->length - set_offsets) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (at = cursor ? cursor->start : 0u; at < *glyph_count && (!cursor || at == cursor->start); ++at) {
        uint16_t coverage_index, first_class, rule_count, index;
        uint32_t relative, rule_set;
        int ignored;
        FontEngineStatus status =
            fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[at].glyph_id, &ignored);
        if (status != FONT_ENGINE_OK)
            return status;
        if (ignored)
            continue;
        status = fe_sfnt_gsub_coverage_index(plan->bytes, plan->length, coverage, glyphs[at].glyph_id,
                                              &coverage_index);
        if (status == FONT_ENGINE_NOT_FOUND)
            continue;
        if (status != FONT_ENGINE_OK)
            return status;
        status = fe_sfnt_gsub_class_value(plan, input_class, glyphs[at].glyph_id, &first_class);
        if (status != FONT_ENGINE_OK)
            return status;
        if (first_class >= set_count)
            continue;
        relative = u16(plan->bytes + set_offsets + (uint32_t)first_class * 2u);
        if (relative == 0u)
            continue;
        if (relative > plan->length - subtable)
            return FONT_ENGINE_INVALID_FONT;
        rule_set = subtable + relative;
        if (!range(plan->length, rule_set, 2u))
            return FONT_ENGINE_INVALID_FONT;
        rule_count = u16(plan->bytes + rule_set);
        if (rule_count > (plan->length - rule_set - 2u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        for (index = 0u; index < rule_count; ++index) {
            uint32_t rule_relative = u16(plan->bytes + rule_set + 2u + (uint32_t)index * 2u);
            uint32_t rule;
            int matched;
            if (!required_offset(plan, rule_set, (uint16_t)rule_relative, &rule))
                return FONT_ENGINE_INVALID_FONT;
            status = match_chain_rule(plan, rule, glyphs, glyph_count, at, glyph_capacity, backtrack_class,
                                      input_class, lookahead_class, 1, target_glyph_index, &matched,
                                      lookup_index, nesting_depth, cursor ? &cursor->advance : 0);
            if (status != FONT_ENGINE_OK)
                return status;
            if (matched) {
                if (cursor) {
                    cursor->matched = 1;
                    return FONT_ENGINE_OK;
                }
                if (target_glyph_index != 0xffffffffu)
                    return FONT_ENGINE_OK;
                break;
            }
        }
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gsub_apply_chain_context_subtable_depth_at(
    const SfntGsubPlan *plan, uint16_t lookup_index, uint32_t subtable, FontEngineGlyph *glyphs,
    uint32_t *glyph_count, uint32_t glyph_capacity, uint32_t target_glyph_index, uint16_t nesting_depth,
    SfntGsubContextCursor *cursor)
{
    uint16_t format;
    if (plan == 0 || glyph_count == 0 || (*glyph_count != 0u && glyphs == 0) ||
        !range(plan->length, subtable, 2u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    format = u16(plan->bytes + subtable);
    if (format == 1u)
        return apply_chain_format1(plan, subtable, glyphs, glyph_count, glyph_capacity, target_glyph_index,
                                   lookup_index, nesting_depth, cursor);
    if (format == 2u)
        return apply_chain_format2(plan, subtable, glyphs, glyph_count, glyph_capacity, target_glyph_index,
                                   lookup_index, nesting_depth, cursor);
    if (format == 3u)
        return fe_sfnt_gsub_apply_chain_format3(plan, subtable, glyphs, glyph_count, glyph_capacity,
                                                 target_glyph_index, lookup_index, nesting_depth, cursor);
    return FONT_ENGINE_UNSUPPORTED;
}

FontEngineStatus
fe_sfnt_gsub_apply_chain_context_subtable_at(const SfntGsubPlan *plan, uint32_t subtable,
                                              FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                              uint32_t glyph_capacity, uint32_t target_glyph_index)
{
    return fe_sfnt_gsub_apply_chain_context_subtable_depth_at(plan, 0u, subtable, glyphs, glyph_count,
                                                               glyph_capacity, target_glyph_index, 0u, 0);
}

FontEngineStatus fe_sfnt_gsub_apply_chain_context_subtable(const SfntGsubPlan *plan, uint32_t subtable,
                                                               FontEngineGlyph *glyphs,
                                                               uint32_t *glyph_count, uint32_t glyph_capacity)
{
    return fe_sfnt_gsub_apply_chain_context_subtable_at(plan, subtable, glyphs, glyph_count, glyph_capacity,
                                                         0xffffffffu);
}
