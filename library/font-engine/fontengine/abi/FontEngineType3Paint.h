#ifndef FONT_ENGINE_TYPE3_PAINT_H
#define FONT_ENGINE_TYPE3_PAINT_H

/* Internal Type 3 color marker extension. COLOR still carries RGB in x1/y1/x2.
   stroke_width is unused by COLOR in the public vector representation.
   These values identify nested radial coverage groups for the built-in rasterizer.
   Other vector consumers may continue to paint the supplied paths in order. */
#define FE_TYPE3_PAINT_PARTITION_BEGIN 1.0
#define FE_TYPE3_PAINT_PARTITION_NEXT 2.0

#endif
