#ifndef FONT_ENGINE_SFNT_COLOR_RADIAL_H
#define FONT_ENGINE_SFNT_COLOR_RADIAL_H

/* Find the greatest circle parameter with positive radius at the sample. */
int font_engine_colr_radial_offset(double x0, double y0, double r0, double x1, double y1, double r1,
                                       double x, double y, double *offset);

#endif
