#ifndef FE_SFNT_TRUETYPE_HINT_ZONE_H
#define FE_SFNT_TRUETYPE_HINT_ZONE_H

#include "fontengine/reader/SfntOutlinePoints.h"

FontEngineStatus fe_sfnt_truetype_hint_zone_prepare(SfntOutlinePointList *zone,
                                                       uint32_t point_count, double ppem,
                                                       double point_size, double units_per_em,
                                                       double **original_points,
                                                       unsigned char **touched);
FontEngineStatus fe_sfnt_truetype_hint_zone_prepare_for_instruction(
    unsigned char opcode, const int32_t *stack, uint32_t stack_count,
    int zp1, int zp2,
    SfntOutlinePointList *zone, uint32_t point_count, double ppem, double point_size,
    double units_per_em, double **original_points, unsigned char **touched);
FontEngineStatus fe_sfnt_truetype_hint_zone_set_pointer(
    unsigned char opcode, int32_t *stack, uint32_t *stack_count,
    SfntOutlinePointList *zone, uint32_t point_count, double ppem, double point_size,
    double units_per_em, double **original_points, unsigned char **touched,
    int *zp0, int *zp1, int *zp2);
int fe_sfnt_truetype_hint_zone_opcode_supported(unsigned char opcode, int zp0, int zp1, int zp2);

#endif
