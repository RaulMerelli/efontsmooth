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

static FontEngineStatus match_rule(const SfntGsubPlan *plan, uint32_t subtable, uint32_t rule,
                                      FontEngineGlyph *glyphs, uint32_t *glyph_count, uint32_t at,
                                      uint32_t glyph_capacity, uint32_t class_def, int use_classes,
                                      uint32_t target_glyph_index, int *out_matched, uint16_t lookup_index,
                                      uint16_t nesting_depth, uint32_t *out_advance)
{
    uint16_t input_count, record_count, index;
    uint32_t record_offset, cursor;
    uint32_t *positions;
    *out_matched = 0;
    if (!range(plan->length, rule, 4u))
        return FONT_ENGINE_INVALID_FONT;
    input_count = u16(plan->bytes + rule);
    record_count = u16(plan->bytes + rule + 2u);
    if (input_count == 0 || at >= *glyph_count)
        return FONT_ENGINE_OK;
    record_offset = rule + 4u + (uint32_t)(input_count - 1u) * 2u;
    if (record_offset < rule || record_offset > plan->length ||
        record_count > (plan->length - record_offset) / 4u)
        return FONT_ENGINE_INVALID_FONT;
    {
        uint16_t lookup_flags;
        FontEngineStatus status = fe_sfnt_gsub_lookup_flags(plan, lookup_index, &lookup_flags);
        if (status != FONT_ENGINE_OK)
            return status;
        if ((lookup_flags & 0xff1eu) == 0) {
            if (input_count > *glyph_count - at ||
                (target_glyph_index != 0xffffffffu &&
                 (target_glyph_index < at || target_glyph_index - at >= input_count)))
                return FONT_ENGINE_OK;
            for (index = 1u; index < input_count; ++index) {
                uint16_t expected = u16(plan->bytes + rule + 4u + (uint32_t)(index - 1u) * 2u);
                if (use_classes) {
                    uint16_t actual;
                    status = fe_sfnt_gsub_class_value(plan, class_def, glyphs[at + index].glyph_id, &actual);
                    if (status != FONT_ENGINE_OK)
                        return status;
                    if (actual != expected)
                        return FONT_ENGINE_OK;
                } else if (glyphs[at + index].glyph_id != expected)
                    return FONT_ENGINE_OK;
            }
            *out_matched = 1;
            if (out_advance)
                *out_advance = input_count;
            return fe_sfnt_gsub_apply_records_depth_at(plan, record_offset, record_count, input_count,
                                                        glyphs, at, glyph_count, glyph_capacity,
                                                        target_glyph_index, nesting_depth);
        }
    }
    positions = (uint32_t *)malloc((size_t)input_count * sizeof(*positions));
    if (positions == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    positions[0] = at;
    cursor = at + 1u;
    for (index = 1u; index < input_count; ++index) {
        uint16_t expected = u16(plan->bytes + rule + 4u + (uint32_t)(index - 1u) * 2u);
        int ignored;
        while (cursor < *glyph_count) {
            FontEngineStatus status =
                fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[cursor].glyph_id, &ignored);
            if (status != FONT_ENGINE_OK) {
                free(positions);
                return status;
            }
            if (!ignored)
                break;
            ++cursor;
        }
        if (cursor >= *glyph_count) {
            free(positions);
            return FONT_ENGINE_OK;
        }
        positions[index] = cursor;
        if (use_classes) {
            uint16_t actual;
            FontEngineStatus status =
                fe_sfnt_gsub_class_value(plan, class_def, glyphs[cursor].glyph_id, &actual);
            if (status != FONT_ENGINE_OK) {
                free(positions);
                return status;
            }
            if (actual != expected) {
                free(positions);
                return FONT_ENGINE_OK;
            }
        } else if (glyphs[cursor].glyph_id != expected) {
            free(positions);
            return FONT_ENGINE_OK;
        }
        ++cursor;
    }
    if (target_glyph_index != 0xffffffffu) {
        int found = 0;
        for (index = 0u; index < input_count; ++index)
            if (positions[index] == target_glyph_index)
                found = 1;
        if (!found) {
            free(positions);
            return FONT_ENGINE_OK;
        }
    }
    *out_matched = 1;
    if (out_advance)
        *out_advance = positions[input_count - 1u] - at + 1u;
    {
        FontEngineStatus status = fe_sfnt_gsub_apply_records_mapped_depth_at(
            plan, record_offset, record_count, input_count, glyphs, at, positions, glyph_count,
            glyph_capacity, target_glyph_index, nesting_depth);
        free(positions);
        return status;
    }
}

