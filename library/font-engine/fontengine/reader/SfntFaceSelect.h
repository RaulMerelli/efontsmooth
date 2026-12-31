#ifndef FE_SFNT_FACE_SELECT_H
#define FE_SFNT_FACE_SELECT_H

#include <stdint.h>

int fe_sfnt_select_face_offset(const unsigned char *bytes, uint32_t byte_count, uint32_t face_index,
                                uint32_t *out_offset);

#endif
