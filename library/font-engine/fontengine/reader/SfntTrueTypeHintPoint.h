#ifndef FE_SFNT_TRUETYPE_HINT_POINT_H
#define FE_SFNT_TRUETYPE_HINT_POINT_H

#include "fontengine/reader/SfntOutlinePoints.h"
#include "fontengine/reader/SfntTrueTypeHintVectors.h"

int fe_sfnt_truetype_hint_scale_points(SfntOutlinePointList *points);
int fe_sfnt_truetype_hint_round_phantoms(SfntOutlinePointList *points);
/* Return 0 to skip a delta, 1 for normal movement, 2 for the vertical component only. */
int fe_sfnt_truetype_hint_delta_mode(const SfntOutlinePointList *context,
                                      const SfntOutlinePointList *zone, int32_t point,
                                      const unsigned char *touched, const double freedom[2], int twilight);
int fe_sfnt_truetype_hint_native_x(const SfntOutlinePointList *context,
                                    const SfntTrueTypeHintVectors *vectors);

FontEngineStatus fe_sfnt_truetype_hint_snapshot_points(const SfntOutlinePointList *points,
                                                           double **out_original_points);
FontEngineStatus fe_sfnt_truetype_hint_snapshot_points_into(
    const SfntOutlinePointList *points, double *out_original_points);
int fe_sfnt_truetype_hint_set_point(SfntOutlinePointList *points, int32_t point_index, int axis,
                                     double coordinate);
int fe_sfnt_truetype_hint_get_point(const SfntOutlinePointList *points, int32_t point_index, int axis,
                                     double *coordinate);
int fe_sfnt_truetype_hint_touch_vector(const SfntOutlinePointList *points, int32_t point_index,
                                        const double vector[2], unsigned char *touched);
int fe_sfnt_truetype_hint_vector_coordinate(const SfntOutlinePointList *points, int32_t point_index,
                                             const double vector[2], const double *original_points,
                                             int original, double *coordinate);
int fe_sfnt_truetype_hint_set_projected_coordinate(SfntOutlinePointList *points, int32_t point_index,
                                                    const double projection[2], const double freedom[2],
                                                    double target_projection, unsigned char *touched);
int fe_sfnt_truetype_hint_set_projected_coordinate_explicit(SfntOutlinePointList *points, int32_t point_index,
                                                             const double projection[2], const double freedom[2],
                                                             double target_projection, unsigned char *touched);
int fe_sfnt_truetype_hint_shift_vector(SfntOutlinePointList *points, int32_t point_index,
                                        const double vector[2], double distance, unsigned char *touched);
int fe_sfnt_truetype_hint_init_twilight(SfntOutlinePointList *zone, double *original, int32_t point,
                                        const SfntOutlinePointList *reference, const double *reference_original,
                                        int32_t reference_point, const double freedom[2], double distance);
int fe_sfnt_truetype_hint_interpolate_coordinate(
    const SfntOutlinePointList *first_zone, const double *first_original, int32_t first_reference,
    const SfntOutlinePointList *second_zone, const double *second_original, int32_t second_reference,
    const SfntOutlinePointList *target_zone, const double *target_original, int32_t point_index,
    const SfntTrueTypeHintVectors *vectors, double *coordinate);
int fe_sfnt_truetype_hint_round_point(SfntOutlinePointList *points, int32_t point_index, int axis,
                                       double ppem, double units_per_em, int round_mode, int custom_round,
                                       double period, double phase, double threshold);

#endif
