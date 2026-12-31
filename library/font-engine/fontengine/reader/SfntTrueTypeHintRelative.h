#ifndef FE_SFNT_TRUETYPE_HINT_RELATIVE_H
#define FE_SFNT_TRUETYPE_HINT_RELATIVE_H

#include "fontengine/reader/SfntOutlinePoints.h"
#include "fontengine/reader/SfntTrueTypeHintVectors.h"

FontEngineStatus fe_sfnt_truetype_hint_relative_opcode(
    SfntOutlinePointList *points, SfntOutlinePointList *twilight,
    const SfntTrueTypeHintVectors *vectors, int zp0, int zp1, unsigned char opcode,
    double ppem, double units_per_em, int round_mode, int custom_round,
    double period, double phase, double threshold, int32_t *stack, uint32_t *stack_count,
    int32_t *cvt, uint32_t cvt_count, int32_t *rp0, int32_t *rp1, int32_t *rp2,
    const double *original_points, double *original_twilight, int32_t minimum_distance,
    int32_t single_width_value, int32_t single_width_cut_in, int32_t control_value_cut_in,
    int auto_flip, unsigned char *touched, unsigned char *twilight_touched);

#endif
