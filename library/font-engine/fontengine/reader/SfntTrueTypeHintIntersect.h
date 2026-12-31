#ifndef FE_SFNT_TRUETYPE_HINT_INTERSECT_H
#define FE_SFNT_TRUETYPE_HINT_INTERSECT_H

#include "fontengine/reader/SfntOutlinePoints.h"

FontEngineStatus fe_sfnt_truetype_hint_intersect_opcode(
    SfntOutlinePointList *points, SfntOutlinePointList *twilight,
    int zp0, int zp1, int zp2, int32_t *stack, uint32_t *stack_count,
    unsigned char *touched, unsigned char *twilight_touched);

#endif
