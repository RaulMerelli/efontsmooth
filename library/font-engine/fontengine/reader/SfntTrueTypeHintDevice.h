#ifndef FE_SFNT_TRUETYPE_HINT_DEVICE_H
#define FE_SFNT_TRUETYPE_HINT_DEVICE_H

#include "fontengine/reader/SfntOutlinePoints.h"

FontEngineStatus fe_sfnt_truetype_hint_device_push(unsigned char opcode, double ppem, double point_size,
                                                       int32_t *stack, uint32_t *stack_count,
                                                       uint32_t stack_capacity);

#endif
