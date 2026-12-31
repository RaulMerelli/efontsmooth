#ifndef FE_SFNT_GVAR_H
#define FE_SFNT_GVAR_H

#include "fontengine/reader/SfntOutlinePoints.h"

FontEngineStatus fe_sfnt_gvar_apply_glyph(const SfntDirectory *directory, uint32_t glyph_id,
                                              const double *axis_coordinates, uint32_t axis_count,
                                              const uint16_t *contour_ends, uint32_t contour_count,
                                              SfntOutlinePointList *points);
FontEngineStatus fe_sfnt_gvar_has_data(const SfntDirectory *directory, uint32_t glyph_id,
                                           int *out_has_data);

#endif
