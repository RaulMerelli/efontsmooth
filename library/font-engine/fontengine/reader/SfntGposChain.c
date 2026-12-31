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

static uint32_t chain_position(const uint32_t *positions, uint32_t index)
{
    return positions != 0 ? positions[index] : index;
}

static FontEngineStatus match_chain_rule(const SfntGposPlan *plan, uint32_t rule,
                                            uint32_t start_position, const uint32_t *positions,
                                            uint32_t position_count, const FontEngineGlyph *glyphs,
                                            uint32_t glyph_count, const uint32_t class_defs[3],
                                            int use_classes, SfntGposGlyphAdjustment *adjustments,
                                            SfntGposDeferredActions *deferred_actions, int *out_matched)
{
    uint16_t back_count, input_count, look_count, record_count, index;
    uint32_t position, backtrack, input_values, lookahead, records;
    int matched = 1;
    FontEngineStatus status;
    *out_matched = 0;
    if (!has_bytes(plan->length, rule, 2u))
        return FONT_ENGINE_INVALID_FONT;
    back_count = read_be16(plan->bytes + rule);
    backtrack = rule + 2u;
    if (back_count > (plan->length - backtrack) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    input_count = 0u;
    position = backtrack + (uint32_t)back_count * 2u;
    if (!has_bytes(plan->length, position, 2u))
        return FONT_ENGINE_INVALID_FONT;
    input_count = read_be16(plan->bytes + position);
    if (input_count == 0u)
        return FONT_ENGINE_INVALID_FONT;
    input_values = position + 2u;
    if ((uint32_t)(input_count - 1u) > (plan->length - input_values) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    position = input_values + (uint32_t)(input_count - 1u) * 2u;
    if (!has_bytes(plan->length, position, 2u))
        return FONT_ENGINE_INVALID_FONT;
    look_count = read_be16(plan->bytes + position);
    lookahead = position + 2u;
    if (look_count > (plan->length - lookahead) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    position = lookahead + (uint32_t)look_count * 2u;
    if (!has_bytes(plan->length, position, 2u))
        return FONT_ENGINE_INVALID_FONT;
    record_count = read_be16(plan->bytes + position);
    records = position + 2u;
    if (!has_bytes(plan->length, records, (uint32_t)record_count * 4u))
        return FONT_ENGINE_INVALID_FONT;
    if (back_count > start_position || input_count > position_count - start_position ||
        look_count > position_count - start_position - input_count)
        matched = 0;
    if (matched != 0) {
        for (index = 0u; index < back_count; ++index) {
            uint16_t expected = read_be16(plan->bytes + backtrack + (uint32_t)index * 2u);
            uint32_t glyph_index = chain_position(positions, start_position - index - 1u);
            if (use_classes != 0) {
                uint16_t actual;
                status =
                    fe_sfnt_gpos_class_value(plan, class_defs[0], glyphs[glyph_index].glyph_id, &actual);
                if (status != FONT_ENGINE_OK)
                    return status;
                if (actual != expected)
                    matched = 0;
            } else if (glyphs[glyph_index].glyph_id != expected) {
                matched = 0;
            }
        }
    }
    if (matched != 0) {
        for (index = 1u; index < input_count; ++index) {
            uint16_t expected = read_be16(plan->bytes + input_values + (uint32_t)(index - 1u) * 2u);
            uint32_t glyph_index = chain_position(positions, start_position + index);
            if (use_classes != 0) {
                uint16_t actual;
                status =
                    fe_sfnt_gpos_class_value(plan, class_defs[1], glyphs[glyph_index].glyph_id, &actual);
                if (status != FONT_ENGINE_OK)
                    return status;
                if (actual != expected)
                    matched = 0;
            } else if (glyphs[glyph_index].glyph_id != expected) {
                matched = 0;
            }
        }
    }
    if (matched != 0) {
        for (index = 0u; index < look_count; ++index) {
            uint16_t expected = read_be16(plan->bytes + lookahead + (uint32_t)index * 2u);
            uint32_t glyph_index = chain_position(positions, start_position + input_count + index);
            if (use_classes != 0) {
                uint16_t actual;
                status =
                    fe_sfnt_gpos_class_value(plan, class_defs[2], glyphs[glyph_index].glyph_id, &actual);
                if (status != FONT_ENGINE_OK)
                    return status;
                if (actual != expected)
                    matched = 0;
            } else if (glyphs[glyph_index].glyph_id != expected) {
                matched = 0;
            }
        }
    }
    if (matched == 0)
        return FONT_ENGINE_OK;
    *out_matched = 1;
    if (positions != 0)
        return fe_sfnt_gpos_apply_position_records_mapped(plan, records, record_count, input_count,
                                                           positions + start_position, glyphs, glyph_count,
                                                           adjustments, deferred_actions);
    return fe_sfnt_gpos_apply_position_records(plan, records, record_count, input_count, start_position,
                                                glyphs, glyph_count, adjustments, deferred_actions);
}

static FontEngineStatus apply_chain_rule_set(const SfntGposPlan *plan, uint32_t rule_set,
                                                uint32_t start_position, const uint32_t *positions,
                                                uint32_t position_count, const FontEngineGlyph *glyphs,
                                                uint32_t glyph_count, const uint32_t class_defs[3],
                                                int use_classes, SfntGposGlyphAdjustment *adjustments,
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
        FontEngineStatus status;
        int matched;
        if (relative == 0u || relative > plan->length - rule_set)
            return FONT_ENGINE_INVALID_FONT;
        status =
            match_chain_rule(plan, rule_set + relative, start_position, positions, position_count, glyphs,
                             glyph_count, class_defs, use_classes, adjustments, deferred_actions, &matched);
        if (status != FONT_ENGINE_OK || matched) {
            *out_matched = matched;
            return status;
        }
    }
    *out_matched = 0;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gpos_apply_chain_context_format_one_two(
    const SfntGposPlan *plan, uint32_t subtable, const FontEngineGlyph *glyphs, uint32_t glyph_count,
    uint32_t start, uint16_t lookup_index, SfntGposGlyphAdjustment *adjustments,
    SfntGposDeferredActions *deferred_actions, int *out_matched)
{
    uint16_t format, set_count, coverage_index, first_class = 0u;
    uint32_t coverage, set_offsets, set_index, relative, class_defs[3] = {0u, 0u, 0u};
    uint32_t *positions = 0, position_count = 0u, start_position = 0u, index, lookup;
    uint16_t lookup_flags;
    int start_found = 0;
    uint32_t header_size;
    int use_classes;
    FontEngineStatus status;
    if (plan == 0 || glyphs == 0 || adjustments == 0 || out_matched == 0 || start >= glyph_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_matched = 0;
    if (!has_bytes(plan->length, subtable, 2u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(plan->bytes + subtable);
    if (format != 1u && format != 2u)
        return FONT_ENGINE_UNSUPPORTED;
    if (lookup_index >= plan->lookup_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    lookup = plan->lookup_list_offset +
             read_be16(plan->bytes + plan->lookup_list_offset + 2u + (uint32_t)lookup_index * 2u);
    if (!has_bytes(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    lookup_flags = read_be16(plan->bytes + lookup + 2u);
    if ((lookup_flags & ~0xff1fu) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if ((lookup_flags & 0xff1eu) == 0u) {
        position_count = glyph_count;
        start_position = start;
    } else {
        positions = (uint32_t *)malloc((size_t)glyph_count * sizeof(*positions));
        if (positions == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        for (index = 0u; index < glyph_count; ++index) {
            int ignored;
            status = fe_sfnt_gpos_lookup_ignores_glyph(plan, lookup_index, glyphs[index].glyph_id, &ignored);
            if (status != FONT_ENGINE_OK) {
                free(positions);
                return status;
            }
            if (ignored != 0)
                continue;
            if (index == start) {
                start_position = position_count;
                start_found = 1;
            }
            positions[position_count++] = index;
        }
        if (start_found == 0) {
            free(positions);
            return FONT_ENGINE_OK;
        }
    }
    use_classes = format == 2u;
    header_size = use_classes != 0 ? 12u : 6u;
    if (!has_bytes(plan->length, subtable, header_size)) {
        free(positions);
        return FONT_ENGINE_INVALID_FONT;
    }
    coverage = subtable + read_be16(plan->bytes + subtable + 2u);
    if (use_classes != 0) {
        class_defs[0] = subtable + read_be16(plan->bytes + subtable + 4u);
        class_defs[1] = subtable + read_be16(plan->bytes + subtable + 6u);
        class_defs[2] = subtable + read_be16(plan->bytes + subtable + 8u);
        set_count = read_be16(plan->bytes + subtable + 10u);
        set_offsets = subtable + 12u;
    } else {
        set_count = read_be16(plan->bytes + subtable + 4u);
        set_offsets = subtable + 6u;
    }
    if (set_count > (plan->length - set_offsets) / 2u) {
        free(positions);
        return FONT_ENGINE_INVALID_FONT;
    }
    status = fe_sfnt_gpos_coverage_index(plan, coverage, glyphs[start].glyph_id, &coverage_index);
    if (status == FONT_ENGINE_NOT_FOUND) {
        free(positions);
        return FONT_ENGINE_OK;
    }
    if (status != FONT_ENGINE_OK) {
        free(positions);
        return status;
    }
    if (use_classes != 0) {
        status = fe_sfnt_gpos_class_value(plan, class_defs[1], glyphs[start].glyph_id, &first_class);
        if (status != FONT_ENGINE_OK) {
            free(positions);
            return status;
        }
        set_index = first_class;
    } else {
        set_index = coverage_index;
    }
    if (set_index >= set_count) {
        free(positions);
        return FONT_ENGINE_OK;
    }
    relative = read_be16(plan->bytes + set_offsets + set_index * 2u);
    if (relative == 0u) {
        free(positions);
        return FONT_ENGINE_OK;
    }
    if (relative > plan->length - subtable) {
        free(positions);
        return FONT_ENGINE_INVALID_FONT;
    }
    status = apply_chain_rule_set(plan, subtable + relative, start_position, positions, position_count,
                                  glyphs, glyph_count, class_defs, use_classes, adjustments, deferred_actions,
                                  out_matched);
    free(positions);
    return status;
}
