#include "fontengine/reader/AmigaAnimDelta8.h"

#include <string.h>

/* Read an inline big-endian WORD or LONG, advancing only on success. */
static int read_item(const unsigned char *delta, uint32_t length, uint32_t *position, uint32_t width,
                     uint32_t *value)
{
    uint32_t i, result = 0u;
    if (*position > length || width > length - *position)
        return 0;
    for (i = 0u; i < width; ++i)
        result = (result << 8) | delta[(*position)++];
    *value = result;
    return 1;
}

static int apply_plane(const unsigned char *delta, uint32_t length, uint32_t position, uint32_t row_bytes,
                       uint32_t height, uint32_t unit, unsigned char *plane)
{
    uint32_t column;
    if (position < 64u || position >= length)
        return 0;
    for (column = 0u; column < row_bytes;) {
        /* ANIM8's final half-LONG is WORD-compressed, including its opcodes. */
        uint32_t width = row_bytes - column < unit ? 2u : unit;
        uint32_t sign = width == 4u ? 0x80000000u : 0x8000u;
        uint32_t count, i, row = 0u;
        if (!read_item(delta, length, &position, width, &count))
            return 0;
        /* Even a skip consumes one item, so this also bounds the loop. */
        if (count > (length - position) / width)
            return 0;
        for (i = 0u; i < count; ++i) {
            uint32_t op, run, value = 0u, n;
            if (!read_item(delta, length, &position, width, &op))
                return 0;
            if (op != 0u && (op & sign) == 0u) {
                if (op > height - row)
                    return 0;
                row += op;
                continue;
            }
            if (op == 0u) {
                if (!read_item(delta, length, &position, width, &run) ||
                    !read_item(delta, length, &position, width, &value))
                    return 0;
            } else {
                run = op & (sign - 1u);
            }
            if (run > height - row)
                return 0;
            for (n = 0u; n < run; ++n, ++row) {
                uint32_t j;
                if (op != 0u) {
                    if (position > length || width > length - position)
                        return 0;
                    memcpy(plane + row * row_bytes + column, delta + position, width);
                    position += width;
                } else {
                    unsigned char *target = plane + row * row_bytes + column;
                    for (j = 0u; j < width; ++j)
                        target[j] = (unsigned char)(value >> (8u * (width - 1u - j)));
                }
            }
        }
        column += width;
    }
    return 1;
}

int fe_amiga_anim_apply_delta8(const unsigned char *bytes, const AmigaAnimChunks *chunks,
                                uint32_t row_bytes, uint32_t height, uint32_t planes, uint32_t long_words,
                                unsigned char *planar)
{
    const unsigned char *delta = bytes + chunks->delta_offset;
    uint32_t plane, length = chunks->delta_length;
    if (length < 64u || planes > 8u || (row_bytes & 1u) != 0u)
        return 0;
    for (plane = 0u; plane < planes; ++plane) {
        const unsigned char *p = delta + 4u * plane;
        uint32_t offset = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
        if (offset != 0u && !apply_plane(delta, length, offset, row_bytes, height, long_words ? 4u : 2u,
                                         planar + plane * row_bytes * height))
            return 0;
    }
    return 1;
}
