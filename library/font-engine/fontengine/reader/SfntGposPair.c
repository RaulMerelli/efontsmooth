#include "fontengine/reader/SfntGpos.h"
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

static int32_t read_be16_signed(const unsigned char *bytes)
{
    uint16_t value = read_be16(bytes);
    return (value & 0x8000u) != 0u ? (int32_t)value - 65536 : (int32_t)value;
}

static int has_bytes(uint32_t length, uint32_t offset, uint32_t count)
{
    return offset <= length && count <= length - offset;
}

static FontEngineStatus coverage_index(const unsigned char *bytes, uint32_t length, uint32_t offset,
                                          uint32_t glyph, uint32_t *out_index)
{
    uint16_t format, count;
    uint32_t low, high;
    *out_index = 0xffffffffu;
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
                return FONT_ENGINE_OK;
            }
        }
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
        if (glyph < first)
            high = middle;
        else if (glyph > last)
            low = middle + 1u;
        else {
            *out_index = read_be16(range + 4u) + glyph - first;
            return FONT_ENGINE_OK;
        }
    }
    return FONT_ENGINE_NOT_FOUND;
}

static FontEngineStatus class_value(const unsigned char *bytes, uint32_t length, uint32_t offset,
                                       uint32_t glyph, uint16_t *out_class)
{
    uint16_t format, count;
    uint32_t low, high;
    *out_class = 0u;
    if (!has_bytes(length, offset, 4u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(bytes + offset);
    if (format == 1u) {
        uint32_t first;
        if (!has_bytes(length, offset, 6u))
            return FONT_ENGINE_INVALID_FONT;
        first = read_be16(bytes + offset + 2u);
        count = read_be16(bytes + offset + 4u);
        if (count > (length - offset - 6u) / 2u)
            return FONT_ENGINE_INVALID_FONT;
        if (glyph >= first && glyph - first < count)
            *out_class = read_be16(bytes + offset + 6u + (glyph - first) * 2u);
        return FONT_ENGINE_OK;
    }
    if (format != 2u)
        return FONT_ENGINE_INVALID_FONT;
    count = read_be16(bytes + offset + 2u);
    if (count > (length - offset - 4u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    low = 0u;
    high = count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        const unsigned char *range = bytes + offset + 4u + middle * 6u;
        uint32_t first = read_be16(range);
        uint32_t last = read_be16(range + 2u);
        if (glyph < first)
            high = middle;
        else if (glyph > last)
            low = middle + 1u;
        else {
            *out_class = read_be16(range + 4u);
            break;
        }
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus pair_position_format_one(const SfntGposPlan *plan,
                                                    const unsigned char *bytes, uint32_t length,
                                                    uint32_t subtable, uint32_t first_glyph,
                                                    uint32_t second_glyph,
                                                    SfntGposAdjustment *out_adjustment, int *out_found)
{
    uint16_t first_format, second_format, pair_set_count;
    uint32_t first_size, second_size, cover_index, pair_set, pair_count, low, high;
    FontEngineStatus status;
    if (!has_bytes(length, subtable, 10u))
        return FONT_ENGINE_INVALID_FONT;
    first_format = read_be16(bytes + subtable + 4u);
    second_format = read_be16(bytes + subtable + 6u);
    first_size = fe_sfnt_gpos_value_record_size(first_format);
    second_size = fe_sfnt_gpos_value_record_size(second_format);
    if (first_size == 0xffffffffu || second_size == 0xffffffffu)
        return FONT_ENGINE_UNSUPPORTED;
    pair_set_count = read_be16(bytes + subtable + 8u);
    if (pair_set_count > (length - subtable - 10u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    status =
        coverage_index(bytes, length, subtable + read_be16(bytes + subtable + 2u), first_glyph, &cover_index);
    if (status == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        return status;
    if (cover_index >= pair_set_count)
        return FONT_ENGINE_INVALID_FONT;
    pair_set = subtable + read_be16(bytes + subtable + 10u + cover_index * 2u);
    if (!has_bytes(length, pair_set, 2u))
        return FONT_ENGINE_INVALID_FONT;
    pair_count = read_be16(bytes + pair_set);
    if (pair_count > (length - pair_set - 2u) / (2u + first_size + second_size))
        return FONT_ENGINE_INVALID_FONT;
    low = 0u;
    high = pair_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        uint32_t record = pair_set + 2u + middle * (2u + first_size + second_size);
        uint32_t glyph = read_be16(bytes + record);
        if (second_glyph < glyph)
            high = middle;
        else if (second_glyph > glyph)
            low = middle + 1u;
        else {
            double values[4] = {0.0, 0.0, 0.0, 0.0};
            status = fe_sfnt_gpos_read_value_record(plan, pair_set, record + 2u, first_format, values);
            if (status != FONT_ENGINE_OK)
                return status;
            out_adjustment->x_placement[0] += values[0];
            out_adjustment->y_placement[0] += values[1];
            out_adjustment->x_advance[0] += values[2];
            out_adjustment->y_advance[0] += values[3];
            memset(values, 0, sizeof(values));
            status = fe_sfnt_gpos_read_value_record(plan, pair_set, record + 2u + first_size, second_format,
                                                     values);
            if (status != FONT_ENGINE_OK)
                return status;
            out_adjustment->x_placement[1] += values[0];
            out_adjustment->y_placement[1] += values[1];
            out_adjustment->x_advance[1] += values[2];
            out_adjustment->y_advance[1] += values[3];
            *out_found = 1;
            return FONT_ENGINE_OK;
        }
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus pair_position_format_two(const SfntGposPlan *plan,
                                                    const unsigned char *bytes, uint32_t length,
                                                    uint32_t subtable, uint32_t first_glyph,
                                                    uint32_t second_glyph,
                                                    SfntGposAdjustment *out_adjustment, int *out_found)
{
    uint16_t first_format, second_format, first_count, second_count, first_class, second_class;
    uint32_t first_size, second_size, matrix, record;
    double values[4] = {0.0, 0.0, 0.0, 0.0};
    FontEngineStatus status;
    if (!has_bytes(length, subtable, 16u))
        return FONT_ENGINE_INVALID_FONT;
    first_format = read_be16(bytes + subtable + 4u);
    second_format = read_be16(bytes + subtable + 6u);
    first_size = fe_sfnt_gpos_value_record_size(first_format);
    second_size = fe_sfnt_gpos_value_record_size(second_format);
    if (first_size == 0xffffffffu || second_size == 0xffffffffu)
        return FONT_ENGINE_UNSUPPORTED;
    status = coverage_index(bytes, length, subtable + read_be16(bytes + subtable + 2u), first_glyph, &matrix);
    if (status == FONT_ENGINE_NOT_FOUND)
        return FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK)
        return status;
    status =
        class_value(bytes, length, subtable + read_be16(bytes + subtable + 8u), first_glyph, &first_class);
    if (status != FONT_ENGINE_OK)
        return status;
    status =
        class_value(bytes, length, subtable + read_be16(bytes + subtable + 10u), second_glyph, &second_class);
    if (status != FONT_ENGINE_OK)
        return status;
    first_count = read_be16(bytes + subtable + 12u);
    second_count = read_be16(bytes + subtable + 14u);
    if (first_class >= first_count || second_class >= second_count)
        return FONT_ENGINE_INVALID_FONT;
    matrix = subtable + 16u;
    if (first_size + second_size == 0u) {
        *out_found = 1;
        return FONT_ENGINE_OK;
    }
    if ((uint32_t)first_count * second_count > (length - matrix) / (first_size + second_size))
        return FONT_ENGINE_INVALID_FONT;
    record = matrix + ((uint32_t)first_class * second_count + second_class) * (first_size + second_size);
    status = fe_sfnt_gpos_read_value_record(plan, subtable, record, first_format, values);
    if (status != FONT_ENGINE_OK)
        return status;
    out_adjustment->x_placement[0] += values[0];
    out_adjustment->y_placement[0] += values[1];
    out_adjustment->x_advance[0] += values[2];
    out_adjustment->y_advance[0] += values[3];
    memset(values, 0, sizeof(values));
    status = fe_sfnt_gpos_read_value_record(plan, subtable, record + first_size, second_format, values);
    if (status != FONT_ENGINE_OK)
        return status;
    out_adjustment->x_placement[1] += values[0];
    out_adjustment->y_placement[1] += values[1];
    out_adjustment->x_advance[1] += values[2];
    out_adjustment->y_advance[1] += values[3];
    *out_found = 1;
    return FONT_ENGINE_OK;
}

static FontEngineStatus pair_position_subtable(const SfntGposPlan *plan,
                                                  const unsigned char *bytes, uint32_t length,
                                                  uint32_t subtable, uint32_t first_glyph,
                                                  uint32_t second_glyph,
                                                  SfntGposAdjustment *out_adjustment, int *out_found)
{
    uint16_t format;
    if (!has_bytes(length, subtable, 2u))
        return FONT_ENGINE_INVALID_FONT;
    format = read_be16(bytes + subtable);
    if (format == 1u)
        return pair_position_format_one(plan, bytes, length, subtable, first_glyph, second_glyph, out_adjustment,
                                        out_found);
    if (format == 2u)
        return pair_position_format_two(plan, bytes, length, subtable, first_glyph, second_glyph, out_adjustment,
                                        out_found);
    return FONT_ENGINE_UNSUPPORTED;
}

static FontEngineStatus chain_position_format_three(const SfntGposPlan *plan, uint32_t subtable,
                                                       uint32_t first_glyph, uint32_t second_glyph)
{
    const unsigned char *bytes = plan->bytes;
    uint32_t length = plan->length;
    uint32_t position, index, input_count, record_count;
    uint16_t backtrack_count, lookahead_count;
    FontEngineStatus status;
    if (!has_bytes(length, subtable, 6u) || read_be16(bytes + subtable) != 3u)
        return FONT_ENGINE_UNSUPPORTED;
    position = subtable + 2u;
    backtrack_count = read_be16(bytes + position);
    position += 2u;
    if (backtrack_count > (length - position) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < backtrack_count; ++index) {
        uint32_t coverage_offset = read_be16(bytes + position + index * 2u);
        uint32_t coverage_index_value;
        if (coverage_offset > length - subtable)
            return FONT_ENGINE_INVALID_FONT;
        status = coverage_index(bytes, length, subtable + coverage_offset, 0x10000u, &coverage_index_value);
        if (status != FONT_ENGINE_NOT_FOUND)
            return status == FONT_ENGINE_OK ? FONT_ENGINE_INVALID_FONT : status;
    }
    position += (uint32_t)backtrack_count * 2u;
    if (!has_bytes(length, position, 2u))
        return FONT_ENGINE_INVALID_FONT;
    input_count = read_be16(bytes + position);
    position += 2u;
    if (input_count == 0u || input_count > (length - position) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < input_count; ++index) {
        uint32_t coverage_offset = read_be16(bytes + position + index * 2u);
        uint32_t coverage_index_value;
        if (coverage_offset > length - subtable)
            return FONT_ENGINE_INVALID_FONT;
        status = coverage_index(bytes, length, subtable + coverage_offset, first_glyph, &coverage_index_value);
        if (status != FONT_ENGINE_OK && status != FONT_ENGINE_NOT_FOUND)
            return status;
        status =
            coverage_index(bytes, length, subtable + coverage_offset, second_glyph, &coverage_index_value);
        if (status != FONT_ENGINE_OK && status != FONT_ENGINE_NOT_FOUND)
            return status;
    }
    position += input_count * 2u;
    if (!has_bytes(length, position, 2u))
        return FONT_ENGINE_INVALID_FONT;
    lookahead_count = read_be16(bytes + position);
    position += 2u;
    if (lookahead_count > (length - position) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < lookahead_count; ++index) {
        uint32_t coverage_offset = read_be16(bytes + position + index * 2u);
        uint32_t coverage_index_value;
        if (coverage_offset > length - subtable)
            return FONT_ENGINE_INVALID_FONT;
        status = coverage_index(bytes, length, subtable + coverage_offset, 0x10000u, &coverage_index_value);
        if (status != FONT_ENGINE_NOT_FOUND)
            return status == FONT_ENGINE_OK ? FONT_ENGINE_INVALID_FONT : status;
    }
    position += (uint32_t)lookahead_count * 2u;
    if (!has_bytes(length, position, 2u))
        return FONT_ENGINE_INVALID_FONT;
    record_count = read_be16(bytes + position);
    position += 2u;
    if (record_count > (length - position) / 4u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < record_count; ++index) {
        uint16_t sequence_index = read_be16(bytes + position + index * 4u);
        uint16_t lookup_index = read_be16(bytes + position + index * 4u + 2u);
        if ((uint32_t)sequence_index >= input_count)
            return FONT_ENGINE_INVALID_FONT;
        if (lookup_index >= plan->lookup_count)
            return FONT_ENGINE_INVALID_FONT;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gpos_pair_lookup_adjustment_next(const SfntGposPlan *plan, uint16_t lookup_index,
                                                              uint32_t first_glyph, uint32_t second_glyph,
                                                              SfntGposAdjustment *out_adjustment,
                                                              int *out_consume_second)
{
    const unsigned char *bytes = plan->bytes;
    uint32_t lookup_list = plan->lookup_list_offset;
    uint32_t lookup, subtable_count, index;
    uint16_t lookup_type, lookup_flags;
    if (out_consume_second != 0)
        *out_consume_second = 0;
    if (lookup_index >= plan->lookup_count)
        return FONT_ENGINE_INVALID_FONT;
    lookup = lookup_list + read_be16(bytes + lookup_list + 2u + (uint32_t)lookup_index * 2u);
    if (!has_bytes(plan->length, lookup, 6u))
        return FONT_ENGINE_INVALID_FONT;
    lookup_type = read_be16(bytes + lookup);
    lookup_flags = read_be16(bytes + lookup + 2u);
    subtable_count = read_be16(bytes + lookup + 4u);
    if ((lookup_flags & ~0xff1fu) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (subtable_count > (plan->length - lookup - 6u) / 2u)
        return FONT_ENGINE_INVALID_FONT;
    if (lookup_type != 2u && lookup_type != 8u && lookup_type != 9u)
        return FONT_ENGINE_UNSUPPORTED;
    for (index = 0u; index < subtable_count; ++index) {
        uint32_t subtable = lookup + read_be16(bytes + lookup + 6u + index * 2u);
        int found = 0;
        FontEngineStatus status;
        if (lookup_type == 9u) {
            uint32_t extension_offset;
            uint16_t extension_type;
            if (!has_bytes(plan->length, subtable, 8u))
                return FONT_ENGINE_INVALID_FONT;
            if (read_be16(bytes + subtable) != 1u)
                return FONT_ENGINE_UNSUPPORTED;
            extension_type = read_be16(bytes + subtable + 2u);
            extension_offset = read_be32(bytes + subtable + 4u);
            if (extension_offset > plan->length - subtable)
                return FONT_ENGINE_INVALID_FONT;
            subtable += extension_offset;
            if (extension_type == 8u) {
                status = chain_position_format_three(plan, subtable, first_glyph, second_glyph);
                if (status != FONT_ENGINE_OK)
                    return status;
                continue;
            }
            if (extension_type != 2u)
                return FONT_ENGINE_UNSUPPORTED;
        } else if (lookup_type == 8u) {
            status = chain_position_format_three(plan, subtable, first_glyph, second_glyph);
            if (status != FONT_ENGINE_OK)
                return status;
            continue;
        }
        status = pair_position_subtable(plan, bytes, plan->length, subtable, first_glyph, second_glyph,
                                        out_adjustment, &found);
        if (status != FONT_ENGINE_OK)
            return status;
        if (found) {
            if (out_consume_second != 0)
                *out_consume_second = read_be16(bytes + subtable + 6u) != 0u;
            break;
        }
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gpos_pair_lookup_adjustment(const SfntGposPlan *plan, uint16_t lookup_index,
                                                         uint32_t first_glyph, uint32_t second_glyph,
                                                         SfntGposAdjustment *out_adjustment)
{
    return fe_sfnt_gpos_pair_lookup_adjustment_next(plan, lookup_index, first_glyph, second_glyph,
                                                     out_adjustment, 0);
}

FontEngineStatus fe_sfnt_gpos_pair_adjustment(const SfntGposPlan *plan, uint32_t first_glyph,
                                                  uint32_t second_glyph,
                                                  SfntGposAdjustment *out_adjustment)
{
    uint32_t index;
    if (plan == 0 || out_adjustment == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_adjustment, 0, sizeof(*out_adjustment));
    if (!plan->active)
        return FONT_ENGINE_OK;
    for (index = 0u; index < plan->feature_lookup_count; ++index) {
        FontEngineStatus status = fe_sfnt_gpos_pair_lookup_adjustment(
            plan, plan->lookup_indices[index], first_glyph, second_glyph, out_adjustment);
        if (status != FONT_ENGINE_OK) {
            memset(out_adjustment, 0, sizeof(*out_adjustment));
            return status;
        }
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_gpos_vertical_pair_adjustment(const SfntGposPlan *plan, uint32_t first_glyph,
                                                           uint32_t second_glyph,
                                                           SfntGposAdjustment *out_adjustment)
{
    uint32_t index;
    if (plan == 0 || out_adjustment == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_adjustment, 0, sizeof(*out_adjustment));
    if (!plan->vertical_active)
        return FONT_ENGINE_OK;
    for (index = 0u; index < plan->vertical_lookup_count; ++index) {
        FontEngineStatus status = fe_sfnt_gpos_pair_lookup_adjustment(
            plan, plan->vertical_lookup_indices[index], first_glyph, second_glyph, out_adjustment);
        if (status != FONT_ENGINE_OK) {
            memset(out_adjustment, 0, sizeof(*out_adjustment));
            return status;
        }
    }
    return FONT_ENGINE_OK;
}
