#ifndef FE_ADOBE_GLYPH_LIST_SEQUENCE_H
#define FE_ADOBE_GLYPH_LIST_SEQUENCE_H

#include <stdint.h>

uint32_t fe_postscript_agl_sequence(const unsigned char *name, uint32_t length, uint32_t *out_scalars,
                                     uint32_t scalar_capacity);

#endif
