#ifndef FE_OS2_ARC_GEOMETRY_H
#define FE_OS2_ARC_GEOMETRY_H

#include "fontengine/reader/Os2OutlineReader.h"

typedef struct Os2ArcParameters {
    double p, q, r, s;
} Os2ArcParameters;

typedef struct Os2ArcPoint {
    double x, y;
} Os2ArcPoint;

typedef struct Os2ArcSegment {
    Os2ArcPoint control1, control2, end;
} Os2ArcSegment;

/* A sweep smaller than one turn uses at most four cubic segments. */
unsigned int fe_os2_arc_segments(const Os2ArcParameters *parameters, double cx, double cy,
                                   double multiplier, double start_degrees, double sweep_degrees,
                                   Os2ArcPoint *start, Os2ArcSegment segments[4]);
int fe_os2_outline_arc(const unsigned char *bytes, uint32_t start, uint32_t end, int32_t ascent,
                        int given, int full, const Os2ArcParameters *parameters,
                        double *x, double *y, int *has_current, Os2OutlineSink *sink);

#endif
