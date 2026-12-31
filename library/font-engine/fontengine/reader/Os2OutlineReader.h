#ifndef FE_OS2_OUTLINE_READER_H
#define FE_OS2_OUTLINE_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

typedef struct Os2OutlineSink {
    FontEngineOutlineCommand *commands;
    uint32_t capacity, count, contour_start, contour_points;
    double first_x, first_y, last_x, last_y;
} Os2OutlineSink;

int fe_os2_outline_close(Os2OutlineSink *sink);
int fe_os2_outline_point(Os2OutlineSink *sink, double x, double y);
int fe_os2_outline_cubic(Os2OutlineSink *sink, double x1, double y1, double x2, double y2, double x3, double y3);
int fe_os2_outline_fillet(Os2OutlineSink *sink, double x0, double y0, double cx, double cy,
                           double x1, double y1, double weight, double ascent);

FontEngineStatus font_engine_os2_decode_outline(const unsigned char *bytes, uint32_t byte_count,
                                                       int32_t ascent, FontEngineOutlineCommand *commands,
                                                       uint32_t capacity, uint32_t *out_required);

#endif
