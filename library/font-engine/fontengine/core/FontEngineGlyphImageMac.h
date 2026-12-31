#ifndef FONT_ENGINE_GLYPH_IMAGE_MAC_H
#define FONT_ENGINE_GLYPH_IMAGE_MAC_H

#include "fontengine/core/FontEngineInternal.h"

void font_engine_mac_nfnt_palette(const FontEngineFont *font, uint32_t foreground, int use_background,
                                      uint32_t background, uint32_t rgba[256]);
void font_engine_write_mac_nfnt_pixel(const FontEngineFont *font, const uint32_t rgba[256],
                                          unsigned char *pixel, unsigned char coverage, uint32_t foreground,
                                          int use_background);
int font_engine_bitmap_glyph_has_intrinsic_color(const FontEngineFont *font,
                                                     const FontEngineBitmapGlyph *glyph);

#endif
