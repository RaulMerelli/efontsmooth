#ifndef FONT_ENGINE_BIDI_RESOLVE_RUNS_H
#define FONT_ENGINE_BIDI_RESOLVE_RUNS_H

#include "fontengine/core/FontEngineUnicodeBidi.h"

typedef struct FontEngineBidiBracketPair {
    uint32_t open;
    uint32_t close;
} FontEngineBidiBracketPair;

void font_engine_bidi_resolve_level_run(const uint32_t *text, uint32_t length,
                                            unsigned char *classes, unsigned char *levels,
                                            unsigned char sos, unsigned char eos,
                                            FontEngineBidiBracketPair *pairs);

#endif
