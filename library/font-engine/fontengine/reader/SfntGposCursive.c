#include "fontengine/reader/SfntGpos.h"
#include "fontengine/reader/SfntGposNested.h"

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

static FontEngineStatus find_coverage_index(const unsigned char *bytes, uint32_t length, uint32_t offset,
                                               uint32_t glyph, uint32_t *out_index, uint16_t *out_count)
{
    uint16_t format, count;
    uint32_t low, high;
    if (!has_bytes(length, offset, 4u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(bytes + offset);
    count = read_be16(bytes + offset + 2u);
    if (format == 1u) {
        if (count > (length - offset - 4u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        low = 0u;
        high = count;
        while (low < high) {
            uint32_t middle = low + (high - low) / 2u;
            uint32_t current = read_be16(bytes + offset + 4u + middle * 2u);
            if (glyph < current)
                high = middle;
            else if (glyph > current)
                low = middle + 1u;
            else {
                *out_index = middle;
                *out_count = count;
                return FONT_ENGINE_OK;
            }
        }
        *out_count = count;
        return FONT_ENGINE_NOT_FOUND;
    }
    if (format != 2u || count > (length - offset - 4u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    low = 0u;
    high = count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        const unsigned char *range = bytes + offset + 4u + middle * 6u;
        uint32_t first = read_be16(range);
        uint32_t last = read_be16(range + 2u);
        if (first > last)
            return FONT_ENGINE_INVALID_FONT;
        if (glyph < first)
            high = middle;
        else if (glyph > last)
            low = middle + 1u;
        else {
            *out_index = read_be16(range + 4u) + glyph - first;
            *out_count = 0xffffu;
            return FONT_ENGINE_OK;
        }
    }
    *out_count = 0xffffu;
    return FONT_ENGINE_NOT_FOUND;
}

static FontEngineStatus cursive_subtable(const SfntGposPlan *plan, uint32_t subtable,
                                            uint32_t first_glyph, uint32_t second_glyph, double *out_x,
                                            double *out_y)
{
    const unsigned char *bytes = plan->bytes;
    uint32_t coverage, first_index, second_index, first_anchor, second_anchor;
    uint16_t coverage_count, entry_count;
    double first_x, first_y, second_x, second_y;
    FontEngineStatus status;
    if (!has_bytes(plan->length, subtable, 6u))
        return FONT_ENGINE_INVALID_FONT;
    if (read_be16(bytes + subtable) != 1u)
        return FONT_ENGINE_UNSUPPORTED;
    coverage = subtable + read_be16(bytes + subtable + 2u);
    entry_count = read_be16(bytes + subtable + 4u);
    if (coverage == subtable || entry_count > (plan->length - subtable - 6u) / 4u)
        return FONT_ENGINE_INVALID_FONT;
    status = find_coverage_index(bytes, plan->length, coverage, first_glyph, &first_index, &coverage_count);
    if (status == FONT_ENGINE_NOT_FOUND)
        return status;
    if (status != FONT_ENGINE_OK)
        return status;
    if (coverage_count != 0xffffu && coverage_count != entry_count)
        return FONT_ENGINE_INVALID_FONT;
    if (first_index >= entry_count)
        return FONT_ENGINE_INVALID_FONT;
    status = find_coverage_index(bytes, plan->length, coverage, second_glyph, &second_index, &coverage_count);
    if (status == FONT_ENGINE_NOT_FOUND)
        return status;
    if (status != FONT_ENGINE_OK)
        return status;
    if (coverage_count != 0xffffu && coverage_count != entry_count)
        return FONT_ENGINE_INVALID_FONT;
    if (second_index >= entry_count)
        return FONT_ENGINE_INVALID_FONT;
    first_anchor = read_be16(bytes + subtable + 6u + first_index * 4u + 2u);
    second_anchor = read_be16(bytes + subtable + 6u + second_index * 4u);
    if (first_anchor == 0u || second_anchor == 0u)
        return FONT_ENGINE_NOT_FOUND;
    if (first_anchor > plan->length - subtable || second_anchor > plan->length - subtable)
        return FONT_ENGINE_INVALID_FONT;
    status = fe_sfnt_gpos_read_anchor(plan, subtable + first_anchor, first_glyph, &first_x, &first_y);
    if (status != FONT_ENGINE_OK)
        return status;
    status = fe_sfnt_gpos_read_anchor(plan, subtable + second_anchor, second_glyph, &second_x, &second_y);
    if (status != FONT_ENGINE_OK)
        return status;
    *out_x = first_x - second_x;
    *out_y = first_y - second_y;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gpos_cursive_adjustment(const SfntGposPlan *plan, uint16_t lookup_index,
                                                     uint32_t first_glyph, uint32_t second_glyph,
                                                     double *out_x, double *out_y, uint16_t *out_flags)
{
    const unsigned char *bytes;
    uint32_t lookup, index;
    uint16_t lookup_type, subtable_count;
    if (plan == 0 || out_x == 0 || out_y == 0 || out_flags == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_x = 0;
    *out_y = 0;
    *out_flags = 0u;
    if (lookup_index >= plan->lookup_count ||
        !has_bytes(plan->length, plan->lookup_list_offset, 2u + (uint32_t)plan->lookup_count * 2u))
        return FONT_ENGINE_INVALID_FONT;
    bytes = plan->bytes;
    lookup = plan->lookup_list_offset +
             read_be16(bytes + plan->lookup_list_offset + 2u + (uint32_t)lookup_index * 2u);
    if (!has_bytes(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    lookup_type = read_be16(bytes + lookup);
    *out_flags = read_be16(bytes + lookup + 2u);
    subtable_count = read_be16(bytes + lookup + 4u);
    if ((*out_flags & (uint16_t)~0xff1fu) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (lookup_type != 3u && lookup_type != 9u)
        return FONT_ENGINE_UNSUPPORTED;
    if (subtable_count > (plan->length - lookup - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < subtable_count; ++index) {
        uint32_t subtable = lookup + read_be16(bytes + lookup + 6u + index * 2u);
        FontEngineStatus status;
        if (lookup_type == 9u) {
            uint32_t extension_offset;
            if (!has_bytes(plan->length, subtable, 8u) || read_be16(bytes + subtable) != 1u)
                return FONT_ENGINE_INVALID_FONT;
            if (read_be16(bytes + subtable + 2u) != 3u)
                return FONT_ENGINE_UNSUPPORTED;
            extension_offset = read_be32(bytes + subtable + 4u);
            if (extension_offset == 0u || extension_offset > plan->length - subtable)
                return FONT_ENGINE_INVALID_FONT;
            subtable += extension_offset;
        }
        status = cursive_subtable(plan, subtable, first_glyph, second_glyph, out_x, out_y);
        if (status == FONT_ENGINE_NOT_FOUND)
            continue;
        return status;
    }
    return FONT_ENGINE_NOT_FOUND;
}
