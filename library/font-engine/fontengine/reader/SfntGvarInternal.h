#ifndef FE_SFNT_GVAR_INTERNAL_H
#define FE_SFNT_GVAR_INTERNAL_H

#include "fontengine/reader/SfntGvar.h"

#define FE_GVAR_POINT_LIMIT 65539u
#define FE_GVAR_TUPLE_LIMIT 4095u

typedef struct GvarTuple {
    uint16_t data_size;
    uint16_t flags;
    double *peak;
    double *start;
    double *end;
} GvarTuple;

double fe_gvar_tuple_scalar(const GvarTuple *tuple, uint32_t axis_count, const double *coordinates);

int fe_gvar_decode_points(const unsigned char *bytes, uint32_t length, uint32_t *position,
                           uint32_t total_points, uint32_t **out_points, uint32_t *out_count, int *out_all);
int fe_gvar_decode_deltas(const unsigned char *bytes, uint32_t length, uint32_t *position, uint32_t count,
                           double *out_deltas);
void fe_gvar_interpolate_contours(const uint16_t *contour_ends, uint32_t contour_count,
                                   const double *coordinates, const unsigned char *touched, double *deltas);

#endif
