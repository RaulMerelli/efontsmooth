#ifndef FE_SFNT_TRUETYPE_HINT_VARIATION_H
#define FE_SFNT_TRUETYPE_HINT_VARIATION_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus fe_sfnt_truetype_hint_variation_push(const double *coordinates, uint16_t axis_count,
                                                          int32_t *stack, uint32_t *stack_count,
                                                          uint32_t stack_capacity);

#endif
