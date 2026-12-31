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

static FontEngineStatus coverage_matches(const SfntGsubPlan *plan, uint32_t subtable, uint32_t offset,
                                            uint32_t glyph_id, int *out_matches)
{
    uint16_t coverage_index;
    uint32_t relative;
    FontEngineStatus status;
    if (!range(plan->length, offset, 2u))
        return FONT_ENGINE_INVALID_FONT;
    relative = u16(plan->bytes + offset);
    if (relative > plan->length - subtable)
        return FONT_ENGINE_INVALID_FONT;
    status = fe_sfnt_gsub_coverage_index(plan->bytes, plan->length, subtable + relative, glyph_id,
                                          &coverage_index);
    if (status == FONT_ENGINE_NOT_FOUND) {
        *out_matches = 0;
        return FONT_ENGINE_OK;
    }
    *out_matches = status == FONT_ENGINE_OK;
    return status;
}

FontEngineStatus fe_sfnt_gsub_apply_chain_format3(const SfntGsubPlan *plan, uint32_t subtable,
                                                      FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                      uint32_t glyph_capacity, uint32_t target_glyph_index,
                                                      uint16_t lookup_index, uint16_t nesting_depth,
                                                      SfntGsubContextCursor *context_cursor)
{
    uint32_t backtrack_offsets, input_count_offset, input_offsets, lookahead_count_offset;
    uint32_t record_count_offset, at;
    uint16_t backtrack_count, input_count, lookahead_count, record_count, lookup_flags;
    FontEngineStatus status;
    if (!range(plan->length, subtable, 4u))
        return FONT_ENGINE_INVALID_FONT;
    backtrack_count = u16(plan->bytes + subtable + 2u);
    backtrack_offsets = subtable + 4u;
    if (backtrack_count > (plan->length - backtrack_offsets) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    input_count_offset = backtrack_offsets + (uint32_t)backtrack_count * 2u;
    if (!range(plan->length, input_count_offset, 2u))
        return FONT_ENGINE_INVALID_FONT;
    input_count = u16(plan->bytes + input_count_offset);
    input_offsets = input_count_offset + 2u;
    if (input_count == 0u || input_count > (plan->length - input_offsets) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    lookahead_count_offset = input_offsets + (uint32_t)input_count * 2u;
    if (!range(plan->length, lookahead_count_offset, 2u))
        return FONT_ENGINE_INVALID_FONT;
    lookahead_count = u16(plan->bytes + lookahead_count_offset);
    if (lookahead_count > (plan->length - lookahead_count_offset - 2u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    record_count_offset = lookahead_count_offset + 2u + (uint32_t)lookahead_count * 2u;
    if (!range(plan->length, record_count_offset, 2u))
        return FONT_ENGINE_INVALID_FONT;
    record_count = u16(plan->bytes + record_count_offset);
    if (record_count > (plan->length - record_count_offset - 2u) / 4u)
        return FONT_ENGINE_INVALID_FONT;
    status = fe_sfnt_gsub_lookup_flags(plan, lookup_index, &lookup_flags);
    if (status != FONT_ENGINE_OK)
        return status;
    for (at = context_cursor ? context_cursor->start : 0u;
         at < *glyph_count && (!context_cursor || at == context_cursor->start); ++at) {
        uint16_t index;
        uint32_t cursor, *positions;
        int ignored;
        int matches = 1;
        if ((lookup_flags & 0xff1eu) == 0u) {
            if (at < backtrack_count || input_count > *glyph_count - at ||
                lookahead_count > *glyph_count - at - input_count ||
                (target_glyph_index != 0xffffffffu &&
                 (target_glyph_index < at || target_glyph_index - at >= input_count)))
                continue;
            for (index = 0u; index < backtrack_count; ++index) {
                int matched;
                status = coverage_matches(plan, subtable, backtrack_offsets + index * 2u,
                                          glyphs[at - index - 1u].glyph_id, &matched);
                if (status != FONT_ENGINE_OK)
                    return status;
                if (!matched) {
                    matches = 0;
                    break;
                }
            }
            for (index = 0u; matches && index < input_count; ++index) {
                int matched;
                status = coverage_matches(plan, subtable, input_offsets + index * 2u,
                                          glyphs[at + index].glyph_id, &matched);
                if (status != FONT_ENGINE_OK)
                    return status;
                matches = matched;
            }
            for (index = 0u; matches && index < lookahead_count; ++index) {
                int matched;
                status = coverage_matches(plan, subtable, lookahead_count_offset + 2u + index * 2u,
                                          glyphs[at + input_count + index].glyph_id, &matched);
                if (status != FONT_ENGINE_OK)
                    return status;
                matches = matched;
            }
            if (matches) {
                if (context_cursor) {
                    context_cursor->matched = 1;
                    context_cursor->advance = input_count;
                }
                status = fe_sfnt_gsub_apply_records_depth_at(
                    plan, record_count_offset + 2u, record_count, input_count, glyphs, at, glyph_count,
                    glyph_capacity, target_glyph_index, nesting_depth);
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
        cursor = at;
        for (index = 0u; index < backtrack_count; ++index) {
            int matched, found = 0;
            while (cursor != 0u) {
                --cursor;
                status =
                    fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[cursor].glyph_id, &ignored);
                if (status != FONT_ENGINE_OK)
                    goto chain_format3_done;
                if (!ignored) {
                    found = 1;
                    break;
                }
            }
            if (!found) {
                matches = 0;
                break;
            }
            status = coverage_matches(plan, subtable, backtrack_offsets + index * 2u, glyphs[cursor].glyph_id,
                                      &matched);
            if (status != FONT_ENGINE_OK)
                goto chain_format3_done;
            if (!matched) {
                matches = 0;
                break;
            }
        }
        cursor = at;
        for (index = 0u; matches && index < input_count; ++index) {
            int matched;
            if (index != 0u) {
                do {
                    ++cursor;
                    if (cursor >= *glyph_count) {
                        matches = 0;
                        break;
                    }
                    status = fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[cursor].glyph_id,
                                                                &ignored);
                    if (status != FONT_ENGINE_OK)
                        goto chain_format3_done;
                } while (ignored);
                if (!matches)
                    break;
                positions[index] = cursor;
            }
            status = coverage_matches(plan, subtable, input_offsets + index * 2u,
                                      glyphs[positions[index]].glyph_id, &matched);
            if (status != FONT_ENGINE_OK)
                goto chain_format3_done;
            matches = matched;
        }
        cursor = positions[input_count - 1u] + 1u;
        for (index = 0u; matches && index < lookahead_count; ++index) {
            int matched;
            while (cursor < *glyph_count) {
                status =
                    fe_sfnt_gsub_lookup_ignores_glyph(plan, lookup_index, glyphs[cursor].glyph_id, &ignored);
                if (status != FONT_ENGINE_OK)
                    goto chain_format3_done;
                if (!ignored)
                    break;
                ++cursor;
            }
            if (cursor >= *glyph_count) {
                matches = 0;
                break;
            }
            status = coverage_matches(plan, subtable, lookahead_count_offset + 2u + index * 2u,
                                      glyphs[cursor].glyph_id, &matched);
            if (status != FONT_ENGINE_OK)
                goto chain_format3_done;
            matches = matched;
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
            if (context_cursor) {
                context_cursor->matched = 1;
                context_cursor->advance = positions[input_count - 1u] - at + 1u;
            }
            status = fe_sfnt_gsub_apply_records_mapped_depth_at(
                plan, record_count_offset + 2u, record_count, input_count, glyphs, at, positions, glyph_count,
                glyph_capacity, target_glyph_index, nesting_depth);
        } else
            status = FONT_ENGINE_OK;
    chain_format3_done:
        free(positions);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}
