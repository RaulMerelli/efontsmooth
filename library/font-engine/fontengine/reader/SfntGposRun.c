#include "fontengine/reader/SfntGpos.h"
#include "fontengine/reader/SfntGposFlags.h"
#include "fontengine/reader/SfntGposNested.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int has_bytes(uint32_t length, uint32_t offset, uint32_t count)
{
    return offset <= length && count <= length - offset;
}

static FontEngineStatus coverage_matches(const unsigned char *bytes, uint32_t length, uint32_t coverage,
                                            uint32_t glyph, int *out_matches)
{
    uint16_t format, count;
    uint32_t low, high;
    *out_matches = 0;
    if (!has_bytes(length, coverage, 4u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(bytes + coverage);
    count = read_be16(bytes + coverage + 2u);
    if (format == 1u) {
        if (count > (length - coverage - 4u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        low = 0u;
        high = count;
        while (low < high) {
            uint32_t middle = low + (high - low) / 2u;
            uint32_t value = read_be16(bytes + coverage + 4u + middle * 2u);
            if (glyph < value)
                high = middle;
            else if (glyph > value)
                low = middle + 1u;
            else {
                *out_matches = 1;
                return FONT_ENGINE_OK;
            }
        }
        return FONT_ENGINE_OK;
    }
    if (format != 2u || count > (length - coverage - 4u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    low = 0u;
    high = count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        const unsigned char *range = bytes + coverage + 4u + middle * 6u;
        uint32_t first = read_be16(range), last = read_be16(range + 2u);
        if (first > last)
            return FONT_ENGINE_INVALID_FONT;
        if (glyph < first)
            high = middle;
        else if (glyph > last)
            low = middle + 1u;
        else {
            *out_matches = 1;
            return FONT_ENGINE_OK;
        }
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus context_coverage(const SfntGposPlan *plan, uint32_t subtable,
                                            uint32_t offset_position, uint32_t glyph, int *out_matches)
{
    uint32_t relative = read_be16(plan->bytes + offset_position);
    if (relative > plan->length - subtable)
        return FONT_ENGINE_INVALID_FONT;
    return coverage_matches(plan->bytes, plan->length, subtable + relative, glyph, out_matches);
}

static uint32_t context_glyph_index(const uint32_t *positions, uint32_t index)
{
    return positions != 0 ? positions[index] : index;
}

static FontEngineStatus apply_chain_context_format_three_mapped(
    const SfntGposPlan *plan, uint32_t subtable, const uint32_t *positions, uint32_t position_count,
    uint32_t start_position, const FontEngineGlyph *glyphs, uint32_t glyph_count,
    SfntGposGlyphAdjustment *adjustments, SfntGposDeferredActions *deferred_actions, int *out_matched)
{
    uint32_t position, index, input_count, record_count, input_positions, lookahead_positions;
    uint16_t backtrack_count, lookahead_count;
    int matched = 1;
    FontEngineStatus status;
    *out_matched = 0;
    if (!has_bytes(plan->length, subtable, 6u) || read_be16(plan->bytes + subtable) != 3u)
        return FONT_ENGINE_UNSUPPORTED;
    position = subtable + 2u;
    backtrack_count = read_be16(plan->bytes + position);
    position += 2u;
    if (backtrack_count > (plan->length - position) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < backtrack_count; ++index) {
        uint32_t coverage_position = position + index * 2u;
        int contains = 0;
        uint32_t glyph = start_position > index
                             ? glyphs[context_glyph_index(positions, start_position - index - 1u)].glyph_id
                             : 0x10000u;
        status = context_coverage(plan, subtable, coverage_position, glyph, &contains);
        if (status != FONT_ENGINE_OK)
            return status;
        if (start_position <= index || !contains)
            matched = 0;
    }
    position += (uint32_t)backtrack_count * 2u;
    if (!has_bytes(plan->length, position, 2u))
        return FONT_ENGINE_INVALID_FONT;
    input_count = read_be16(plan->bytes + position);
    position += 2u;
    if (input_count == 0u || input_count > (plan->length - position) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    input_positions = position;
    for (index = 0u; index < input_count; ++index) {
        int contains = 0;
        uint32_t glyph = index < position_count - start_position
                             ? glyphs[context_glyph_index(positions, start_position + index)].glyph_id
                             : 0x10000u;
        status = context_coverage(plan, subtable, input_positions + index * 2u, glyph, &contains);
        if (status != FONT_ENGINE_OK)
            return status;
        if (index >= position_count - start_position || !contains)
            matched = 0;
    }
    position += input_count * 2u;
    if (!has_bytes(plan->length, position, 2u))
        return FONT_ENGINE_INVALID_FONT;
    lookahead_count = read_be16(plan->bytes + position);
    position += 2u;
    if (lookahead_count > (plan->length - position) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    lookahead_positions = position;
    for (index = 0u; index < lookahead_count; ++index) {
        int contains = 0;
        uint32_t glyph =
            input_count <= position_count - start_position &&
                    index < position_count - start_position - input_count
                ? glyphs[context_glyph_index(positions, start_position + input_count + index)].glyph_id
                : 0x10000u;
        status = context_coverage(plan, subtable, lookahead_positions + index * 2u, glyph, &contains);
        if (status != FONT_ENGINE_OK)
            return status;
        if (input_count > position_count - start_position ||
            index >= position_count - start_position - input_count || !contains)
            matched = 0;
    }
    position += (uint32_t)lookahead_count * 2u;
    if (!has_bytes(plan->length, position, 2u))
        return FONT_ENGINE_INVALID_FONT;
    record_count = read_be16(plan->bytes + position);
    position += 2u;
    if (record_count > (plan->length - position) / 4u)
        return FONT_ENGINE_INVALID_FONT;
    if (matched)
        *out_matched = 1;
    for (index = 0u; index < record_count; ++index) {
        uint16_t sequence_index = read_be16(plan->bytes + position + index * 4u);
        uint16_t nested_index = read_be16(plan->bytes + position + index * 4u + 2u);
        uint32_t first_index;
        if ((uint32_t)sequence_index >= input_count || nested_index >= plan->lookup_count)
            return FONT_ENGINE_INVALID_FONT;
        if (!matched)
            continue;
        first_index = context_glyph_index(positions, start_position + sequence_index);
        status = fe_sfnt_gpos_apply_nested_lookup(plan, nested_index, first_index, glyphs, glyph_count,
                                                   adjustments, deferred_actions);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus
apply_chain_context_format_three(const SfntGposPlan *plan, uint32_t subtable,
                                 const FontEngineGlyph *glyphs, uint32_t glyph_count, uint32_t start,
                                 uint16_t lookup_index, SfntGposGlyphAdjustment *adjustments,
                                 SfntGposDeferredActions *deferred_actions, int *out_matched)
{
    uint32_t *positions = 0, position_count = 0u, start_position = 0u, index, lookup;
    uint16_t lookup_flags;
    int start_found = 0;
    FontEngineStatus status;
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
            *out_matched = 0;
            return FONT_ENGINE_OK;
        }
    }
    status = apply_chain_context_format_three_mapped(plan, subtable, positions, position_count,
                                                     start_position, glyphs, glyph_count, adjustments,
                                                     deferred_actions, out_matched);
    free(positions);
    return status;
}

void fe_sfnt_gpos_deferred_actions_dispose(SfntGposDeferredActions *actions)
{
    if (actions == 0)
        return;
    free(actions->items);
    memset(actions, 0, sizeof(*actions));
}

static FontEngineStatus apply_context_lookup_at(const SfntGposPlan *plan, uint16_t lookup_index,
                                                   uint32_t start, const FontEngineGlyph *glyphs,
                                                   uint32_t glyph_count,
                                                   SfntGposGlyphAdjustment *adjustments,
                                                   SfntGposDeferredActions *deferred_actions)
{
    uint32_t lookup, subtable_count, subtable_index;
    uint16_t lookup_type, lookup_flags;
    if (lookup_index >= plan->lookup_count || start >= glyph_count)
        return FONT_ENGINE_INVALID_FONT;
    lookup = plan->lookup_list_offset +
             read_be16(plan->bytes + plan->lookup_list_offset + 2u + (uint32_t)lookup_index * 2u);
    if (!has_bytes(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    lookup_type = read_be16(plan->bytes + lookup);
    lookup_flags = read_be16(plan->bytes + lookup + 2u);
    subtable_count = read_be16(plan->bytes + lookup + 4u);
    if ((lookup_flags & ~0xff1fu) != 0u || subtable_count > (plan->length - lookup - 6u) / 2u)
        return (lookup_flags & ~0xff1fu) != 0u ? FONT_ENGINE_UNSUPPORTED : FONT_ENGINE_INVALID_FONT;
    if (lookup_type != 7u && lookup_type != 8u && lookup_type != 9u)
        return FONT_ENGINE_INVALID_FONT;
    for (subtable_index = 0u; subtable_index < subtable_count; ++subtable_index) {
        uint32_t subtable = lookup + read_be16(plan->bytes + lookup + 6u + subtable_index * 2u);
        uint16_t context_type = lookup_type;
        FontEngineStatus status;
        int matched = 0;
        if (lookup_type == 9u) {
            uint32_t extension_offset;
            if (!has_bytes(plan->length, subtable, 8u))
                return FONT_ENGINE_INVALID_FONT;
            if (read_be16(plan->bytes + subtable) != 1u)
                return FONT_ENGINE_UNSUPPORTED;
            if (read_be16(plan->bytes + subtable + 2u) != 7u && read_be16(plan->bytes + subtable + 2u) != 8u)
                continue;
            extension_offset = ((uint32_t)plan->bytes[subtable + 4u] << 24) |
                               ((uint32_t)plan->bytes[subtable + 5u] << 16) |
                               ((uint32_t)plan->bytes[subtable + 6u] << 8) | plan->bytes[subtable + 7u];
            if (extension_offset > plan->length - subtable)
                return FONT_ENGINE_INVALID_FONT;
            context_type = read_be16(plan->bytes + subtable + 2u);
            subtable += extension_offset;
        }
        if (context_type == 7u) {
            status =
                fe_sfnt_gpos_apply_context_format(plan, subtable, glyphs, glyph_count, start, lookup_index,
                                                   adjustments, deferred_actions, &matched);
        } else if (has_bytes(plan->length, subtable, 2u) &&
                   (read_be16(plan->bytes + subtable) == 1u || read_be16(plan->bytes + subtable) == 2u)) {
            status = fe_sfnt_gpos_apply_chain_context_format_one_two(plan, subtable, glyphs, glyph_count,
                                                                      start, lookup_index, adjustments,
                                                                      deferred_actions, &matched);
        } else {
            status = apply_chain_context_format_three(plan, subtable, glyphs, glyph_count, start,
                                                      lookup_index, adjustments, deferred_actions, &matched);
        }
        if (status != FONT_ENGINE_OK)
            return status;
        if (matched)
            break;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gpos_context_run_adjustments(const SfntGposPlan *plan,
                                                          const FontEngineGlyph *glyphs,
                                                          uint32_t glyph_count, int vertical,
                                                          SfntGposGlyphAdjustment *out_adjustments,
                                                          SfntGposDeferredActions *out_deferred_actions)
{
    const uint16_t *lookup_indices;
    uint16_t lookup_count;
    uint32_t index, write_index;
    if (plan == 0 || out_deferred_actions == 0 ||
        (glyph_count != 0u && (glyphs == 0 || out_adjustments == 0)))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_deferred_actions, 0, sizeof(*out_deferred_actions));
    if ((size_t)glyph_count > (size_t)-1 / sizeof(*out_adjustments))
        return FONT_ENGINE_OUT_OF_MEMORY;
    if (glyph_count == 0u)
        return FONT_ENGINE_OK;
    memset(out_adjustments, 0, (size_t)glyph_count * sizeof(*out_adjustments));
    if (vertical != 0) {
        if (plan->vertical_contextual_active == 0u)
            return FONT_ENGINE_OK;
        lookup_indices = plan->vertical_lookup_indices;
        lookup_count = plan->vertical_lookup_count;
    } else {
        if (plan->contextual_active == 0u)
            return FONT_ENGINE_OK;
        lookup_indices = plan->lookup_indices;
        lookup_count = plan->feature_lookup_count;
    }
    out_deferred_actions->nesting_depth = 0u;
    for (index = 0u; index < lookup_count; ++index) {
        uint32_t lookup = plan->lookup_list_offset + read_be16(plan->bytes + plan->lookup_list_offset + 2u +
                                                               (uint32_t)lookup_indices[index] * 2u);
        uint16_t type;
        uint32_t start;
        if (!has_bytes(plan->length, lookup, 2u))
            return FONT_ENGINE_INVALID_FONT;
        type = read_be16(plan->bytes + lookup);
        if (plan->ordered_active || plan->kerning_range_active || type == 7u || type == 8u || type == 9u) {
            for (start = 0u; start < glyph_count; ++start) {
                FontEngineStatus status;
                if (plan->kerning_range_active && (type == 7u || type == 8u) &&
                    !fe_sfnt_gpos_kerning_enabled(plan, vertical, glyphs[start].cluster_start))
                    continue;
                if (!fe_sfnt_gpos_feature_enabled(plan, glyphs[start].cluster_start))
                    continue;
                if (plan->ordered_active || plan->kerning_range_active)
                    status = fe_sfnt_gpos_apply_nested_lookup(plan, lookup_indices[index], start, glyphs,
                        glyph_count, out_adjustments, out_deferred_actions);
                else
                    status = apply_context_lookup_at(plan, lookup_indices[index], start, glyphs, glyph_count,
                        out_adjustments, out_deferred_actions);
                if (status != FONT_ENGINE_OK)
                    return status;
            }
        }
    }
    for (index = 0u; index < out_deferred_actions->count; ++index) {
        SfntGposDeferredAction action = out_deferred_actions->items[index];
        uint32_t previous_count, nested_count, later_count;
        FontEngineStatus status;
        if (action.lookup_type != 7u && action.lookup_type != 8u)
            continue;
        if (action.nesting_depth >= plan->lookup_count)
            return FONT_ENGINE_INVALID_FONT;
        previous_count = out_deferred_actions->count;
        out_deferred_actions->nesting_depth = action.nesting_depth;
        status = apply_context_lookup_at(plan, action.lookup_index, action.glyph_index, glyphs, glyph_count,
                                         out_adjustments, out_deferred_actions);
        if (status != FONT_ENGINE_OK)
            return status;
        nested_count = out_deferred_actions->count - previous_count;
        later_count = previous_count - index - 1u;
        if (nested_count != 0u && later_count != 0u) {
            SfntGposDeferredAction *nested;
            if ((size_t)nested_count > (size_t)-1 / sizeof(*nested))
                return FONT_ENGINE_OUT_OF_MEMORY;
            nested = (SfntGposDeferredAction *)malloc((size_t)nested_count * sizeof(*nested));
            if (nested == 0)
                return FONT_ENGINE_OUT_OF_MEMORY;
            memcpy(nested, out_deferred_actions->items + previous_count, (size_t)nested_count * sizeof(*nested));
            memmove(out_deferred_actions->items + index + 1u + nested_count,
                    out_deferred_actions->items + index + 1u,
                    (size_t)later_count * sizeof(*out_deferred_actions->items));
            memcpy(out_deferred_actions->items + index + 1u, nested, (size_t)nested_count * sizeof(*nested));
            free(nested);
        }
    }
    write_index = 0u;
    for (index = 0u; index < out_deferred_actions->count; ++index) {
        SfntGposDeferredAction action = out_deferred_actions->items[index];
        if (action.lookup_type == 7u || action.lookup_type == 8u)
            continue;
        out_deferred_actions->items[write_index++] = action;
    }
    out_deferred_actions->count = write_index;
    out_deferred_actions->nesting_depth = 0u;
    return FONT_ENGINE_OK;
}

