#ifndef FONT_ENGINE_SHAPE_BIDI_RUN_H
#define FONT_ENGINE_SHAPE_BIDI_RUN_H

#include "fontengine/core/FontEngineShapeSfnt.h"

typedef struct FontEngineBidiRun {
    uint32_t start;
    uint32_t length;
    uint32_t script_tag;
    unsigned char level;
    unsigned char shaping_rtl;
    FontEngineFont *font;
} FontEngineBidiRun;
FontEngineStatus font_engine_shape_bidi_run(
    FontEngine *engine, FontEngineFont *font, const uint32_t *text, const FontEngineBidiRun *run,
    const FontEngineShapeRequest *parent, FontEngineGlyph **out_glyphs, uint32_t *out_count,
    double *out_advance_x, double *out_advance_y);

#endif
