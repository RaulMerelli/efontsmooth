#ifndef FE_SFNT_GASP_H
#define FE_SFNT_GASP_H

#include <stdint.h>

#include "fontengine/abi/FontEngineReaderAbi.h"
#include "fontengine/reader/SfntDirectory.h"

enum {
    FE_SFNT_GASP_GRIDFIT = 0x0001u,
    FE_SFNT_GASP_DOGRAY = 0x0002u,
    FE_SFNT_GASP_SYMMETRIC_GRIDFIT = 0x0004u,
    FE_SFNT_GASP_SYMMETRIC_SMOOTHING = 0x0008u
};

FontEngineStatus fe_sfnt_gasp_validate(const SfntDirectory *directory);
FontEngineStatus font_engine_sfnt_gasp_behavior(const FontEngineSfntView *view, double ppem,
                                                       uint16_t *out_behavior, uint16_t *out_version);

#endif
