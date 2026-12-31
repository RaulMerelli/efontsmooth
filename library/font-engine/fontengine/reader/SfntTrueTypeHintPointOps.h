#ifndef FE_SFNT_TRUETYPE_HINT_POINT_OPS_H
#define FE_SFNT_TRUETYPE_HINT_POINT_OPS_H

#include "fontengine/reader/SfntOutlinePoints.h"
#include "fontengine/reader/SfntTrueTypeHintVectors.h"

int fe_sfnt_truetype_hint_is_point_opcode(unsigned char opcode);

FontEngineStatus fe_sfnt_truetype_hint_point_opcode(
    SfntOutlinePointList *points, SfntOutlinePointList *twilight,
    const SfntTrueTypeHintVectors *vectors, int zp0, int zp1, int zp2, unsigned char opcode,
    unsigned program_stage, int axis, double ppem, double units_per_em, int round_mode, int custom_round,
    double period, double phase, double threshold, int32_t *stack, uint32_t *stack_count,
    uint32_t stack_capacity, int32_t *cvt, uint32_t cvt_count, int32_t *rp0, int32_t *rp1, int32_t *rp2,
    uint32_t *loop, const double *original_points, int32_t minimum_distance, int32_t single_width_value,
    int32_t single_width_cut_in, int32_t control_value_cut_in, int auto_flip, unsigned char *touched,
    double *original_twilight, unsigned char *twilight_touched, const uint16_t *contour_ends,
    uint32_t contour_count);

#endif
