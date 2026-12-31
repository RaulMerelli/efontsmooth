#ifndef FE_CFF_OUTLINE_H
#define FE_CFF_OUTLINE_H

#include "fontengine/abi/FontEngineReaderAbi.h"
#include "fontengine/reader/SfntDirectory.h"

FontEngineStatus fe_cff_outline_from_directory(const SfntDirectory *directory, uint32_t glyph_id,
                                                   const double *axis_coordinates, uint32_t axis_count,
                                                   FontEngineOutlineCommand *commands, uint32_t capacity,
                                                   uint32_t *out_count);

#endif
