#ifndef FONT_ENGINE_GLYPH_IMAGE_BITMAP_PALETTE_H
#define FONT_ENGINE_GLYPH_IMAGE_BITMAP_PALETTE_H

#include "fontengine/core/FontEngineBitmapGlyph.h"
#include "fontengine/abi/FontEngineTypes.h"

FontEngineStatus font_engine_write_bmf_pixel(const FontEngineBitmapGlyph *glyph, uint32_t index,
                                                    uint32_t palette_variant, uint32_t foreground, unsigned char *rgba);
FontEngineStatus font_engine_write_amiga_pixel(const FontEngineBitmapGlyph *glyph, uint32_t index,
                                                     uint32_t palette_override, unsigned char *rgba);

#endif
