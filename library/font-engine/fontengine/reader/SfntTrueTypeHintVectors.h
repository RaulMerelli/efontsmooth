#ifndef FE_SFNT_TRUETYPE_HINT_VECTORS_H
#define FE_SFNT_TRUETYPE_HINT_VECTORS_H

#include "fontengine/reader/SfntOutlinePoints.h"

typedef struct SfntTrueTypeHintVectors {
    double projection[2];
    double freedom[2];
    double dual_projection[2];
} SfntTrueTypeHintVectors;

void fe_sfnt_truetype_hint_vectors_init(SfntTrueTypeHintVectors *vectors);
FontEngineStatus fe_sfnt_truetype_hint_vectors_opcode(SfntTrueTypeHintVectors *vectors,
                                                          SfntOutlinePointList *points,
                                                          SfntOutlinePointList *twilight,
                                                          const double *original_points,
                                                          const double *original_twilight,
                                                          int zp1, int zp2,
                                                          unsigned char opcode, int32_t *stack,
                                                          uint32_t *stack_count, uint32_t stack_capacity,
                                                          int *axis);

#endif
