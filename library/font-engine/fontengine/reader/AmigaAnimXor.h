#ifndef FE_AMIGA_ANIM_XOR_H
#define FE_AMIGA_ANIM_XOR_H

#include "fontengine/reader/AmigaAnimIffReader.h"

/* Returns 1 on success, 0 for invalid data, -1 for allocation failure,
   and -2 for a rectangle or mask layout without a defined interpretation. */
int fe_amiga_anim_apply_xor(const unsigned char *bytes, const AmigaAnimChunks *chunks, uint32_t width,
                             uint32_t height, uint32_t depth, uint32_t masking, uint32_t compression,
                             unsigned char *planar);

#endif
