#ifndef FE_SFNT_TRUETYPE_OUTLINE_H
#define FE_SFNT_TRUETYPE_OUTLINE_H

#include "fontengine/abi/FontEngineReaderAbi.h"
#include "fontengine/reader/SfntDirectory.h"
#include "fontengine/reader/SfntOutlinePoints.h"

FontEngineStatus fe_sfnt_truetype_outline_from_directory(
    const SfntDirectory *directory, uint32_t glyph_id, const double *axis_coordinates, uint32_t axis_count,
    FontEngineOutlineCommand *commands, uint32_t capacity, uint32_t *out_count);
FontEngineStatus fe_sfnt_truetype_outline_points_from_directory(const SfntDirectory *directory,
                                                                    uint32_t glyph_id,
                                                                    const double *axis_coordinates,
                                                                    uint32_t axis_count,
                                                                    SfntOutlinePointList *out_points);
FontEngineStatus fe_sfnt_truetype_advance_from_directory(const SfntDirectory *directory,
                                                             uint32_t glyph_id,
                                                             const double *axis_coordinates,
                                                             uint32_t axis_count, double *out_advance);
FontEngineStatus fe_sfnt_truetype_vertical_advance_from_directory(const SfntDirectory *directory,
                                                                      uint32_t glyph_id,
                                                                      const double *axis_coordinates,
                                                                      uint32_t axis_count,
                                                                      double *out_advance);
FontEngineStatus fe_sfnt_truetype_vertical_origin_from_directory(const SfntDirectory *directory,
                                                                     uint32_t glyph_id,
                                                                     const double *axis_coordinates,
                                                                     uint32_t axis_count,
                                                                     double *out_origin_y);

#endif
