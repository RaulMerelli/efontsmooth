#ifndef FE_SFNT_AVAR2_H
#define FE_SFNT_AVAR2_H

#include "fontengine/reader/SfntVariation.h"

FontEngineStatus fe_sfnt_avar2_apply(const unsigned char *table, uint32_t length,
                                         uint32_t offsets, double *coordinates, uint16_t axis_count);

#endif
