#ifndef FONT_ENGINE_IMAGE_H
#define FONT_ENGINE_IMAGE_H

#include <stdint.h>

#include "fontengine/abi/FontEngineTypes.h"

#define FONT_ENGINE_IMAGE_JPEG 0x6a706720u
#define FONT_ENGINE_IMAGE_PNG 0x706e6720u
#define FONT_ENGINE_IMAGE_TIFF 0x74696666u

typedef struct FontEngineImage {
    uint32_t width;
    uint32_t height;
    unsigned char *rgba;
} FontEngineImage;

FontEngineStatus font_engine_image_decode(uint32_t image_type,
                                                 const unsigned char *bytes,
                                                 uint32_t byte_count,
                                                 FontEngineImage *out_image);
void font_engine_image_release(FontEngineImage *image);

#endif
