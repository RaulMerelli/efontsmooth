#include "fontengine/reader/AmigaAnimXor.h"
#include "fontengine/reader/AmigaAnimBody.h"

#include <stdlib.h>

static uint32_t word_at(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 8) | bytes[1];
}

int fe_amiga_anim_apply_xor(const unsigned char *bytes, const AmigaAnimChunks *chunks, uint32_t width,
                             uint32_t height, uint32_t depth, uint32_t masking, uint32_t compression,
                             unsigned char *planar)
{
    const unsigned char *header = bytes + chunks->anhd_offset;
    uint32_t w = word_at(header + 2u), h = word_at(header + 4u);
    uint32_t x = word_at(header + 6u), y = word_at(header + 8u);
    uint32_t mask = header[1], all = (1u << depth) - 1u;
    uint32_t row = ((w + 15u) / 16u) * 2u, dst_row = ((width + 15u) / 16u) * 2u;
    uint32_t count = 0u, plane, y1, b, source_plane = 0u, size;
    unsigned char *decoded;
    if (w == 0u || h == 0u || (mask & ~all) != 0u)
        return 0;
    /* ANHD places a word-padded ILBM rectangle in the bitmap. Coordinates
       outside the bitmap require a clipping convention not defined here. */
    if (x >= 0x8000u || y >= 0x8000u || x > width || w > width - x || y > height || h > height - y)
        return -2;
    if (mask == 0u)
        return chunks->body_length == 0u ? 1 : -2;
    if (chunks->body_offset == 0u)
        return 0;
    if (masking == 1u && mask != all)
        return -2;
    for (plane = 0u; plane < depth; ++plane)
        if (mask & (1u << plane))
            ++count;
    if (masking == 1u)
        ++count;
    size = row * h * count;
    decoded = (unsigned char *)malloc(size);
    if (decoded == 0)
        return -1;
    if (!fe_amiga_anim_decode_body(bytes, chunks, row, h, count, compression, decoded, size, 0u)) {
        free(decoded);
        return 0;
    }
    for (plane = 0u; plane < depth + (masking == 1u ? 1u : 0u); ++plane) {
        if (plane < depth && (mask & (1u << plane)) == 0u)
            continue;
        for (y1 = 0u; y1 < h; ++y1) {
            unsigned char *dst = planar + (plane * height + y + y1) * dst_row;
            const unsigned char *src = decoded + (source_plane * h + y1) * row;
            for (b = 0u; b < (w + 7u) / 8u; ++b) {
                uint32_t value = src[b];
                uint32_t target = x / 8u + b, shift = x & 7u;
                if (b == w / 8u && (w & 7u) != 0u)
                    value &= 0xffu << (8u - (w & 7u));
                dst[target] ^= (unsigned char)(value >> shift);
                if (shift != 0u && target + 1u < dst_row)
                    dst[target + 1u] ^= (unsigned char)(value << (8u - shift));
            }
        }
        ++source_plane;
    }
    free(decoded);
    return 1;
}
