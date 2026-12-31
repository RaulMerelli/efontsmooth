#ifndef FE_SFNT_TRUETYPE_HINT_GRAPHICS_H
#define FE_SFNT_TRUETYPE_HINT_GRAPHICS_H

#include "fontengine/abi/FontEngineReaderAbi.h"

int fe_sfnt_truetype_hint_is_graphics_opcode(unsigned char opcode);
FontEngineStatus fe_sfnt_truetype_hint_graphics_opcode(
    unsigned char opcode, int32_t *stack, uint32_t *stack_count, double ppem, double units_per_em,
    int *round_mode, int *custom_round, double *round_period, double *round_phase,
    double *round_threshold, int32_t *minimum_distance, int32_t *single_width_value,
    int32_t *single_width_cut_in, int32_t *control_value_cut_in, int32_t *delta_base,
    int32_t *delta_shift, int *auto_flip, int32_t *rp0, int32_t *rp1, int32_t *rp2);

#endif
