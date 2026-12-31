#ifndef FONT_ENGINE_SFNT_COLOR_GRADIENT_H
#define FONT_ENGINE_SFNT_COLOR_GRADIENT_H

#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/reader/SfntVariation.h"

typedef struct FontEngineColorGradientStop {
    double offset;
    double red;
    double green;
    double blue;
    double alpha;
    uint32_t order;
} FontEngineColorGradientStop;

typedef struct FontEngineColorGradient {
    uint8_t format;
    double x0, y0, x1, y1, x2, y2;
    double radius0, radius1;
    double start_angle;
    double end_angle;
    uint8_t extend;
    uint32_t stop_count;
    FontEngineColorGradientStop *stops;
} FontEngineColorGradient;

FontEngineStatus font_engine_colr_gradient_parse(const unsigned char *colr, uint32_t colr_length,
                                                        const unsigned char *cpal, uint32_t cpal_length,
                                                        const SfntHvar *variation_store,
                                                        uint32_t palette_index, uint32_t foreground,
                                                        uint32_t paint_offset,
                                                        FontEngineColorGradient **out_gradient);
void font_engine_colr_gradient_free(FontEngineColorGradient *gradient);
void font_engine_colr_gradient_sample(const FontEngineColorGradient *gradient, double x, double y,
                                          unsigned char rgba[4]);

#endif
