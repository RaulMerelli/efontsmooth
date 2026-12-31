#ifndef FE_SFNT_TRUETYPE_HINT_STACK_H
#define FE_SFNT_TRUETYPE_HINT_STACK_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus fe_sfnt_truetype_hint_stack(int32_t *stack, uint32_t *stack_count,
                                                 uint32_t stack_capacity, unsigned char opcode);

#endif
