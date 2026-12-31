#ifndef FONT_ENGINE_SHP_STROKE_RASTER_H
#define FONT_ENGINE_SHP_STROKE_RASTER_H

#include "fontengine/core/FontEngineInternal.h"

typedef struct ShpRasterSegment {
    double x1, y1, x2, y2;
    double start_clip_x1, start_clip_y1, start_clip_x2, start_clip_y2;
    double end_clip_x1, end_clip_y1, end_clip_x2, end_clip_y2;
    double point_tangent_x, point_tangent_y;
    int has_point_tangent;
    int joins_previous;
    int closes_subpath;
    int has_start_clip;
    int has_end_clip;
    int start_clip_positive;
    int end_clip_positive;
} ShpRasterSegment;

typedef struct ShpRasterJoin {
    double x1, y1, x2, y2, x3, y3;
    double inner_x1, inner_y1, inner_x2, inner_y2, inner_x3, inner_y3;
    int has_inner;
} ShpRasterJoin;

uint32_t font_engine_normalize_stroke_segments(ShpRasterSegment *segments, uint32_t count);
FontEngineStatus font_engine_stroke_outline(const ShpRasterSegment *segments, uint32_t count,
                                                   double width, uint32_t cap, uint32_t join, double miter,
                                                   FontEngineOutlineCommand **out_commands,
                                                   uint32_t *out_count);
FontEngineStatus font_engine_vector_stroke_outline(const FontEngineVectorCommand *commands,
                                                          uint32_t count, double width, uint32_t cap,
                                                          uint32_t join, double miter, double flatness,
                                                          FontEngineOutlineCommand **out_commands,
                                                          uint32_t *out_count);

FontEngineStatus font_engine_vector_stroke_transformed(
    const FontEngineVectorCommand *commands, uint32_t count, double stroke_width, uint32_t line_cap,
    uint32_t line_join, double miter_limit, const double *dash, const unsigned char *percent,
    uint32_t dash_count, double dash_offset, int offset_percent, double path_length,
    const double transform[6], double scale, double px, double py, int origin_x, int origin_y,
    unsigned char *coverage, int width, int height, int stride);

FontEngineStatus font_engine_shp_rasterize_stroke_coverage(
    const ShpRasterSegment *segments, uint32_t segment_count, const ShpRasterJoin *joins,
    uint32_t join_count, double stroke_width, int origin_x, int origin_y, unsigned char *coverage, int width,
    int height, int stride, uint32_t option_flags);
FontEngineStatus font_engine_stroke_coverage_with_caps(const ShpRasterSegment *segments,
                                                              uint32_t segment_count, double stroke_width,
                                                              uint32_t line_cap, uint32_t line_join,
                                                              double miter_limit, int origin_x, int origin_y,
                                                              unsigned char *coverage, int width, int height,
                                                              int stride, uint32_t option_flags);
FontEngineStatus font_engine_stroke_coverage_transformed(
    const ShpRasterSegment *segments, uint32_t segment_count, double stroke_width, uint32_t line_cap,
    uint32_t line_join, double miter_limit, const double transform[6], double scale, double px, double py,
    int origin_x, int origin_y, unsigned char *coverage, int width, int height, int stride, uint32_t flags);

#endif
