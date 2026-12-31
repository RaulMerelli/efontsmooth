#ifndef FE_AMIGA_HUNK_READER_H
#define FE_AMIGA_HUNK_READER_H

#include <stdint.h>

int fe_amiga_locate_hunk_code(const unsigned char *bytes, uint32_t size, const unsigned char **out_code,
                               uint32_t *out_length);

#endif
