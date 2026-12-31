#ifndef FE_DEFLATE_INFLATE_H
#define FE_DEFLATE_INFLATE_H

#include <stdint.h>

int fe_deflate_inflate(const unsigned char *input, uint32_t input_size, unsigned char *output,
                        uint32_t output_capacity, uint32_t *out_input_size, uint32_t *out_output_size);

#endif
