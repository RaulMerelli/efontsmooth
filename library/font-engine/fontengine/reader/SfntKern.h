#ifndef FE_SFNT_KERN_H
#define FE_SFNT_KERN_H

#include "fontengine/reader/SfntDirectory.h"
#include "fontengine/abi/FontEngineTypes.h"

#include <stdint.h>

FontEngineStatus fe_sfnt_kern_adjustment(const SfntDirectory *directory, uint32_t left_glyph,
                                              uint32_t right_glyph, int32_t *out_adjustment);

#endif
