#include "fontengine/reader/SfntTrueTypeInternal.h"

#include <stdlib.h>
#include <string.h>

FontEngineStatus fe_sfnt_truetype_outline_points_from_directory(const SfntDirectory *directory,
                                                                    uint32_t glyph_id,
                                                                    const double *axis_coordinates,
                                                                    uint32_t axis_count,
                                                                    SfntOutlinePointList *out_points)
{
    uint32_t glyph_stack[32];
    uint32_t command_count = 0u;
    FontEngineStatus status;
    if (directory == 0 || out_points == 0 || (axis_count != 0u && axis_coordinates == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    fe_sfnt_outline_points_clear(out_points);
    memset(out_points->phantom_points, 0, sizeof(out_points->phantom_points));
    out_points->has_vertical_phantom_points = 0u;
    status = fe_sfnt_truetype_decode_glyph(directory, glyph_id, axis_coordinates, axis_count, 0, 0u,
                                            &command_count, glyph_stack, 0u, out_points);
    if (status == FONT_ENGINE_BUFFER_TOO_SMALL)
        status = FONT_ENGINE_OK;
    if (status != FONT_ENGINE_OK) {
        fe_sfnt_outline_points_clear(out_points);
    }
    return status;
}
