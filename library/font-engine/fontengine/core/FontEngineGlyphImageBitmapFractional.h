#ifndef FONT_ENGINE_GLYPH_IMAGE_BITMAP_FRACTIONAL_H
#define FONT_ENGINE_GLYPH_IMAGE_BITMAP_FRACTIONAL_H

#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_load_windows_fnt_bitmap(
    const FontEngineFont *font, const FontEngineReaderAbi *reader, uint32_t codepoint,
    int load_samples, FontEngineBitmapGlyph *out_glyph);
void font_engine_write_windows_fnt_pixel(const FontEngineBitmapGlyph *glyph, uint32_t row,
                                            uint32_t base_width, uint32_t x, double phase,
                                            uint32_t foreground, unsigned char *pixel);
FontEngineStatus font_engine_bitmap_bearing_x(const FontEngineBitmapGlyph *glyph, double scale,
                                                     int32_t *out_bearing, double *out_phase);
unsigned char font_engine_shifted_bitmap_sample(const FontEngineBitmapGlyph *glyph, uint32_t row,
                                                    uint32_t base_width, uint32_t output_x, double phase);

#endif
