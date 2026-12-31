#include "fontengine/reader/AmigaAnimDelta23.h"

static uint32_t word_at(const unsigned char *data)
{
    return ((uint32_t)data[0] << 8) | data[1];
}

static int apply_plane(const unsigned char *delta, uint32_t length, uint32_t position, uint32_t row_bytes,
                       uint32_t height, uint32_t unit, unsigned char *plane)
{
    uint32_t cursor = 0u, capacity = row_bytes * height / unit;
    if (position < 32u || position >= length)
        return 0;
    for (;;) {
        uint32_t offset, count, n, advance;
        if (length - position < 2u)
            return 0;
        offset = word_at(delta + position);
        position += 2u;
        if (offset == 0xffffu)
            return 1;
        if ((offset & 0x8000u) != 0u) {
            /* The cursor remains on the last written unit of a run. */
            advance = 0x10000u - offset - 2u;
            if (length - position < 2u)
                return 0;
            count = word_at(delta + position);
            position += 2u;
            if (count == 0u)
                return 0;
        } else {
            advance = offset;
            count = 1u;
        }
        if (cursor >= capacity || advance >= capacity - cursor)
            return 0;
        cursor += advance;
        if (count > capacity - cursor || count > (length - position) / unit)
            return 0;
        for (n = 0u; n < count; ++n) {
            uint32_t b, start = (cursor + n) * unit;
            /* LONGs may straddle scanlines when the row is one WORD wide
               or an odd number of WORDs. The plane itself is contiguous. */
            for (b = 0u; b < unit; ++b)
                plane[start + b] = delta[position++];
        }
        cursor += count - 1u;
    }
}

int fe_amiga_anim_apply_delta23(const unsigned char *bytes, const AmigaAnimChunks *chunks,
                                 uint32_t row_bytes, uint32_t height, uint32_t planes, uint32_t long_words,
                                 unsigned char *planar)
{
    const unsigned char *delta = bytes + chunks->delta_offset;
    uint32_t p, length = chunks->delta_length, unit = long_words ? 4u : 2u;
    if (length < 32u || planes > 8u)
        return 0;
    for (p = 0u; p < planes; ++p) {
        const unsigned char *entry = delta + 4u * p;
        uint32_t offset =
            ((uint32_t)entry[0] << 24) | ((uint32_t)entry[1] << 16) | ((uint32_t)entry[2] << 8) | entry[3];
        if (offset != 0u &&
            !apply_plane(delta, length, offset, row_bytes, height, unit, planar + p * row_bytes * height))
            return 0;
    }
    return 1;
}