static FontEngineStatus apply_rule_set(const SfntGsubPlan *plan, uint32_t subtable, uint32_t rule_set,
                                          FontEngineGlyph *glyphs, uint32_t *glyph_count, uint32_t at,
                                          uint32_t glyph_capacity, uint32_t class_def, int use_classes,
                                          uint32_t target_glyph_index, int *out_matched,
                                          uint16_t lookup_index, uint16_t nesting_depth,
                                          uint32_t *out_advance)
{
    uint16_t count, index;
    *out_matched = 0;
    if (!range(plan->length, rule_set, 2u))
        return FONT_ENGINE_INVALID_FONT;
    count = u16(plan->bytes + rule_set);
    if (count > (plan->length - rule_set - 2u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < count; ++index) {
        uint32_t relative = u16(plan->bytes + rule_set + 2u + (uint32_t)index * 2u);
        uint32_t rule;
        int matched;
        FontEngineStatus status;
        if (relative > plan->length - rule_set)
            return FONT_ENGINE_INVALID_FONT;
        rule = rule_set + relative;
        status =
            match_rule(plan, subtable, rule, glyphs, glyph_count, at, glyph_capacity, class_def, use_classes,
                       target_glyph_index, &matched, lookup_index, nesting_depth, out_advance);
        if (status != FONT_ENGINE_OK || matched) {
            *out_matched = matched;
            return status;
        }
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus apply_context_format1(const SfntGsubPlan *plan, uint32_t subtable,
                                                 FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                 uint32_t glyph_capacity, uint32_t target_glyph_index,
                                                 uint16_t lookup_index, uint16_t nesting_depth,
                                                 SfntGsubContextCursor *cursor)
{
    uint32_t coverage, set_offsets, at;
    uint16_t set_count;
    if (!range(plan->length, subtable, 6u))
        return FONT_ENGINE_INVALID_FONT;
    coverage = subtable + u16(plan->bytes + subtable + 2u);
    set_count = u16(plan->bytes + subtable + 4u);
    set_offsets = subtable + 6u;
    if (set_count > (plan->length - set_offsets) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (at = cursor ? cursor->start : 0u; at < *glyph_count && (!cursor || at == cursor->start); ++at) {
        uint16_t coverage_index;
        uint32_t relative, rule_set;
        int matched;
        int ignored;
        FontEngineStatus filter_status =
            fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[at].glyph_id, &ignored);
        FontEngineStatus status;
        if (filter_status != FONT_ENGINE_OK)
            return filter_status;
        if (ignored)
            continue;
        status = fe_sfnt_gsub_coverage_index(plan->bytes, plan->length, coverage, glyphs[at].glyph_id,
                                              &coverage_index);
        if (status == FONT_ENGINE_NOT_FOUND)
            continue;
        if (status != FONT_ENGINE_OK)
            return status;
        if (target_glyph_index != 0xffffffffu &&
            (target_glyph_index < at || target_glyph_index >= *glyph_count))
            continue;
        if (coverage_index >= set_count)
            return FONT_ENGINE_INVALID_FONT;
        relative = u16(plan->bytes + set_offsets + (uint32_t)coverage_index * 2u);
        if (relative == 0)
            continue;
        if (relative > plan->length - subtable)
            return FONT_ENGINE_INVALID_FONT;
        rule_set = subtable + relative;
        status = apply_rule_set(plan, subtable, rule_set, glyphs, glyph_count, at, glyph_capacity, 0u, 0,
                                target_glyph_index, &matched, lookup_index, nesting_depth,
                                cursor ? &cursor->advance : 0);
        if (status != FONT_ENGINE_OK)
            return status;
        if (matched && cursor) {
            cursor->matched = 1;
            return FONT_ENGINE_OK;
        }
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus apply_context_format2(const SfntGsubPlan *plan, uint32_t subtable,
                                                 FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                 uint32_t glyph_capacity, uint32_t target_glyph_index,
                                                 uint16_t lookup_index, uint16_t nesting_depth,
                                                 SfntGsubContextCursor *cursor)
{
    uint32_t coverage, class_def, set_offsets, at;
    uint16_t set_count;
    if (!range(plan->length, subtable, 8u))
        return FONT_ENGINE_INVALID_FONT;
    coverage = subtable + u16(plan->bytes + subtable + 2u);
    class_def = subtable + u16(plan->bytes + subtable + 4u);
    set_count = u16(plan->bytes + subtable + 6u);
    set_offsets = subtable + 8u;
    if (set_count > (plan->length - set_offsets) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (at = cursor ? cursor->start : 0u; at < *glyph_count && (!cursor || at == cursor->start); ++at) {
        uint16_t coverage_index, first_class;
        uint32_t relative, rule_set;
        int matched;
        int ignored;
        FontEngineStatus filter_status =
            fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[at].glyph_id, &ignored);
        FontEngineStatus status;
        if (filter_status != FONT_ENGINE_OK)
            return filter_status;
        if (ignored)
            continue;
        status = fe_sfnt_gsub_coverage_index(plan->bytes, plan->length, coverage, glyphs[at].glyph_id,
                                              &coverage_index);
        if (status == FONT_ENGINE_NOT_FOUND)
            continue;
        if (status != FONT_ENGINE_OK)
            return status;
        if (target_glyph_index != 0xffffffffu &&
            (target_glyph_index < at || target_glyph_index >= *glyph_count))
            continue;
        status = fe_sfnt_gsub_class_value(plan, class_def, glyphs[at].glyph_id, &first_class);
        if (status != FONT_ENGINE_OK)
            return status;
        if (first_class >= set_count)
            continue;
        relative = u16(plan->bytes + set_offsets + (uint32_t)first_class * 2u);
        if (relative == 0)
            continue;
        if (relative > plan->length - subtable)
            return FONT_ENGINE_INVALID_FONT;
        rule_set = subtable + relative;
        status = apply_rule_set(plan, subtable, rule_set, glyphs, glyph_count, at, glyph_capacity, class_def,
                                1, target_glyph_index, &matched, lookup_index, nesting_depth,
                                cursor ? &cursor->advance : 0);
        if (status != FONT_ENGINE_OK)
            return status;
        if (matched && cursor) {
            cursor->matched = 1;
            return FONT_ENGINE_OK;
        }
        if (matched && cursor) {
            cursor->matched = 1;
            return FONT_ENGINE_OK;
        }
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus apply_context_format3(const SfntGsubPlan *plan, uint32_t subtable,
                                                 FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                 uint32_t glyph_capacity, uint32_t target_glyph_index,
                                                 uint16_t lookup_index, uint16_t nesting_depth,
                                                 SfntGsubContextCursor *context_cursor)
{
    uint32_t coverage_offsets, record_offset, at;
    uint16_t input_count, record_count;
    uint16_t lookup_flags;
    if (!range(plan->length, subtable, 6u))
        return FONT_ENGINE_INVALID_FONT;
    input_count = u16(plan->bytes + subtable + 2u);
    record_count = u16(plan->bytes + subtable + 4u);
    coverage_offsets = subtable + 6u;
    if (input_count == 0 || input_count > (plan->length - coverage_offsets) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    record_offset = coverage_offsets + (uint32_t)input_count * 2u;
    if (record_count > (plan->length - record_offset) / 4u)
        return FONT_ENGINE_INVALID_FONT;
    {
        FontEngineStatus status = fe_sfnt_gsub_lookup_flags(plan, lookup_index, &lookup_flags);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    for (at = context_cursor ? context_cursor->start : 0u;
         at < *glyph_count && (!context_cursor || at == context_cursor->start); ++at) {
        uint32_t index;
        uint32_t cursor = at;
        uint32_t *positions;
        int matches = 1;
        int ignored;
        FontEngineStatus status;
        if ((lookup_flags & 0xff1eu) == 0) {
            if (input_count > *glyph_count - at ||
                (target_glyph_index != 0xffffffffu &&
                 (target_glyph_index < at || target_glyph_index - at >= input_count)))
                continue;
            for (index = 0u; index < input_count; ++index) {
                uint16_t coverage_index;
                uint32_t relative = u16(plan->bytes + coverage_offsets + index * 2u), coverage;
                FontEngineStatus status;
                if (relative > plan->length - subtable)
                    return FONT_ENGINE_INVALID_FONT;
                coverage = subtable + relative;
                status = fe_sfnt_gsub_coverage_index(plan->bytes, plan->length, coverage,
                                                      glyphs[at + index].glyph_id, &coverage_index);
                if (status == FONT_ENGINE_NOT_FOUND) {
                    matches = 0;
                    break;
                }
                if (status != FONT_ENGINE_OK)
                    return status;
            }
            if (matches) {
                FontEngineStatus status;
                if (context_cursor) {
                    context_cursor->matched = 1;
                    context_cursor->advance = input_count;
                }
                status = fe_sfnt_gsub_apply_records_depth_at(plan, record_offset, record_count, input_count,
                                                              glyphs, at, glyph_count, glyph_capacity,
                                                              target_glyph_index, nesting_depth);
                if (status != FONT_ENGINE_OK)
                    return status;
            }
            continue;
        }
        status = fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[at].glyph_id, &ignored);
        if (status != FONT_ENGINE_OK)
            return status;
        if (ignored)
            continue;
        positions = (uint32_t *)malloc((size_t)input_count * sizeof(*positions));
        if (positions == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        positions[0] = at;
        for (index = 0u; index < input_count; ++index) {
            uint16_t coverage_index;
            uint32_t relative = u16(plan->bytes + coverage_offsets + index * 2u), coverage;
            if (relative > plan->length - subtable) {
                free(positions);
                return FONT_ENGINE_INVALID_FONT;
            }
            if (index != 0u) {
                do {
                    ++cursor;
                    if (cursor >= *glyph_count) {
                        matches = 0;
                        break;
                    }
                    status = fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[cursor].glyph_id,
                                                                &ignored);
                    if (status != FONT_ENGINE_OK) {
                        free(positions);
                        return status;
                    }
                } while (ignored);
                if (!matches)
                    break;
                positions[index] = cursor;
            }
            coverage = subtable + relative;
            status = fe_sfnt_gsub_coverage_index(plan->bytes, plan->length, coverage,
                                                  glyphs[positions[index]].glyph_id, &coverage_index);
            if (status == FONT_ENGINE_NOT_FOUND) {
                matches = 0;
                break;
            } else if (status != FONT_ENGINE_OK) {
                free(positions);
                return status;
            }
        }
        if (matches && target_glyph_index != 0xffffffffu) {
            int found = 0;
            for (index = 0u; index < input_count; ++index)
                if (positions[index] == target_glyph_index)
                    found = 1;
            if (!found)
                matches = 0;
        }
        if (matches) {
            if (context_cursor) {
                context_cursor->matched = 1;
                context_cursor->advance = positions[input_count - 1u] - at + 1u;
            }
            status = fe_sfnt_gsub_apply_records_mapped_depth_at(
                plan, record_offset, record_count, input_count, glyphs, at, positions, glyph_count,
                glyph_capacity, target_glyph_index, nesting_depth);
            free(positions);
            if (status != FONT_ENGINE_OK)
                return status;
        } else
            free(positions);
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gsub_apply_context_subtable_depth_at(
    const SfntGsubPlan *plan, uint16_t lookup_index, uint16_t lookup_type, uint32_t subtable,
    FontEngineGlyph *glyphs, uint32_t *glyph_count, uint32_t glyph_capacity, uint32_t target_glyph_index,
    uint16_t nesting_depth, SfntGsubContextCursor *cursor)
{
    uint16_t format;
    if (plan == 0 || glyph_count == 0 || (*glyph_count != 0u && glyphs == 0) ||
        !range(plan->length, subtable, 2u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    format = u16(plan->bytes + subtable);
    if (lookup_type == 5u) {
        if (format == 1u)
            return apply_context_format1(plan, subtable, glyphs, glyph_count, glyph_capacity,
                                         target_glyph_index, lookup_index, nesting_depth, cursor);
        if (format == 2u)
            return apply_context_format2(plan, subtable, glyphs, glyph_count, glyph_capacity,
                                         target_glyph_index, lookup_index, nesting_depth, cursor);
        if (format == 3u)
            return apply_context_format3(plan, subtable, glyphs, glyph_count, glyph_capacity,
                                         target_glyph_index, lookup_index, nesting_depth, cursor);
        return FONT_ENGINE_UNSUPPORTED;
    }
    return FONT_ENGINE_UNSUPPORTED;
}

FontEngineStatus fe_sfnt_gsub_apply_context_subtable_at(const SfntGsubPlan *plan, uint16_t lookup_type,
                                                            uint32_t subtable, FontEngineGlyph *glyphs,
                                                            uint32_t *glyph_count, uint32_t glyph_capacity,
                                                            uint32_t target_glyph_index)
{
    return fe_sfnt_gsub_apply_context_subtable_depth_at(plan, 0u, lookup_type, subtable, glyphs, glyph_count,
                                                         glyph_capacity, target_glyph_index, 0u, 0);
}

FontEngineStatus fe_sfnt_gsub_apply_context_subtable(const SfntGsubPlan *plan, uint16_t lookup_type,
                                                         uint32_t subtable, FontEngineGlyph *glyphs,
                                                         uint32_t *glyph_count, uint32_t glyph_capacity)
{
    return fe_sfnt_gsub_apply_context_subtable_at(plan, lookup_type, subtable, glyphs, glyph_count,
                                                   glyph_capacity, 0xffffffffu);
}
