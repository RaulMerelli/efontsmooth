#include "fontengine/reader/SfntTrueTypeInternal.h"

#include <float.h>

FontEngineStatus fe_sfnt_truetype_advance_from_directory(const SfntDirectory *directory,
                                                             uint32_t glyph_id,
                                                             const double *axis_coordinates,
                                                             uint32_t axis_count, double *out_advance)
{
    uint32_t glyph_stack[32];
    uint32_t command_count = 0u;
    FontEngineStatus status;
    SfntOutlinePointList points = {0, 0u, 0u};
    if (directory == 0 || out_advance == 0 || (axis_count != 0u && axis_coordinates == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = fe_sfnt_truetype_decode_glyph(directory, glyph_id, axis_coordinates, axis_count, 0, 0u,
                                            &command_count, glyph_stack, 0u, &points);
    if (status == FONT_ENGINE_BUFFER_TOO_SMALL)
        status = FONT_ENGINE_OK;
    if (status == FONT_ENGINE_OK) {
        *out_advance = points.phantom_points[1][0] - points.phantom_points[0][0];
        if (*out_advance != *out_advance || *out_advance > DBL_MAX || *out_advance < -DBL_MAX)
            status = FONT_ENGINE_INVALID_FONT;
    }
    fe_sfnt_outline_points_clear(&points);
    return status;
}

FontEngineStatus fe_sfnt_truetype_vertical_advance_from_directory(const SfntDirectory *directory,
                                                                      uint32_t glyph_id,
                                                                      const double *axis_coordinates,
                                                                      uint32_t axis_count,
                                                                      double *out_advance)
{
    uint32_t glyph_stack[32];
    uint32_t command_count = 0u;
    FontEngineStatus status;
    SfntOutlinePointList points = {0, 0u, 0u};
    if (directory == 0 || out_advance == 0 || (axis_count != 0u && axis_coordinates == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = fe_sfnt_truetype_decode_glyph(directory, glyph_id, axis_coordinates, axis_count, 0, 0u,
                                            &command_count, glyph_stack, 0u, &points);
    if (status == FONT_ENGINE_BUFFER_TOO_SMALL)
        status = FONT_ENGINE_OK;
    if (status == FONT_ENGINE_OK) {
        if (!points.has_vertical_phantom_points)
            status = FONT_ENGINE_UNSUPPORTED;
        else {
            *out_advance = points.phantom_points[2][1] - points.phantom_points[3][1];
            if (*out_advance != *out_advance || *out_advance > DBL_MAX || *out_advance < -DBL_MAX)
                status = FONT_ENGINE_INVALID_FONT;
        }
    }
    fe_sfnt_outline_points_clear(&points);
    return status;
}

FontEngineStatus fe_sfnt_truetype_vertical_origin_from_directory(const SfntDirectory *directory,
                                                                     uint32_t glyph_id,
                                                                     const double *axis_coordinates,
                                                                     uint32_t axis_count,
                                                                     double *out_origin_y)
{
    uint32_t glyph_stack[32];
    uint32_t command_count = 0u;
    FontEngineStatus status;
    SfntOutlinePointList points = {0, 0u, 0u};
    if (directory == 0 || out_origin_y == 0 || (axis_count != 0u && axis_coordinates == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = fe_sfnt_truetype_decode_glyph(directory, glyph_id, axis_coordinates, axis_count, 0, 0u,
                                            &command_count, glyph_stack, 0u, &points);
    if (status == FONT_ENGINE_BUFFER_TOO_SMALL)
        status = FONT_ENGINE_OK;
    if (status == FONT_ENGINE_OK) {
        if (!points.has_vertical_phantom_points)
            status = FONT_ENGINE_UNSUPPORTED;
        else {
            *out_origin_y = points.phantom_points[2][1];
            if (*out_origin_y != *out_origin_y || *out_origin_y > DBL_MAX || *out_origin_y < -DBL_MAX)
                status = FONT_ENGINE_INVALID_FONT;
        }
    }
    fe_sfnt_outline_points_clear(&points);
    return status;
}
