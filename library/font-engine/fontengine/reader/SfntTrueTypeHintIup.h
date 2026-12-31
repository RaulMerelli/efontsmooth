#ifndef FE_SFNT_TRUETYPE_HINT_IUP_H
#define FE_SFNT_TRUETYPE_HINT_IUP_H

#include "fontengine/reader/SfntOutlinePoints.h"

int fe_sfnt_truetype_hint_iup(SfntOutlinePointList *points, int axis, const double *original_points,
                               unsigned char *touched, const uint16_t *contour_ends,
                               uint32_t contour_count);

#endif
