#ifndef FE_SFNT_COMPOSITE_METRICS_H
#define FE_SFNT_COMPOSITE_METRICS_H

#include "fontengine/reader/SfntFontInfo.h"

/* Conservative bounds for an unvaried simple TrueType glyph, in font units.
   Returns zero for composites or invalid data; callers must use the outline path. */
int fe_sfnt_simple_control_bounds(const SfntDirectory *directory, const SfntFontInfo *info,
                                   uint32_t glyph_id, double *left, double *top, double *right,
                                   double *bottom);

int fe_sfnt_composite_advance(const SfntDirectory *directory, const SfntFontInfo *info,
                               uint32_t glyph_id, uint16_t *out_advance);
int fe_sfnt_composite_metrics(const SfntDirectory *directory, const SfntFontInfo *info,
                               uint32_t glyph_id, uint16_t *out_advance, int16_t *out_lsb, int32_t *out_rsb,
                               int *out_inherited);

#endif
