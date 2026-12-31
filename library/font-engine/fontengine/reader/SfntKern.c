#include "fontengine/reader/SfntKern.h"

#include <limits.h>

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int16_t read_be16_signed(const unsigned char *bytes)
{
    uint16_t value = read_be16(bytes);
    if ((value & 0x8000u) != 0u)
        return (int16_t)((int32_t)value - 65536);
    return (int16_t)value;
}

static int accumulate_adjustment(int32_t *total, int32_t value)
{
    if ((value > 0 && *total > INT32_MAX - value) ||
        (value < 0 && *total < INT32_MIN - value))
        return 0;
    *total += value;
    return 1;
}

static int add_format_zero(const unsigned char *subtable, uint32_t length, uint32_t header_size,
                           uint32_t left_glyph, uint32_t right_glyph, int32_t *out_adjustment)
{
    uint32_t pair_count, low, high;
    uint32_t key;
    if (header_size > length || length - header_size < 8u)
        return 0;
    pair_count = read_be16(subtable + header_size);
    if (pair_count > (length - header_size - 8u) / 6u)
        return 0;
    if (left_glyph > 0xffffu || right_glyph > 0xffffu)
        return 1;
    key = (left_glyph << 16) | right_glyph;
    low = 0u;
    high = pair_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        const unsigned char *pair = subtable + header_size + 8u + middle * 6u;
        uint32_t pair_key = ((uint32_t)read_be16(pair) << 16) | read_be16(pair + 2u);
        if (key < pair_key)
            high = middle;
        else if (key > pair_key)
            low = middle + 1u;
        else {
            *out_adjustment = read_be16_signed(pair + 4u);
            break;
        }
    }
    return 1;
}

static int class_table_value(const unsigned char *subtable, uint32_t length, uint32_t table_limit,
                             uint32_t offset, uint32_t glyph, uint32_t value_limit,
                             uint32_t alignment, uint32_t *out_value)
{
    uint32_t first, count, index;
    if (offset > table_limit || table_limit - offset < 4u || table_limit > length)
        return 0;
    first = read_be16(subtable + offset);
    count = read_be16(subtable + offset + 2u);
    if (count > (table_limit - offset - 4u) / 2u)
        return 0;
    for (index = 0u; index < count; ++index) {
        uint32_t value = read_be16(subtable + offset + 4u + index * 2u);
        if (value >= value_limit || value % alignment != 0u)
            return 0;
    }
    *out_value = 0u;
    if (glyph >= first && glyph - first < count)
        *out_value = read_be16(subtable + offset + 4u + (glyph - first) * 2u);
    return 1;
}

static int add_format_two(const unsigned char *subtable, uint32_t length, uint32_t header_size,
                          uint32_t left_glyph,
                          uint32_t right_glyph, int32_t *out_adjustment)
{
    uint32_t row_width, left_offset, right_offset, array_offset;
    uint32_t array_length, left_class, right_class, offset;
    if (header_size > length || length - header_size < 8u)
        return 0;
    row_width = read_be16(subtable + header_size);
    left_offset = read_be16(subtable + header_size + 2u);
    right_offset = read_be16(subtable + header_size + 4u);
    array_offset = read_be16(subtable + header_size + 6u);
    if (row_width < 2u || (row_width & 1u) != 0u || array_offset > length)
        return 0;
    array_length = length - array_offset;
    if (left_offset < header_size + 8u || right_offset < header_size + 8u ||
        array_offset < header_size + 8u || array_length < row_width)
        return 0;
    if (!class_table_value(subtable, length, array_offset, left_offset, left_glyph,
                           array_length - row_width + 1u, row_width, &left_class) ||
        !class_table_value(subtable, length, array_offset, right_offset, right_glyph,
                           row_width - 1u, 2u, &right_class) ||
        right_class > row_width - 2u || left_class > array_length - row_width)
        return 0;
    offset = array_offset + left_class + right_class;
    if (offset > length || length - offset < 2u)
        return 0;
    *out_adjustment = read_be16_signed(subtable + offset);
    return 1;
}

static int add_format_three(const unsigned char *subtable, uint32_t length, uint32_t left_glyph,
                            uint32_t right_glyph, int32_t *out_adjustment)
{
    uint32_t glyph_count, value_count, left_class_count, right_class_count;
    uint32_t values_offset, left_classes_offset, right_classes_offset, indices_offset;
    uint32_t left_class, right_class, value_index, matrix_count, required;
    if (length < 14u)
        return 0;
    glyph_count = read_be16(subtable + 8u);
    value_count = subtable[10u];
    left_class_count = subtable[11u];
    right_class_count = subtable[12u];
    if (subtable[13u] != 0u || glyph_count == 0u || value_count == 0u ||
        left_class_count == 0u || right_class_count == 0u)
        return 0;
    matrix_count = left_class_count * right_class_count;
    values_offset = 14u;
    left_classes_offset = values_offset + value_count * 2u;
    right_classes_offset = left_classes_offset + glyph_count;
    indices_offset = right_classes_offset + glyph_count;
    required = indices_offset + matrix_count;
    if (required < indices_offset || required > length)
        return 0;
    if (left_glyph >= glyph_count || right_glyph >= glyph_count)
        return 1;
    left_class = subtable[left_classes_offset + left_glyph];
    right_class = subtable[right_classes_offset + right_glyph];
    if (left_class >= left_class_count || right_class >= right_class_count)
        return 0;
    value_index = subtable[indices_offset + left_class * right_class_count + right_class];
    if (value_index >= value_count)
        return 0;
    *out_adjustment = read_be16_signed(subtable + values_offset + value_index * 2u);
    return 1;
}

