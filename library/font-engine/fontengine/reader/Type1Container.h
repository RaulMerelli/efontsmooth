#ifndef FE_TYPE1_CONTAINER_H
#define FE_TYPE1_CONTAINER_H

#include <stdint.h>

typedef struct Type1Program {
    unsigned char *clear_text;
    uint32_t clear_length;
    unsigned char *private_text;
    uint32_t private_length;
} Type1Program;

int fe_type1_extract_program(const unsigned char *bytes, uint32_t byte_count, Type1Program *out_program);
void fe_type1_release_program(Type1Program *program);

#endif
