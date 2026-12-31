#ifndef FE_POSTSCRIPT_GLYPH_NAME_H
#define FE_POSTSCRIPT_GLYPH_NAME_H

#include <stdint.h>

#define FE_POSTSCRIPT_GLYPH_NAME_SEQUENCE_MAX 256u

uint32_t fe_postscript_glyph_name_codepoint(const unsigned char *name, uint32_t length);
uint32_t fe_postscript_glyph_name_sequence(const unsigned char *name, uint32_t length, uint32_t *out_scalars,
                                            uint32_t scalar_capacity);

#endif
