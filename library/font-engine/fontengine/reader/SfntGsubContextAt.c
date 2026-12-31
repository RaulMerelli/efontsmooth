#include "fontengine/reader/SfntGsub.h"

static uint16_t u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

FontEngineStatus fe_sfnt_gsub_apply_context_lookup_depth_at(
    const SfntGsubPlan *plan, uint16_t lookup_index, FontEngineGlyph *glyphs, uint32_t *glyph_count,
    uint32_t glyph_capacity, uint32_t glyph_index, uint16_t nesting_depth)
{
    uint32_t lookup, subindex, at, end;
    uint16_t type, flags, subcount;
    if (plan == 0 || glyphs == 0 || glyph_count == 0 || *glyph_count > glyph_capacity ||
        (glyph_index != 0xffffffffu && glyph_index >= *glyph_count) || lookup_index >= plan->lookup_count ||
        plan->lookup_list_offset > plan->length ||
        !range(plan->length, plan->lookup_list_offset, 2u + (uint32_t)plan->lookup_count * 2u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (nesting_depth > plan->lookup_count)
        return FONT_ENGINE_UNSUPPORTED;
    lookup = plan->lookup_list_offset +
             u16(plan->bytes + plan->lookup_list_offset + 2u + (uint32_t)lookup_index * 2u);
    if (!range(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    type = u16(plan->bytes + lookup);
    if (type != 5u && type != 6u && type != 7u)
        return FONT_ENGINE_NOT_FOUND;
    flags = u16(plan->bytes + lookup + 2u);
    subcount = u16(plan->bytes + lookup + 4u);
    if ((flags & (uint16_t)~0xff1fu) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (subcount > (plan->length - lookup - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    if ((flags & 0x0010u) != 0u && !range(plan->length, lookup + 6u + (uint32_t)subcount * 2u, 2u))
        return FONT_ENGINE_INVALID_FONT;
    if (type == 7u) {
        uint16_t extension_type = 0u;
        for (subindex = 0u; subindex < subcount; ++subindex) {
            uint32_t extension = lookup + u16(plan->bytes + lookup + 6u + subindex * 2u);
            uint16_t current_type;
            if (!range(plan->length, extension, 8u) || u16(plan->bytes + extension) != 1u)
                return FONT_ENGINE_INVALID_FONT;
            current_type = u16(plan->bytes + extension + 2u);
            if (subindex == 0u)
                extension_type = current_type;
            else if (extension_type != current_type)
                return FONT_ENGINE_INVALID_FONT;
        }
        if (extension_type != 5u && extension_type != 6u)
            return FONT_ENGINE_NOT_FOUND;
        type = extension_type;
    }
    if (subcount == 0u)
        return FONT_ENGINE_INVALID_FONT;
    at = glyph_index == 0xffffffffu ? 0u : glyph_index;
    end = glyph_index == 0xffffffffu ? *glyph_count : glyph_index + 1u;
    while (at < end && at < *glyph_count) {
        SfntGsubContextCursor cursor;
        uint32_t before = *glyph_count;
        if (fe_sfnt_gsub_feature_value_at(plan, glyphs[at].cluster_start) == 0u) {
            ++at;
            continue;
        }
        cursor.start = at;
        cursor.advance = 1u;
        cursor.matched = 0;
        for (subindex = 0u; subindex < subcount; ++subindex) {
            uint32_t subtable = lookup + u16(plan->bytes + lookup + 6u + subindex * 2u);
            FontEngineStatus status;
            if (u16(plan->bytes + lookup) == 7u) {
                uint32_t extension_offset;
                if (!range(plan->length, subtable, 8u))
                    return FONT_ENGINE_INVALID_FONT;
                extension_offset = ((uint32_t)plan->bytes[subtable + 4u] << 24) |
                                   ((uint32_t)plan->bytes[subtable + 5u] << 16) |
                                   ((uint32_t)plan->bytes[subtable + 6u] << 8) | plan->bytes[subtable + 7u];
                if (extension_offset > plan->length - subtable ||
                    !range(plan->length, subtable + extension_offset, 2u))
                    return FONT_ENGINE_INVALID_FONT;
                subtable += extension_offset;
            }
            if (type == 5u)
                status = fe_sfnt_gsub_apply_context_subtable_depth_at(plan, lookup_index, type, subtable,
                                                                       glyphs, glyph_count, glyph_capacity,
                                                                       0xffffffffu, nesting_depth, &cursor);
            else
                status = fe_sfnt_gsub_apply_chain_context_subtable_depth_at(
                    plan, lookup_index, subtable, glyphs, glyph_count, glyph_capacity, 0xffffffffu,
                    nesting_depth, &cursor);
            if (status != FONT_ENGINE_OK)
                return status;
            if (cursor.matched)
                break;
        }
        if (glyph_index != 0xffffffffu)
            break;
        if (*glyph_count >= before) {
            uint32_t added = *glyph_count - before;
            at += cursor.advance + added;
            end += added;
        } else {
            uint32_t removed = before - *glyph_count;
            at += cursor.advance > removed ? cursor.advance - removed : 0u;
            end = *glyph_count;
        }
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gsub_apply_context_lookup_at(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                          FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                          uint32_t glyph_capacity, uint32_t glyph_index)
{
    return fe_sfnt_gsub_apply_context_lookup_depth_at(plan, lookup_index, glyphs, glyph_count,
                                                       glyph_capacity, glyph_index, 0u);
}

FontEngineStatus fe_sfnt_gsub_apply_context_lookup(const SfntGsubPlan *plan, uint16_t lookup_index,
                                                       FontEngineGlyph *glyphs, uint32_t *glyph_count,
                                                       uint32_t glyph_capacity)
{
    if (glyph_count == 0 || (*glyph_count != 0u && glyphs == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (*glyph_count == 0u)
        return FONT_ENGINE_OK;
    return fe_sfnt_gsub_apply_context_lookup_depth_at(plan, lookup_index, glyphs, glyph_count,
                                                       glyph_capacity, 0xffffffffu, 0u);
}
