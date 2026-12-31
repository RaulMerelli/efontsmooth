#include "fontengine/reader/AmigaHunkReader.h"

#include <stdint.h>

static int range_fits(uint32_t offset, uint64_t length, uint32_t limit)
{
    return (uint64_t)offset + length <= limit;
}

static uint16_t read_be16(const unsigned char *bytes, uint32_t offset)
{
    return (uint16_t)(((uint16_t)bytes[offset] << 8) | bytes[offset + 1u]);
}

static uint32_t read_be32(const unsigned char *bytes, uint32_t offset)
{
    return ((uint32_t)bytes[offset] << 24) | ((uint32_t)bytes[offset + 1u] << 16) |
           ((uint32_t)bytes[offset + 2u] << 8) | bytes[offset + 3u];
}

static int skip_symbols(const unsigned char *bytes, uint32_t size, uint32_t *cursor)
{
    while (range_fits(*cursor, 4u, size)) {
        uint32_t words = read_be32(bytes, *cursor);
        uint64_t length;
        *cursor += 4u;
        if (words == 0u)
            return 1;
        length = (uint64_t)words * 4u + 4u;
        if (!range_fits(*cursor, length, size))
            return 0;
        *cursor += (uint32_t)length;
    }
    return 0;
}

static int skip_debug(const unsigned char *bytes, uint32_t size, uint32_t *cursor)
{
    uint32_t words;
    uint64_t length;
    if (!range_fits(*cursor, 4u, size))
        return 0;
    words = read_be32(bytes, *cursor);
    *cursor += 4u;
    length = (uint64_t)words * 4u;
    if (!range_fits(*cursor, length, size))
        return 0;
    *cursor += (uint32_t)length;
    return 1;
}

static int skip_reloc32(const unsigned char *bytes, uint32_t size, uint32_t *cursor, uint32_t code_length)
{
    uint32_t groups;
    for (groups = 0u; groups < 65536u; ++groups) {
        uint32_t count, item;
        if (!range_fits(*cursor, 4u, size))
            return 0;
        count = read_be32(bytes, *cursor);
        *cursor += 4u;
        if (count == 0u)
            return 1;
        if (!range_fits(*cursor, 4u, size) || read_be32(bytes, *cursor) != 0u)
            return 0;
        *cursor += 4u;
        if (!range_fits(*cursor, (uint64_t)count * 4u, size))
            return 0;
        for (item = 0u; item < count; ++item) {
            uint32_t offset = read_be32(bytes, *cursor);
            *cursor += 4u;
            if ((offset & 1u) != 0u || offset > code_length - 4u)
                return 0;
        }
    }
    return 0;
}

static int skip_reloc32_short(const unsigned char *bytes, uint32_t size, uint32_t *cursor,
                              uint32_t code_length)
{
    uint32_t groups, words = 0u;
    for (groups = 0u; groups < 65536u; ++groups) {
        uint16_t count;
        uint32_t item;
        if (!range_fits(*cursor, 2u, size))
            return 0;
        count = read_be16(bytes, *cursor);
        *cursor += 2u;
        ++words;
        if (count == 0u)
            break;
        if (!range_fits(*cursor, 2u, size) || read_be16(bytes, *cursor) != 0u)
            return 0;
        *cursor += 2u;
        ++words;
        if (!range_fits(*cursor, (uint64_t)count * 2u, size))
            return 0;
        for (item = 0u; item < count; ++item) {
            uint32_t offset = read_be16(bytes, *cursor);
            *cursor += 2u;
            ++words;
            if ((offset & 1u) != 0u || offset > code_length - 4u)
                return 0;
        }
        if (groups == 65535u)
            return 0;
    }
    if (groups == 65536u)
        return 0;
    if ((words & 1u) != 0u) {
        if (!range_fits(*cursor, 2u, size) || read_be16(bytes, *cursor) != 0u)
            return 0;
        *cursor += 2u;
    }
    return 1;
}

int fe_amiga_locate_hunk_code(const unsigned char *bytes, uint32_t size, const unsigned char **out_code,
                               uint32_t *out_length)
{
    uint32_t cursor = 4u, names, allocation_words, code_words, code_length;
    uint32_t hunk_count, first_hunk, last_hunk, allocation;
    int ended = 0;
    if (size < 48u || read_be32(bytes, 0u) != 0x000003f3u)
        return 0;
    for (names = 0u; names < 4096u; ++names) {
        uint32_t words, name_bytes;
        if (!range_fits(cursor, 4u, size))
            return 0;
        words = read_be32(bytes, cursor);
        cursor += 4u;
        if (words == 0u)
            break;
        if (words > UINT32_MAX / 4u)
            return 0;
        name_bytes = words * 4u;
        if (!range_fits(cursor, name_bytes, size))
            return 0;
        cursor += name_bytes;
        if (names == 4095u)
            return 0;
    }
    if (!range_fits(cursor, 16u, size))
        return 0;
    hunk_count = read_be32(bytes, cursor);
    first_hunk = read_be32(bytes, cursor + 4u);
    last_hunk = read_be32(bytes, cursor + 8u);
    allocation = read_be32(bytes, cursor + 12u);
    allocation_words = allocation & 0x3fffffffu;
    cursor += 16u;
    if (hunk_count != 1u || first_hunk != 0u || last_hunk != 0u || allocation_words == 0u ||
        (allocation & 0xc0000000u) == 0xc0000000u || !range_fits(cursor, 8u, size) ||
        (read_be32(bytes, cursor) & 0x3fffffffu) != 0x3e9u)
        return 0;
    code_words = read_be32(bytes, cursor + 4u) & 0x3fffffffu;
    cursor += 8u;
    if (code_words == 0u || code_words > UINT32_MAX / 4u)
        return 0;
    code_length = code_words * 4u;
    if (!range_fits(cursor, code_length, size) || code_length > allocation_words * (uint64_t)4u ||
        code_length < 110u)
        return 0;
    *out_code = bytes + cursor;
    *out_length = code_length;
    cursor += code_length;
    while (range_fits(cursor, 4u, size)) {
        uint32_t tag = read_be32(bytes, cursor) & 0x3fffffffu;
        cursor += 4u;
        if (tag == 0x3f2u) {
            ended = 1;
            break;
        }
        if (tag == 0x3ecu) {
            if (!skip_reloc32(bytes, size, &cursor, code_length))
                return 0;
        } else if (tag == 0x3fcu) {
            if (!skip_reloc32_short(bytes, size, &cursor, code_length))
                return 0;
        } else if (tag == 0x3f0u) {
            if (!skip_symbols(bytes, size, &cursor))
                return 0;
        } else if (tag == 0x3f1u) {
            if (!skip_debug(bytes, size, &cursor))
                return 0;
        } else {
            return 0;
        }
    }
    if (!ended)
        return 0;
    while (cursor < size) {
        if (bytes[cursor++] != 0u)
            return 0;
    }
    return 1;
}
