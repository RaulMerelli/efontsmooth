#ifndef FE_SFNT_TRUETYPE_HINT_DELTA_H
#define FE_SFNT_TRUETYPE_HINT_DELTA_H

#include "fontengine/reader/SfntTrueTypeHintVectors.h"

FontEngineStatus fe_sfnt_truetype_hint_shpix(SfntOutlinePointList *points,
                                                 SfntOutlinePointList *twilight,
                                                 const SfntTrueTypeHintVectors *vectors, int zp2,
                                                 double ppem, double units_per_em, int32_t *stack,
                                                 uint32_t *stack_count, uint32_t *loop,
                                                 unsigned char *touched, unsigned char *twilight_touched,
                                                 int apply_compat_horizontal_x);

int fe_sfnt_truetype_hint_shpix_compatibility(const SfntOutlinePointList *points,
                                               const SfntTrueTypeHintVectors *vectors, int zp2,
                                               unsigned program_stage);

FontEngineStatus
fe_sfnt_truetype_hint_delta_opcode(SfntOutlinePointList *points, SfntOutlinePointList *twilight,
                                    int zp0, unsigned char opcode, const SfntTrueTypeHintVectors *vectors,
                                    double ppem, double units_per_em, int32_t delta_base, int32_t delta_shift,
                                    int32_t *stack, uint32_t *stack_count, int32_t *cvt, uint32_t cvt_count,
                                    unsigned char *touched, unsigned char *twilight_touched);

#endif
