#ifndef FE_AMIGA_ANIM_DELTA23_H
#define FE_AMIGA_ANIM_DELTA23_H

#include "fontengine/reader/AmigaAnimIffReader.h"

int fe_amiga_anim_apply_delta23(const unsigned char *bytes, const AmigaAnimChunks *chunks,
                                 uint32_t row_bytes, uint32_t height, uint32_t planes, uint32_t long_words,
                                 unsigned char *planar);

#endif
