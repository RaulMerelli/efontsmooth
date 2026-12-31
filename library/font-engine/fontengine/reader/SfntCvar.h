#ifndef FE_SFNT_CVAR_H
#define FE_SFNT_CVAR_H

#include "fontengine/reader/SfntGvar.h"

FontEngineStatus fe_sfnt_cvar_deltas(const unsigned char *bytes, uint32_t length,
                                         const double *coordinates, uint16_t axis_count,
                                         uint32_t cvt_count, double *deltas);

#endif
