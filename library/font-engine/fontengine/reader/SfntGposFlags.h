#ifndef FE_SFNT_GPOS_FLAGS_H
#define FE_SFNT_GPOS_FLAGS_H

#include "fontengine/reader/SfntGpos.h"

FontEngineStatus fe_sfnt_gpos_lookup_ignores_glyph(const SfntGposPlan *plan,
                                                      uint16_t lookup_index, uint32_t glyph_id,
                                                      int *out_ignored);

#endif
