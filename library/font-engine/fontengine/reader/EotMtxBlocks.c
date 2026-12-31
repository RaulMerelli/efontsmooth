#include "fontengine/reader/EotMtxBlocks.h"

static uint32_t read_be24(const unsigned char *bytes, unsigned char xor_mask)
{
    return ((uint32_t)(bytes[0] ^ xor_mask) << 16) | ((uint32_t)(bytes[1] ^ xor_mask) << 8) |
           (uint32_t)(bytes[2] ^ xor_mask);
}

int fe_eot_mtx_split_blocks(const unsigned char *bytes, uint32_t byte_count, unsigned char xor_mask,
                             EotMtxBlocks *out_blocks)
{
    uint32_t offsets[3];
    uint32_t index;

    if (bytes == 0 || out_blocks == 0 || byte_count < 10u)
        return 0;
    if ((bytes[0] ^ xor_mask) != 3u)
        return 0;
    offsets[0] = 10u;
    offsets[1] = read_be24(bytes + 4u, xor_mask);
    offsets[2] = read_be24(bytes + 7u, xor_mask);
    if (offsets[1] < offsets[0] || offsets[2] < offsets[1] || offsets[2] > byte_count)
        return 0;
    out_blocks->version = (uint32_t)(bytes[0] ^ xor_mask);
    out_blocks->copy_limit = read_be24(bytes + 1u, xor_mask);
    out_blocks->xor_mask = xor_mask;
    for (index = 0u; index < 3u; ++index) {
        uint32_t end = index < 2u ? offsets[index + 1u] : byte_count;
        out_blocks->blocks[index].bytes = bytes + offsets[index];
        out_blocks->blocks[index].byte_count = end - offsets[index];
    }
    return 1;
}
