#ifndef FONT_ENGINE_SFNT_COLOR_COMPOSITE_H
#define FONT_ENGINE_SFNT_COLOR_COMPOSITE_H

#include <stdint.h>

void font_engine_sfnt_color_composite(unsigned char *source, const unsigned char *backdrop,
                                          uint32_t mode);

#endif
