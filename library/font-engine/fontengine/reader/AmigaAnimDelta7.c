#include "fontengine/reader/AmigaAnimDelta7.h"

#include <string.h>

/* A long column at the right edge may contain only one destination word.
   The stream still contains a full long, as in the FFmpeg method-7 decoder. */
static int apply_plane(const unsigned char *delta, uint32_t length, uint32_t ops, uint32_t data,
                       uint32_t row_bytes, uint32_t height, uint32_t unit, unsigned char *plane)
{
    uint32_t column;
    if (ops < 64u || ops >= length || (data != 0u && (data < 64u || data > length)))
        return 0;
    for (column = 0u; column < row_bytes; column += unit) {
        uint32_t count, i, row = 0u;
        uint32_t width = row_bytes - column < unit ? row_bytes - column : unit;
        if (ops >= length)
            return 0;
        count = delta[ops++];
        for (i = 0u; i < count; ++i) {
            uint32_t code, run, n, repeat;
            if (ops >= length)
                return 0;
            code = delta[ops++];
            if (code != 0u && code < 128u) {
                if (code > height - row)
                    return 0;
                row += code;
                continue;
            }
            repeat = code == 0u;
            if (repeat) {
                if (ops >= length)
                    return 0;
                run = delta[ops++];
            } else {
                run = code & 127u;
            }
            if (run == 0u || run > height - row || data == 0u)
                return 0;
            if (data > length || unit > length - data)
                return 0;
            for (n = 0u; n < run; ++n, ++row) {
                if (data > length || unit > length - data)
                    return 0;
                memcpy(plane + row * row_bytes + column, delta + data, width);
                if (!repeat)
                    data += unit;
            }
            if (repeat)
                data += unit;
        }
    }
    return 1;
}

int fe_amiga_anim_apply_delta7(const unsigned char *bytes, const AmigaAnimChunks *chunks,
                                uint32_t row_bytes, uint32_t height, uint32_t planes, uint32_t long_words,
                                unsigned char *planar)
{
    const unsigned char *delta = bytes + chunks->delta_offset;
    uint32_t plane, length = chunks->delta_length, unit = long_words ? 4u : 2u;
    if (length < 64u || planes > 8u)
        return 0;
    for (plane = 0u; plane < 8u; ++plane) {
        const unsigned char *p = delta + plane * 4u;
        const unsigned char *q = delta + 32u + plane * 4u;
        uint32_t ops = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
        uint32_t data = ((uint32_t)q[0] << 24) | ((uint32_t)q[1] << 16) | ((uint32_t)q[2] << 8) | q[3];
        /* Unused table slots are ignored. Real encoders sometimes fill them
           with end-of-stream offsets instead of zero. */
        if (plane >= planes)
            continue;
        if (ops == 0u) {
            if (data != 0u)
                return 0;
            continue;
        }
        if (!apply_plane(delta, length, ops, data, row_bytes, height, unit,
                         planar + plane * row_bytes * height))
            return 0;
    }
    return 1;
}
