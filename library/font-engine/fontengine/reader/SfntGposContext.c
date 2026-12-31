#include "fontengine/reader/SfntGposNested.h"
#include "fontengine/reader/SfntGposFlags.h"

#include <stdlib.h>

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int has_bytes(uint32_t length, uint32_t offset, uint32_t count)
{
    return offset <= length && count <= length - offset;
}

static uint32_t context_position(const uint32_t *positions, uint32_t base, uint32_t index)
{
    return positions != 0 ? positions[index] : base + index;
}
static FontEngineStatus apply_context_rule(const SfntGposPlan *plan, uint32_t rule,
                                              const uint32_t *positions, uint32_t position_base,
                                              uint32_t position_count, const FontEngineGlyph *glyphs,
                                              uint32_t glyph_count, uint32_t class_def, int use_classes,
                                              SfntGposGlyphAdjustment *adjustments,
                                              SfntGposDeferredActions *deferred_actions, int *out_matched)
{
    uint16_t input_count, record_count, index;
    uint32_t records;
    *out_matched = 0;
    if (!has_bytes(plan->length, rule, 4u))
        return FONT_ENGINE_INVALID_FONT;
    input_count = read_be16(plan->bytes + rule);
    record_count = read_be16(plan->bytes + rule + 2u);
    if (input_count == 0u)
        return FONT_ENGINE_INVALID_FONT;
    records = rule + 4u + (uint32_t)(input_count - 1u) * 2u;
    if (records < rule || !has_bytes(plan->length, records, (uint32_t)record_count * 4u))
        return FONT_ENGINE_INVALID_FONT;
    if (input_count > position_count)
        return FONT_ENGINE_OK;
    for (index = 1u; index < input_count; ++index) {
        uint16_t expected = read_be16(plan->bytes + rule + 4u + (uint32_t)(index - 1u) * 2u);
        if (use_classes) {
            uint16_t actual;
            FontEngineStatus status = fe_sfnt_gpos_class_value(
                plan, class_def, glyphs[context_position(positions, position_base, index)].glyph_id, &actual);
            if (status != FONT_ENGINE_OK)
                return status;
            if (actual != expected)
                return FONT_ENGINE_OK;
        } else if (glyphs[context_position(positions, position_base, index)].glyph_id != expected) {
            return FONT_ENGINE_OK;
        }
    }
    *out_matched = 1;
    if (positions != 0)
        return fe_sfnt_gpos_apply_position_records_mapped(plan, records, record_count, input_count,
                                                           positions, glyphs, glyph_count, adjustments,
                                                           deferred_actions);
    return fe_sfnt_gpos_apply_position_records(plan, records, record_count, input_count, position_base,
                                                glyphs, glyph_count, adjustments, deferred_actions);
}

