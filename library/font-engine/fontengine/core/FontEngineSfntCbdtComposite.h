#ifndef FONT_ENGINE_SFNT_CBDT_COMPOSITE_H
#define FONT_ENGINE_SFNT_CBDT_COMPOSITE_H

#include "fontengine/reader/FontEnginePng.h"

typedef FontEngineStatus (*CbdtComponentDecodeFn)(
    void *context, uint32_t glyph_id, FontEnginePngImage *image);

FontEngineStatus font_engine_sfnt_cbdt_composite_decode(
    const unsigned char *record, uint32_t record_length, uint16_t image_format,
    void *context, CbdtComponentDecodeFn decode_component,
    FontEnginePngImage *out_image, int32_t *out_bearing_x, int32_t *out_bearing_y);

#endif
