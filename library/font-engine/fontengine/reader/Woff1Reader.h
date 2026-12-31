#ifndef FE_WOFF1_READER_H
#define FE_WOFF1_READER_H

#include <stdint.h>

typedef enum Woff1Result {
    FE_WOFF1_INVALID = 0,
    FE_WOFF1_OK = 1,
    FE_WOFF1_OUT_OF_MEMORY = -1
} Woff1Result;

Woff1Result fe_woff1_decode(const unsigned char *input, uint32_t input_size, unsigned char **out_sfnt,
                                uint32_t *out_sfnt_size);

#endif
