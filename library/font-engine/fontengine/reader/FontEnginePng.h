#ifndef FONT_ENGINE_PNG_H
#define FONT_ENGINE_PNG_H

#include <stdint.h>

#include "fontengine/abi/FontEngineTypes.h"

typedef struct FontEnginePngImage {
    uint32_t width;
    uint32_t height;
    unsigned char *rgba;
} FontEnginePngImage;

FontEngineStatus font_engine_png_decode(const unsigned char *bytes, uint32_t byte_count,
                                               FontEnginePngImage *out_image);
void font_engine_png_release(FontEnginePngImage *image);

#endif
