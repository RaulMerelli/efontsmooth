#ifndef FONT_ENGINE_AFM_TRACK_H
#define FONT_ENGINE_AFM_TRACK_H

#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_afm_track_select(const FontEngineFont *font,
                                                     const FontEngineShapeRequest *request,
                                                     double *out_adjustment);
FontEngineStatus font_engine_afm_track_apply(FontEngineStatus status, double adjustment,
                                                    FontEngineTextDirection direction,
                                                    FontEngineGlyphRun *run);

FontEngineStatus font_engine_afm_track_mixed(FontEngine *engine, FontEngineFont *font,
                                                    const uint32_t *text, uint32_t length,
                                                    const FontEngineShapeRequest *request,
                                                    double adjustment, FontEngineTextDirection direction,
                                                    FontEngineGlyphRun *run);

#endif
