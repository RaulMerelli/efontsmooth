#ifndef FE_ZLIB_INFLATE_H
#define FE_ZLIB_INFLATE_H

#include <stdint.h>

int fe_zlib_inflate(const unsigned char *input, uint32_t input_size, unsigned char *output,
                     uint32_t output_size);
int fe_gzip_inflate(const unsigned char *input, uint32_t input_size, unsigned char **out_output,
                     uint32_t *out_output_size, uint32_t maximum_output_size);

#endif
