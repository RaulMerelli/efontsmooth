#ifndef FE_SFNT_TRUETYPE_COMMANDS_H
#define FE_SFNT_TRUETYPE_COMMANDS_H

#include "fontengine/reader/SfntOutlinePoints.h"

FontEngineStatus fe_sfnt_truetype_emit_points(const SfntOutlinePointList *points,
                                                  const uint16_t *contour_ends, uint32_t contour_count,
                                                  FontEngineOutlineCommand *commands, uint32_t capacity,
                                                  uint32_t *out_count);
/* Apply the left phantom point once, after all components and hints are resolved. */
void fe_sfnt_truetype_normalize_origin(const SfntOutlinePointList *points,
                                         FontEngineOutlineCommand *commands, uint32_t capacity,
                                         uint32_t command_count);

#endif
