#ifndef FE_SFNT_TRUETYPE_HINT_MATH_H
#define FE_SFNT_TRUETYPE_HINT_MATH_H

#include "fontengine/reader/SfntTrueTypeHint.h"

FontEngineStatus fe_sfnt_truetype_hint_math(int32_t *stack, uint32_t *stack_count, unsigned char opcode,
                                               uint32_t render_flags);
int16_t fe_sfnt_truetype_hint_read_i16(const unsigned char *bytes);
int fe_sfnt_truetype_hint_scale_design_units(double value, double ppem, double units_per_em,
                                              int32_t *out);

#endif
