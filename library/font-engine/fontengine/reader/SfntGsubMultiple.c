#include "fontengine/reader/SfntGsub.h"

#include <string.h>

static uint16_t u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

static FontEngineStatus apply_multiple_subtable(const SfntGsubPlan *plan, uint32_t subtable,
                                                   FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                   uint32_t glyph_capacity, uint32_t glyph_index,
                                                   uint32_t *out_added, int *out_matched)
{
    FontEngineGlyph original;
    uint32_t coverage, sequence_offsets, sequence, required, index;
    uint16_t coverage_index, sequence_count, replacement_count;
    FontEngineStatus status;
    *out_matched = 0;
    if (!range(plan->length, subtable, 6u))
        return FONT_ENGINE_INVALID_FONT;
    if (u16(plan->bytes + subtable) != 1u)
        return FONT_ENGINE_UNSUPPORTED;
    if (u16(plan->bytes + subtable + 2u) > plan->length - subtable)
        return FONT_ENGINE_INVALID_FONT;
    coverage = subtable + u16(plan->bytes + subtable + 2u);
    status = fe_sfnt_gsub_coverage_index(plan->bytes, plan->length, coverage, glyphs[glyph_index].glyph_id,
                                          &coverage_index);
    if (status == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        return status;
    sequence_count = u16(plan->bytes + subtable + 4u);
    sequence_offsets = subtable + 6u;
    if (sequence_count > (plan->length - sequence_offsets) / 2u || coverage_index >= sequence_count)
        return FONT_ENGINE_INVALID_FONT;
    if (u16(plan->bytes + sequence_offsets + (uint32_t)coverage_index * 2u) > plan->length - subtable)
        return FONT_ENGINE_INVALID_FONT;
    sequence = subtable + u16(plan->bytes + sequence_offsets + (uint32_t)coverage_index * 2u);
    if (!range(plan->length, sequence, 2u))
        return FONT_ENGINE_INVALID_FONT;
    replacement_count = u16(plan->bytes + sequence);
    if (replacement_count == 0u || replacement_count > (plan->length - sequence - 2u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    if ((uint32_t)replacement_count - 1u > (uint32_t)-1 - *glyph_count)
        return FONT_ENGINE_INVALID_FONT;
    required = *glyph_count + (uint32_t)replacement_count - 1u;
    if (required > glyph_capacity) {
        *glyph_count = required;
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    original = glyphs[glyph_index];
    if (replacement_count > 1u) {
        memmove(glyphs + glyph_index + replacement_count, glyphs + glyph_index + 1u,
                (size_t)(*glyph_count - glyph_index - 1u) * sizeof(*glyphs));
    }
    for (index = 0u; index < replacement_count; ++index) {
        glyphs[glyph_index + index] = original;
        glyphs[glyph_index + index].glyph_id = u16(plan->bytes + sequence + 2u + index * 2u);
    }
    *out_added = (uint32_t)replacement_count - 1u;
    *glyph_count = required;
    *out_matched = 1;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gsub_apply_multiple_lookup_at(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                           FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                           uint32_t glyph_capacity, uint32_t glyph_index,
                                                           uint32_t *out_added)
{
    uint32_t lookup, suboffsets;
    uint16_t type, flags, subcount, index;
    if (plan == 0 || plan->bytes == 0 || glyphs == 0 || glyph_count == 0 || out_added == 0 ||
        *glyph_count > glyph_capacity || glyph_index >= *glyph_count || lookup_index >= plan->lookup_count ||
        !range(plan->length, plan->lookup_list_offset, 2u + (uint32_t)plan->lookup_count * 2u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_added = 0u;
    lookup = plan->lookup_list_offset +
             u16(plan->bytes + plan->lookup_list_offset + 2u + (uint32_t)lookup_index * 2u);
    if (!range(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    type = u16(plan->bytes + lookup);
    flags = u16(plan->bytes + lookup + 2u);
    subcount = u16(plan->bytes + lookup + 4u);
    if ((type != 2u && type != 7u) || (flags & (uint16_t)~0xff1fu) != 0u)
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
    suboffsets = lookup + 6u;
    for (index = 0u; index < subcount; ++index) {
        uint32_t sub = lookup + u16(plan->bytes + suboffsets + (uint32_t)index * 2u);
        int matched;
        FontEngineStatus status;
        if (type == 7u) {
            uint32_t extension_offset;
            if (!range(plan->length, sub, 8u) || u16(plan->bytes + sub) != 1u)
                return FONT_ENGINE_INVALID_FONT;
            if (u16(plan->bytes + sub + 2u) != 2u)
                return FONT_ENGINE_UNSUPPORTED;
            extension_offset = ((uint32_t)plan->bytes[sub + 4u] << 24) |
                               ((uint32_t)plan->bytes[sub + 5u] << 16) |
                               ((uint32_t)plan->bytes[sub + 6u] << 8) | plan->bytes[sub + 7u];
            if (extension_offset > plan->length - sub)
                return FONT_ENGINE_INVALID_FONT;
            sub += extension_offset;
        }
        status = apply_multiple_subtable(plan, sub, glyphs, glyph_count, glyph_capacity, glyph_index,
                                         out_added, &matched);
        if (status != FONT_ENGINE_OK || matched)
            return status;
    }
    return FONT_ENGINE_OK;
}