static FontEngineStatus apple_kern_adjustment(const unsigned char *bytes, uint32_t length,
                                                 uint32_t left_glyph, uint32_t right_glyph,
                                                 int32_t *out_adjustment)
{
    uint32_t position = 8u, subtable_count, index;
    int32_t adjustment = 0;
    if (length < 8u)
        return FONT_ENGINE_INVALID_FONT;
    subtable_count = ((uint32_t)bytes[4] << 24) | ((uint32_t)bytes[5] << 16) |
                     ((uint32_t)bytes[6] << 8) | bytes[7];
    for (index = 0u; index < subtable_count; ++index) {
        uint32_t subtable_length, format;
        uint16_t coverage;
        int32_t value = 0;
        if (position > length || length - position < 8u)
            return FONT_ENGINE_INVALID_FONT;
        subtable_length = ((uint32_t)bytes[position] << 24) | ((uint32_t)bytes[position + 1u] << 16) |
                          ((uint32_t)bytes[position + 2u] << 8) | bytes[position + 3u];
        coverage = read_be16(bytes + position + 4u);
        format = coverage & 0x00ffu;
        if (subtable_length < 8u || subtable_length > length - position ||
            (coverage & 0x1f00u) != 0u)
            return FONT_ENGINE_INVALID_FONT;
        if ((coverage & 0x2000u) != 0u)
            return FONT_ENGINE_UNSUPPORTED;
        if ((coverage & 0xc000u) == 0u) {
            if (format == 3u) {
                if (!add_format_three(bytes + position, subtable_length, left_glyph, right_glyph, &value))
                    return FONT_ENGINE_INVALID_FONT;
            } else if (format == 0u) {
                if (!add_format_zero(bytes + position, subtable_length, 8u,
                                     left_glyph, right_glyph, &value))
                    return FONT_ENGINE_INVALID_FONT;
            } else if (format == 2u) {
                if (!add_format_two(bytes + position, subtable_length, 8u,
                                    left_glyph, right_glyph, &value))
                    return FONT_ENGINE_INVALID_FONT;
            } else {
                return FONT_ENGINE_UNSUPPORTED;
            }
            if (!accumulate_adjustment(&adjustment, value))
                return FONT_ENGINE_INVALID_FONT;
        }
        position += subtable_length;
    }
    *out_adjustment = adjustment;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_kern_adjustment(const SfntDirectory *directory, uint32_t left_glyph,
                                              uint32_t right_glyph, int32_t *out_adjustment)
{
    const SfntTable *table;
    const unsigned char *bytes;
    uint32_t position, subtable_count, index;
    int32_t adjustment = 0;
    if (directory == 0 || out_adjustment == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_adjustment = 0;
    table = fe_sfnt_directory_find(directory, 0x6b65726eu);
    if (table == 0)
        return FONT_ENGINE_OK;
    bytes = directory->bytes + table->offset;
    if (table->length < 4u)
        return FONT_ENGINE_INVALID_FONT;
    if (read_be16(bytes) == 1u && read_be16(bytes + 2u) == 0u)
        return apple_kern_adjustment(bytes, table->length, left_glyph, right_glyph, out_adjustment);
    if (read_be16(bytes) != 0u)
        return FONT_ENGINE_INVALID_FONT;
    subtable_count = read_be16(bytes + 2u);
    position = 4u;
    for (index = 0u; index < subtable_count; ++index) {
        uint32_t length;
        uint16_t coverage;
        uint32_t flags, format;
        int32_t value = 0;
        if (position > table->length || table->length - position < 6u)
            return FONT_ENGINE_INVALID_FONT;
        length = read_be16(bytes + position + 2u);
        coverage = read_be16(bytes + position + 4u);
        flags = coverage & 0xffu;
        format = coverage >> 8;
        if (length < 6u || length > table->length - position)
            return FONT_ENGINE_INVALID_FONT;
        if ((flags & 1u) != 0u && (flags & 6u) == 0u) {
            if (format == 0u) {
                if (!add_format_zero(bytes + position, length, 6u, left_glyph, right_glyph, &value))
                    return FONT_ENGINE_INVALID_FONT;
            } else if (format == 2u) {
                if (!add_format_two(bytes + position, length, 6u, left_glyph, right_glyph, &value))
                    return FONT_ENGINE_INVALID_FONT;
            } else {
                return FONT_ENGINE_UNSUPPORTED;
            }
            if ((flags & 8u) != 0u)
                adjustment = value;
            else if (!accumulate_adjustment(&adjustment, value))
                return FONT_ENGINE_INVALID_FONT;
        }
        position += length;
    }
    *out_adjustment = adjustment;
    return FONT_ENGINE_OK;
}
