#ifndef FE_AMIGA_ANIM_BODY_H
#define FE_AMIGA_ANIM_BODY_H

#include "fontengine/reader/AmigaAnimIffReader.h"

int fe_amiga_anim_decode_body(const unsigned char *bytes, const AmigaAnimChunks *chunks,
                               uint32_t row_bytes, uint32_t height, uint32_t planes, uint32_t compressed,
                               unsigned char *planar, uint32_t planar_size, uint32_t anim7_padding);

#endif