static FontEngineStatus apply_context_rule_set(const SfntGposPlan *plan, uint32_t rule_set,
                                                  const uint32_t *positions, uint32_t position_base,
                                                  uint32_t position_count, const FontEngineGlyph *glyphs,
                                                  uint32_t glyph_count, uint32_t class_def, int use_classes,
                                                  SfntGposGlyphAdjustment *adjustments,
                                                  SfntGposDeferredActions *deferred_actions,
                                                  int *out_matched)
{
    uint16_t count, index;
    if (!has_bytes(plan->length, rule_set, 2u))
        return FONT_ENGINE_INVALID_FONT;
    count = read_be16(plan->bytes + rule_set);
    if (count > (plan->length - rule_set - 2u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < count; ++index) {
        uint32_t relative = read_be16(plan->bytes + rule_set + 2u + (uint32_t)index * 2u);
        int matched;
        FontEngineStatus status;
        if (relative > plan->length - rule_set)
            return FONT_ENGINE_INVALID_FONT;
        status =
            apply_context_rule(plan, rule_set + relative, positions, position_base, position_count, glyphs,
                               glyph_count, class_def, use_classes, adjustments, deferred_actions, &matched);
        if (status != FONT_ENGINE_OK || matched) {
            *out_matched = matched;
            return status;
        }
    }
    *out_matched = 0;
    return FONT_ENGINE_OK;
}

static FontEngineStatus apply_context_format_one_or_two(
    const SfntGposPlan *plan, uint32_t subtable, const uint32_t *positions, uint32_t position_base,
    uint32_t position_count, const FontEngineGlyph *glyphs, uint32_t glyph_count, int use_classes,
    SfntGposGlyphAdjustment *adjustments, SfntGposDeferredActions *deferred_actions, int *out_matched)
{
    uint32_t coverage, class_def = 0u, set_offsets;
    uint16_t set_count, first_class = 0u, coverage_glyph_index;
    uint32_t header_size = use_classes != 0 ? 8u : 6u;
    uint32_t set_index, relative;
    FontEngineStatus status;
    *out_matched = 0;
    if (!has_bytes(plan->length, subtable, header_size))
        return FONT_ENGINE_INVALID_FONT;
    coverage = subtable + read_be16(plan->bytes + subtable + 2u);
    if (use_classes != 0) {
        class_def = subtable + read_be16(plan->bytes + subtable + 4u);
        set_count = read_be16(plan->bytes + subtable + 6u);
        set_offsets = subtable + 8u;
    } else {
        set_count = read_be16(plan->bytes + subtable + 4u);
        set_offsets = subtable + 6u;
    }
    if (set_count > (plan->length - set_offsets) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    status = fe_sfnt_gpos_coverage_index(plan, coverage,
                                          glyphs[context_position(positions, position_base, 0u)].glyph_id,
                                          &coverage_glyph_index);
    if (status == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        return status;
    if (use_classes != 0) {
        status = fe_sfnt_gpos_class_value(
            plan, class_def, glyphs[context_position(positions, position_base, 0u)].glyph_id, &first_class);
        if (status != FONT_ENGINE_OK)
            return status;
        set_index = first_class;
    } else {
        set_index = coverage_glyph_index;
    }
    if (set_index >= set_count)
        return FONT_ENGINE_OK;
    relative = read_be16(plan->bytes + set_offsets + set_index * 2u);
    if (relative == 0u)
        return FONT_ENGINE_OK;
    if (relative > plan->length - subtable)
        return FONT_ENGINE_INVALID_FONT;
    return apply_context_rule_set(plan, subtable + relative, positions, position_base, position_count, glyphs,
                                  glyph_count, class_def, use_classes, adjustments, deferred_actions,
                                  out_matched);
}

static FontEngineStatus apply_context_position_rule_format(
    const SfntGposPlan *plan, uint32_t subtable, const uint32_t *positions, uint32_t position_base,
    uint32_t position_count, const FontEngineGlyph *glyphs, uint32_t glyph_count, uint16_t format,
    SfntGposGlyphAdjustment *adjustments, SfntGposDeferredActions *deferred_actions, int *out_matched)
{
    if (format == 1u || format == 2u)
        return apply_context_format_one_or_two(plan, subtable, positions, position_base, position_count,
                                               glyphs, glyph_count, format == 2u, adjustments,
                                               deferred_actions, out_matched);
    return FONT_ENGINE_UNSUPPORTED;
}

FontEngineStatus fe_sfnt_gpos_apply_context_format(const SfntGposPlan *plan, uint32_t subtable,
                                                       const FontEngineGlyph *glyphs, uint32_t glyph_count,
                                                       uint32_t start, uint16_t lookup_index,
                                                       SfntGposGlyphAdjustment *adjustments,
                                                       SfntGposDeferredActions *deferred_actions,
                                                       int *out_matched)
{
    uint32_t glyph_count_in_rule, record_count, index, records, coverages, position_count = 0u, lookup;
    uint32_t *positions = 0;
    uint16_t format, lookup_flags;
    int matched = 1;
    FontEngineStatus status;
    if (plan == 0 || glyphs == 0 || adjustments == 0 || out_matched == 0 || start >= glyph_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_matched = 0;
    if (lookup_index >= plan->lookup_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    lookup = plan->lookup_list_offset +
             read_be16(plan->bytes + plan->lookup_list_offset + 2u + (uint32_t)lookup_index * 2u);
    if (!has_bytes(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    lookup_flags = read_be16(plan->bytes + lookup + 2u);
    if ((lookup_flags & 0xff1eu) == 0u) {
        position_count = glyph_count - start;
    } else {
        positions = (uint32_t *)malloc((size_t)(glyph_count - start) * sizeof(*positions));
        if (positions == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        for (index = start; index < glyph_count; ++index) {
            int ignored;
            status = fe_sfnt_gpos_lookup_ignores_glyph(plan, lookup_index, glyphs[index].glyph_id, &ignored);
            if (status != FONT_ENGINE_OK) {
                free(positions);
                return status;
            }
            if (ignored == 0)
                positions[position_count++] = index;
        }
    }
    if (position_count == 0u || context_position(positions, start, 0u) != start) {
        free(positions);
        return FONT_ENGINE_OK;
    }
    if (!has_bytes(plan->length, subtable, 2u)) {
        free(positions);
        return FONT_ENGINE_INVALID_FONT;
    }
    format = read_be16(plan->bytes + subtable);
    if (format != 1u && format != 2u && format != 3u) {
        free(positions);
        return FONT_ENGINE_UNSUPPORTED;
    }
    if (format == 1u || format == 2u) {
        status = apply_context_position_rule_format(plan, subtable, positions, start, position_count, glyphs,
                                                    glyph_count, format, adjustments, deferred_actions,
                                                    out_matched);
        free(positions);
        return status;
    }
    if (!has_bytes(plan->length, subtable, 6u)) {
        free(positions);
        return FONT_ENGINE_INVALID_FONT;
    }
    glyph_count_in_rule = read_be16(plan->bytes + subtable + 2u);
    record_count = read_be16(plan->bytes + subtable + 4u);
    if (glyph_count_in_rule == 0u || glyph_count_in_rule > (plan->length - subtable - 6u) / 2u) {
        free(positions);
        return FONT_ENGINE_INVALID_FONT;
    }
    coverages = subtable + 6u;
    records = coverages + glyph_count_in_rule * 2u;
    if (!has_bytes(plan->length, records, record_count * 4u)) {
        free(positions);
        return FONT_ENGINE_INVALID_FONT;
    }
    for (index = 0u; index < glyph_count_in_rule; ++index) {
        uint32_t coverage_offset = read_be16(plan->bytes + coverages + index * 2u);
        uint16_t ignored_index;
        if (coverage_offset > plan->length - subtable) {
            free(positions);
            return FONT_ENGINE_INVALID_FONT;
        }
        if (index >= position_count) {
            matched = 0;
            continue;
        }
        status = fe_sfnt_gpos_coverage_index(plan, subtable + coverage_offset,
                                              glyphs[context_position(positions, start, index)].glyph_id,
                                              &ignored_index);
        if (status == FONT_ENGINE_NOT_FOUND) {
            matched = 0;
            continue;
        }
        if (status != FONT_ENGINE_OK) {
            free(positions);
            return status;
        }
    }
    *out_matched = matched;
    for (index = 0u; index < record_count; ++index) {
        if ((uint32_t)read_be16(plan->bytes + records + index * 4u) >= glyph_count_in_rule ||
            read_be16(plan->bytes + records + index * 4u + 2u) >= plan->lookup_count) {
            free(positions);
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    if (!matched) {
        free(positions);
        return FONT_ENGINE_OK;
    }
    for (index = 0u; index < record_count; ++index) {
        uint16_t sequence_index = read_be16(plan->bytes + records + index * 4u);
        uint16_t nested_index = read_be16(plan->bytes + records + index * 4u + 2u);
        status = fe_sfnt_gpos_apply_nested_lookup(plan, nested_index,
                                                   context_position(positions, start, sequence_index), glyphs,
                                                   glyph_count, adjustments, deferred_actions);
        if (status != FONT_ENGINE_OK) {
            free(positions);
            return status;
        }
    }
    free(positions);
    return FONT_ENGINE_OK;
}
