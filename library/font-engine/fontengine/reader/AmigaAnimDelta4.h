#ifndef FE_AMIGA_ANIM_DELTA4_H
#define FE_AMIGA_ANIM_DELTA4_H

#include "fontengine/reader/AmigaAnimIffReader.h"

/* 1 succeeds, 0 is malformed, -2 denotes an undocumented layout. */
int fe_amiga_anim_apply_delta4(const unsigned char *bytes, const AmigaAnimChunks *chunks,
                                uint32_t row_bytes, uint32_t height, uint32_t planes, uint32_t options,
                                unsigned char *planar);

#endif
