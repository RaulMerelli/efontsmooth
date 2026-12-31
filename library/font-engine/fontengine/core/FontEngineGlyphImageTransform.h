#ifndef FONT_ENGINE_GLYPH_IMAGE_TRANSFORM_H
#define FONT_ENGINE_GLYPH_IMAGE_TRANSFORM_H

#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_outline_glyph_image_transform(
    FontEngine *engine, const FontEngineFont *font, uint64_t face_identity, uint32_t glyph_id,
    const FontEngineGlyphRenderOptions *options, const double transform[6],
    FontEngineGlyphImageInfo *in_out_info, unsigned char *rgba, uint32_t capacity);

void font_engine_glyph_image_transform_point(const double transform[6], double *x, double *y);
void font_engine_outline_slant(FontEngineOutlineCommand *commands, uint32_t count, double slant);
FontEngineStatus font_engine_outline_embolden(FontEngineOutlineCommand *commands, uint32_t count,
                                                     double strength);
int font_engine_glyph_image_transform_valid(const double transform[6]);
void font_engine_glyph_image_scale_command(FontEngineOutlineCommand *command, double scale);
void font_engine_glyph_image_scale_lcd_command(FontEngineOutlineCommand *command, int vertical,
                                                   int samples_per_pixel, double phase);
uint32_t font_engine_glyph_image_fill_flags(const FontEngineFont *font, uint32_t glyph_id);

void font_engine_glyph_image_filter_lcd_row(const unsigned char *samples, int sample_width,
                                                int pixel_width, unsigned char *output);

void font_engine_glyph_image_finish_lcd(const unsigned char *coverage, int raster_width, int width,
                                            int height, int lcd_vertical, int lcd_bgr,
                                            int lcd_horizontal_filter, int cleartype, unsigned char *rgba);

#endif
