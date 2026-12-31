#ifndef FE_SFNT_TRUETYPE_HINT_PROGRAM_H
#define FE_SFNT_TRUETYPE_HINT_PROGRAM_H

#include <stdint.h>

int fe_sfnt_truetype_hint_find_function_end(const unsigned char *program, uint32_t length, uint32_t start,
                                             uint32_t *out_end);
int fe_sfnt_truetype_hint_find_if_boundary(const unsigned char *program, uint32_t length, uint32_t start,
                                            int seek_else, uint32_t *out_cursor);

#endif
