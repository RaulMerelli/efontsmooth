#include "fontengine/reader/SfntGpos.h"
#include "fontengine/reader/SfntGposFlags.h"
#include "fontengine/reader/SfntGposNested.h"

#include <string.h>

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int has_bytes(uint32_t length, uint32_t offset, uint32_t count)
{
    return offset <= length && count <= length - offset;
}

static FontEngineStatus coverage_index(const unsigned char *bytes, uint32_t length, uint32_t offset,
                                          uint32_t glyph, uint32_t *out_index)
{
    uint16_t format, count;
    uint32_t index, previous = 0u;
    *out_index = 0xffffffffu;
    if (!has_bytes(length, offset, 4u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(bytes + offset);
    count = read_be16(bytes + offset + 2u);
    if (format == 1u) {
        if (count > (length - offset - 4u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        for (index = 0u; index < count; ++index) {
            uint32_t current = read_be16(bytes + offset + 4u + index * 2u);
            if (index != 0u && current <= previous)
                return FONT_ENGINE_INVALID_FONT;
            if (current == glyph) {
                *out_index = index;
                return FONT_ENGINE_OK;
            }
            previous = current;
        }
        return FONT_ENGINE_NOT_FOUND;
    }
    if (format != 2u || count > (length - offset - 4u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < count; ++index) {
        const unsigned char *range = bytes + offset + 4u + index * 6u;
        uint32_t first = read_be16(range), last = read_be16(range + 2u);
        uint32_t coverage_start = read_be16(range + 4u);
        if (first > last || (index != 0u && first <= previous))
            return FONT_ENGINE_INVALID_FONT;
        if (glyph >= first && glyph <= last) {
            *out_index = coverage_start + glyph - first;
            return FONT_ENGINE_OK;
        }
        previous = last;
    }
    return FONT_ENGINE_NOT_FOUND;
}

static FontEngineStatus read_value(const SfntGposPlan *plan, uint32_t subtable, uint32_t offset,
                                      uint16_t format, SfntGposAdjustment *out_adjustment)
{
    double values[4];
    FontEngineStatus status = fe_sfnt_gpos_read_value_record(plan, subtable, offset, format, values);
    if (status != FONT_ENGINE_OK)
        return status;
    out_adjustment->x_placement[0] += values[0];
    out_adjustment->y_placement[0] += values[1];
    out_adjustment->x_advance[0] += values[2];
    out_adjustment->y_advance[0] += values[3];
    return FONT_ENGINE_OK;
}

static FontEngineStatus single_subtable(const SfntGposPlan *plan, uint32_t subtable,
                                          uint32_t glyph, SfntGposAdjustment *out_adjustment,
                                          int *out_found)
{
    uint16_t format, value_format, value_count;
    uint32_t coverage, coverage_index_value, values_offset, value_size;
    FontEngineStatus status;
    if (!has_bytes(plan->length, subtable, 6u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(plan->bytes + subtable);
    coverage = subtable + read_be16(plan->bytes + subtable + 2u);
    value_format = read_be16(plan->bytes + subtable + 4u);
    value_size = fe_sfnt_gpos_value_record_size(value_format);
    if (value_size == 0xffffffffu)
        return FONT_ENGINE_UNSUPPORTED;
    if (format == 1u) {
        status = coverage_index(plan->bytes, plan->length, coverage, glyph, &coverage_index_value);
        if (status == FONT_ENGINE_NOT_FOUND)
            return FONT_ENGINE_OK;
        if (status != FONT_ENGINE_OK)
            return status;
        status = read_value(plan, subtable, subtable + 6u, value_format, out_adjustment);
        if (status == FONT_ENGINE_OK)
            *out_found = 1;
        return status;
    }
    if (format != 2u || !has_bytes(plan->length, subtable, 8u))
        return FONT_ENGINE_UNSUPPORTED;
    value_count = read_be16(plan->bytes + subtable + 6u);
    if (value_count > (plan->length - subtable - 8u) / (value_size == 0u ? 1u : value_size))
        return FONT_ENGINE_INVALID_FONT;
    status = coverage_index(plan->bytes, plan->length, coverage, glyph, &coverage_index_value);
    if (status == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        return status;
    if (coverage_index_value >= value_count)
        return FONT_ENGINE_INVALID_FONT;
    values_offset = subtable + 8u + coverage_index_value * value_size;
    status = read_value(plan, subtable, values_offset, value_format, out_adjustment);
    if (status == FONT_ENGINE_OK)
        *out_found = 1;
    return status;
}

FontEngineStatus fe_sfnt_gpos_single_lookup_adjustment(const SfntGposPlan *plan, uint16_t lookup_index,
                                                           uint32_t glyph, SfntGposAdjustment *out_adjustment,
                                                           uint16_t *out_flags)
{
    uint32_t lookup, subtable_count, index;
    uint16_t type;
    if (plan == 0 || out_adjustment == 0 || out_flags == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_adjustment, 0, sizeof(*out_adjustment));
    *out_flags = 0u;
    if (lookup_index >= plan->lookup_count)
        return FONT_ENGINE_INVALID_FONT;
    lookup = plan->lookup_list_offset + read_be16(plan->bytes + plan->lookup_list_offset + 2u +
                                                  (uint32_t)lookup_index * 2u);
    if (!has_bytes(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    type = read_be16(plan->bytes + lookup);
    *out_flags = read_be16(plan->bytes + lookup + 2u);
    if ((*out_flags & ~0xff1fu) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    subtable_count = read_be16(plan->bytes + lookup + 4u);
    if (subtable_count > (plan->length - lookup - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    if (type != 1u && type != 9u)
        return FONT_ENGINE_UNSUPPORTED;
    for (index = 0u; index < subtable_count; ++index) {
        uint32_t subtable = lookup + read_be16(plan->bytes + lookup + 6u + index * 2u);
        int found = 0;
        FontEngineStatus status;
        if (type == 9u) {
            uint32_t extension_offset;
            if (!has_bytes(plan->length, subtable, 8u) || read_be16(plan->bytes + subtable) != 1u)
                return FONT_ENGINE_INVALID_FONT;
            if (read_be16(plan->bytes + subtable + 2u) != 1u)
                continue;
            extension_offset = read_be32(plan->bytes + subtable + 4u);
            if (extension_offset > plan->length - subtable)
                return FONT_ENGINE_INVALID_FONT;
            subtable += extension_offset;
        }
        status = single_subtable(plan, subtable, glyph, out_adjustment, &found);
        if (status != FONT_ENGINE_OK)
            return status;
        if (found)
            break;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gpos_single_run_adjustments(const SfntGposPlan *plan, uint16_t lookup_index,
                                                         const FontEngineGlyph *glyphs, uint32_t glyph_count,
                                                         SfntGposGlyphAdjustment *out_adjustments)
{
    uint32_t index;
    if (plan == 0 || (glyph_count != 0u && (glyphs == 0 || out_adjustments == 0)))
        return FONT_ENGINE_INVALID_ARGUMENT;
    for (index = 0u; index < glyph_count; ++index) {
        SfntGposAdjustment adjustment;
        uint16_t flags;
        int ignored;
        FontEngineStatus status = fe_sfnt_gpos_single_lookup_adjustment(
            plan, lookup_index, glyphs[index].glyph_id, &adjustment, &flags);
        if (status != FONT_ENGINE_OK)
            return status;
        status = fe_sfnt_gpos_lookup_ignores_glyph(plan, lookup_index, glyphs[index].glyph_id, &ignored);
        if (status != FONT_ENGINE_OK)
            return status;
        if (ignored)
            continue;
        out_adjustments[index].x_placement += adjustment.x_placement[0];
        out_adjustments[index].y_placement += adjustment.y_placement[0];
        out_adjustments[index].x_advance += adjustment.x_advance[0];
        out_adjustments[index].y_advance += adjustment.y_advance[0];
    }
    return FONT_ENGINE_OK;
}
