#ifndef FONT_ENGINE_AFM_LIGATURES_H
#define FONT_ENGINE_AFM_LIGATURES_H

#include "fontengine/abi/FontEngineAbi.h"
#include "fontengine/abi/FontEngineReaderAbi.h"

typedef struct AfmLigaturePair {
    uint32_t first, second, result;
    double advance;
} AfmLigaturePair;

FontEngineStatus fe_afm_ligatures_prepare(FontEngineFont *font,
                                               const FontEngineReaderAbi *reader);
const AfmLigaturePair *fe_afm_ligature_find(const FontEngineFont *font,
                                                uint32_t first, uint32_t second);

#endif
