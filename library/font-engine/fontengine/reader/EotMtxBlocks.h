#ifndef FE_FONTENGINE_EOT_MTX_BLOCKS_H
#define FE_FONTENGINE_EOT_MTX_BLOCKS_H

#include <stdint.h>

typedef struct EotMtxBlock {
    const unsigned char *bytes;
    uint32_t byte_count;
} EotMtxBlock;

typedef struct EotMtxBlocks {
    uint32_t version;
    uint32_t copy_limit;
    unsigned char xor_mask;
    EotMtxBlock blocks[3];
} EotMtxBlocks;

int fe_eot_mtx_split_blocks(const unsigned char *bytes, uint32_t byte_count, unsigned char xor_mask,
                             EotMtxBlocks *out_blocks);

#endif
