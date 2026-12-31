#include "fontengine/core/FontEngineShpStrokeOutline.h"
#include "fontengine/core/FontEngineShpRasterPath.h"
#include "fontengine/core/FontEngineRasterize.h"
#include "fontengine/core/FontEngineShpCosmeticRaster.h"

#include <stdlib.h>
#include <string.h>

static int stroke_square(const ShpRasterSegment *s, double radius, FontEngineOutlineCommand *commands,
                         uint32_t capacity, uint32_t *count)
{
    ShpStrokePoint p[4];
    double tx = s->has_point_tangent ? s->point_tangent_x : 1.0;
    double ty = s->has_point_tangent ? s->point_tangent_y : 0.0;
    double x = s->x1, y = s->y1;
    p[0].x = x + radius * (tx - ty);
    p[0].y = y + radius * (ty + tx);
    p[1].x = x + radius * (-tx - ty);
    p[1].y = y + radius * (-ty + tx);
    p[2].x = x + radius * (-tx + ty);
    p[2].y = y + radius * (-ty - tx);
    p[3].x = x + radius * (tx + ty);
    p[3].y = y + radius * (ty - tx);
    return append_contour(commands, capacity, count, p, 4u, 0);
}

/* Preserve explicit closure while removing redundant zero-length edges. */
uint32_t font_engine_normalize_stroke_segments(ShpRasterSegment *segments, uint32_t count)
{
    uint32_t i, written = 0u, start = 0u;
    for (i = 0u; i < count; ++i) {
        ShpRasterSegment s = segments[i];
        if (!s.joins_previous)
            start = written;
        if (s.x1 == s.x2 && s.y1 == s.y2) {
            if (s.closes_subpath && written > start)
                segments[written - 1u].closes_subpath = 1;
            else if (written == start) {
                s.joins_previous = 0;
                segments[written++] = s;
            }
            continue;
        }
        if (written == start + 1u && segments[start].x1 == segments[start].x2 &&
            segments[start].y1 == segments[start].y2) {
            --written;
        }
        s.joins_previous = written > start;
        segments[written++] = s;
    }
    return written;
}

/* Construct the stroke in its own coordinate system before applying any affine map. */
FontEngineStatus font_engine_stroke_outline(const ShpRasterSegment *segments,
                                                   uint32_t segment_count, double stroke_width, uint32_t cap,
                                                   uint32_t line_join, double miter_limit,
                                                   FontEngineOutlineCommand **out_commands,
                                                   uint32_t *out_count)
{
    FontEngineOutlineCommand *commands;
    ShpStrokePoint *left_points, *right_points;
    uint32_t command_capacity, command_count = 0u, first = 0u;
    size_t point_capacity;
    int explicit_closure = 1;
    if (!out_commands || !out_count || (segment_count && !segments) || cap > 2u || line_join > 2u ||
        !(miter_limit >= 1.0) || !(stroke_width >= 0.0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_commands = 0;
    *out_count = 0u;
    if (!segment_count || stroke_width == 0.0)
        return FONT_ENGINE_OK;
    if (segment_count > (uint32_t)(((size_t)-1 - 12u) / 40u) || segment_count > (0xffffffffu - 12u) / 40u)
        return FONT_ENGINE_OUT_OF_MEMORY;
    command_capacity = explicit_closure ? segment_count * 40u + 12u : segment_count * 10u + 4u;
    point_capacity = (size_t)segment_count * (explicit_closure ? 18u : 3u) + 2u;
    if (point_capacity > ((size_t)-1) / sizeof(*left_points) ||
        (size_t)command_capacity > ((size_t)-1) / sizeof(*commands))
        return FONT_ENGINE_OUT_OF_MEMORY;
    commands = (FontEngineOutlineCommand *)malloc((size_t)command_capacity * sizeof(*commands));
    left_points = (ShpStrokePoint *)malloc(point_capacity * sizeof(*left_points));
    right_points = (ShpStrokePoint *)malloc(point_capacity * sizeof(*right_points));
    if (commands == 0 || left_points == 0 || right_points == 0) {
        free(commands);
        free(left_points);
        free(right_points);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    while (first < segment_count) {
        uint32_t last = first;
        uint32_t count, left_count = 0u, right_count = 0u;
        int closed;
        while (last + 1u < segment_count && (!explicit_closure || !segments[last].closes_subpath) &&
               segments_connect(&segments[last], &segments[last + 1u]))
            ++last;
        count = last - first + 1u;
        closed = explicit_closure ? segments[last].closes_subpath
                                  : (count > 2u && segments[first].x1 == segments[last].x2 &&
                                     segments[first].y1 == segments[last].y2);
        if (explicit_closure) {
            uint32_t n;
            int point = 1;
            for (n = first; n <= last; ++n)
                if (segments[n].x1 != segments[n].x2 || segments[n].y1 != segments[n].y2)
                    point = 0;
            if (point) {
                if ((cap == 1u && !stroke_point(segments[first].x1, segments[first].y1, stroke_width * 0.5,
                                                commands, command_capacity, &command_count)) ||
                    (cap == 2u && segments[first].has_point_tangent &&
                     !stroke_square(&segments[first], stroke_width * 0.5, commands, command_capacity,
                                    &command_count))) {
                    free(commands);
                    free(left_points);
                    free(right_points);
                    return FONT_ENGINE_OUT_OF_MEMORY;
                }
                first = last + 1u;
                continue;
            }
        }
        if (closed) {
            if (!build_side(segments, first, count, 1, 1.0, stroke_width * 0.5, stroke_width, left_points,
                            (uint32_t)point_capacity, &left_count, line_join, miter_limit) ||
                !build_side(segments, first, count, 1, -1.0, stroke_width * 0.5, stroke_width, right_points,
                            (uint32_t)point_capacity, &right_count, line_join, miter_limit) ||
                !append_contour(commands, command_capacity, &command_count, left_points, left_count, 0) ||
                !append_contour(commands, command_capacity, &command_count, right_points, right_count, 1)) {
                free(commands);
                free(left_points);
                free(right_points);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
        } else if (!build_side(segments, first, count, 0, 1.0, stroke_width * 0.5, stroke_width, left_points,
                               (uint32_t)point_capacity, &left_count, line_join, miter_limit) ||
                   !build_side(segments, first, count, 0, -1.0, stroke_width * 0.5, stroke_width,
                               right_points, (uint32_t)point_capacity, &right_count, line_join,
                               miter_limit) ||
                   !append_open_outline(commands, command_capacity, &command_count, left_points, left_count,
                                        right_points, right_count, &segments[first], &segments[last],
                                        stroke_width * 0.5, cap)) {
            free(commands);
            free(left_points);
            free(right_points);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        first = last + 1u;
    }
    free(left_points);
    free(right_points);
    *out_commands = commands;
    *out_count = command_count;
    return FONT_ENGINE_OK;
}

static FontEngineStatus stroke_coverage(const ShpRasterSegment *segments, uint32_t segment_count,
                                           const ShpRasterJoin *joins, uint32_t join_count,
                                           double stroke_width, int origin_x, int origin_y,
                                           unsigned char *coverage, int width, int height, int stride,
                                           uint32_t option_flags, uint32_t cap, int explicit_closure,
                                           int line_join, double miter_limit, const double *transform,
                                           double scale, double px, double py)
{
    FontEngineOutlineCommand *commands;
    ShpStrokePoint *left_points, *right_points;
    uint32_t command_capacity, command_count = 0u, first = 0u;
    size_t point_capacity;
    FontEngineStatus status;
    (void)joins;
    (void)join_count;
    if ((segment_count != 0u && segments == 0) || (width != 0 && height != 0 && coverage == 0) || width < 0 ||
        height < 0 || stride < width || stroke_width < 0.0 || cap > 2u ||
        (explicit_closure && (line_join < 0 || line_join > 2 || !(miter_limit >= 1.0))) ||
        (option_flags & ~(FONT_ENGINE_RENDER_MONOCHROME | FONT_ENGINE_RENDER_NO_ANTIALIAS |
                          FONT_ENGINE_RENDER_GRAYSCALE | FONT_ENGINE_RENDER_NO_HINTING)) != 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (width == 0 || height == 0 || stroke_width == 0.0 || segment_count == 0u)
        return FONT_ENGINE_OK;
    if (!explicit_closure && cap == 0u && stroke_width <= 1.0 &&
        (option_flags & (FONT_ENGINE_RENDER_MONOCHROME | FONT_ENGINE_RENDER_NO_ANTIALIAS)) == 0u) {
        unsigned int opacity = (unsigned int)(stroke_width * 256.0);
        status = font_engine_shp_rasterize_cosmetic(segments, segment_count, opacity, origin_x, origin_y,
                                                        coverage, width, height, stride);
        if (status != FONT_ENGINE_UNSUPPORTED)
            return status;
    }
    if (explicit_closure) {
        status = font_engine_stroke_outline(segments, segment_count, stroke_width, cap,
                                                (uint32_t)line_join, miter_limit, &commands, &command_count);
        if (status != FONT_ENGINE_OK)
            return status;
    } else {
        if (segment_count > (uint32_t)(((size_t)-1 - 12u) / 40u) || segment_count > (0xffffffffu - 12u) / 40u)
            return FONT_ENGINE_OUT_OF_MEMORY;
        command_capacity = explicit_closure ? segment_count * 40u + 12u : segment_count * 10u + 4u;
        point_capacity = (size_t)segment_count * (explicit_closure ? 18u : 3u) + 2u;
        if (point_capacity > ((size_t)-1) / sizeof(*left_points) ||
            (size_t)command_capacity > ((size_t)-1) / sizeof(*commands))
            return FONT_ENGINE_OUT_OF_MEMORY;
        commands = (FontEngineOutlineCommand *)malloc((size_t)command_capacity * sizeof(*commands));
        left_points = (ShpStrokePoint *)malloc(point_capacity * sizeof(*left_points));
        right_points = (ShpStrokePoint *)malloc(point_capacity * sizeof(*right_points));
        if (commands == 0 || left_points == 0 || right_points == 0) {
            free(commands);
            free(left_points);
            free(right_points);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        while (first < segment_count) {
            uint32_t last = first;
            uint32_t count, left_count = 0u, right_count = 0u;
            int closed;
            while (last + 1u < segment_count && (!explicit_closure || !segments[last].closes_subpath) &&
                   segments_connect(&segments[last], &segments[last + 1u]))
                ++last;
            count = last - first + 1u;
            closed = explicit_closure ? segments[last].closes_subpath
                                      : (count > 2u && segments[first].x1 == segments[last].x2 &&
                                         segments[first].y1 == segments[last].y2);
            if (explicit_closure) {
                uint32_t n;
                int point = 1;
                for (n = first; n <= last; ++n)
                    if (segments[n].x1 != segments[n].x2 || segments[n].y1 != segments[n].y2)
                        point = 0;
                if (point) {
                    if ((cap == 1u &&
                         !stroke_point(segments[first].x1, segments[first].y1, stroke_width * 0.5, commands,
                                       command_capacity, &command_count)) ||
                        (cap == 2u && segments[first].has_point_tangent &&
                         !stroke_square(&segments[first], stroke_width * 0.5, commands, command_capacity,
                                        &command_count))) {
                        free(commands);
                        free(left_points);
                        free(right_points);
                        return FONT_ENGINE_OUT_OF_MEMORY;
                    }
                    first = last + 1u;
                    continue;
                }
            }
            if (closed) {
                if (!build_side(segments, first, count, 1, 1.0, stroke_width * 0.5, stroke_width, left_points,
                                (uint32_t)point_capacity, &left_count, line_join, miter_limit) ||
                    !build_side(segments, first, count, 1, -1.0, stroke_width * 0.5, stroke_width,
                                right_points, (uint32_t)point_capacity, &right_count, line_join,
                                miter_limit) ||
                    !append_contour(commands, command_capacity, &command_count, left_points, left_count, 0) ||
                    !append_contour(commands, command_capacity, &command_count, right_points, right_count,
                                    1)) {
                    free(commands);
                    free(left_points);
                    free(right_points);
                    return FONT_ENGINE_OUT_OF_MEMORY;
                }
            } else if (!build_side(segments, first, count, 0, 1.0, stroke_width * 0.5, stroke_width,
                                   left_points, (uint32_t)point_capacity, &left_count, line_join,
                                   miter_limit) ||
                       !build_side(segments, first, count, 0, -1.0, stroke_width * 0.5, stroke_width,
                                   right_points, (uint32_t)point_capacity, &right_count, line_join,
                                   miter_limit) ||
                       !append_open_outline(commands, command_capacity, &command_count, left_points,
                                            left_count, right_points, right_count, &segments[first],
                                            &segments[last], stroke_width * 0.5, cap)) {
                free(commands);
                free(left_points);
                free(right_points);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
            first = last + 1u;
        }
        free(left_points);
        free(right_points);
    }
    if (transform != 0) {
        uint32_t i;
        for (i = 0u; i < command_count; ++i) {
            FontEngineOutlineCommand *c = &commands[i];
            double *xs[3], *ys[3];
            unsigned int j, n = c->opcode == FONT_ENGINE_OUTLINE_CUBIC   ? 3u
                                : c->opcode == FONT_ENGINE_OUTLINE_CLOSE ? 0u
                                                                             : 1u;
            xs[0] = &c->x1;
            xs[1] = &c->x2;
            xs[2] = &c->x3;
            ys[0] = &c->y1;
            ys[1] = &c->y2;
            ys[2] = &c->y3;
            for (j = 0u; j < n; ++j) {
                double x = *xs[j], y = *ys[j];
                *xs[j] = (transform[0] * x + transform[2] * y + transform[4]) * scale + px;
                *ys[j] = (transform[1] * x + transform[3] * y + transform[5]) * scale - py;
            }
        }
    }
    status = font_engine_rasterize_outline_commands(commands, command_count, 1.0, origin_x, origin_y,
                                                        coverage, width, height, stride, option_flags);
    free(commands);
    return status;
}

FontEngineStatus font_engine_shp_rasterize_stroke_coverage(
    const ShpRasterSegment *segments, uint32_t segment_count, const ShpRasterJoin *joins,
    uint32_t join_count, double stroke_width, int origin_x, int origin_y, unsigned char *coverage, int width,
    int height, int stride, uint32_t option_flags)
{
    return stroke_coverage(segments, segment_count, joins, join_count, stroke_width, origin_x, origin_y,
                           coverage, width, height, stride, option_flags, 0u, 0, -1, 0.0, 0, 1.0, 0.0, 0.0);
}

FontEngineStatus font_engine_stroke_coverage_with_caps(const ShpRasterSegment *segments,
                                                              uint32_t segment_count, double stroke_width,
                                                              uint32_t line_cap, uint32_t line_join,
                                                              double miter_limit, int origin_x, int origin_y,
                                                              unsigned char *coverage, int width, int height,
                                                              int stride, uint32_t option_flags)
{
    return stroke_coverage(segments, segment_count, 0, 0u, stroke_width, origin_x, origin_y, coverage, width,
                           height, stride, option_flags, line_cap, 1, (int)line_join, miter_limit, 0, 1.0,
                           0.0, 0.0);
}

FontEngineStatus font_engine_stroke_coverage_transformed(
    const ShpRasterSegment *segments, uint32_t segment_count, double stroke_width, uint32_t line_cap,
    uint32_t line_join, double miter_limit, const double transform[6], double scale, double px, double py,
    int origin_x, int origin_y, unsigned char *coverage, int width, int height, int stride, uint32_t flags)
{
    return stroke_coverage(segments, segment_count, 0, 0u, stroke_width, origin_x, origin_y, coverage, width,
                           height, stride, flags, line_cap, 1, (int)line_join, miter_limit, transform, scale,
                           px, py);
}

FontEngineStatus font_engine_vector_stroke_outline(const FontEngineVectorCommand *commands,
                                                          uint32_t count, double width, uint32_t cap,
                                                          uint32_t join, double miter, double flatness,
                                                          FontEngineOutlineCommand **out_commands,
                                                          uint32_t *out_count)
{
    ShpRasterPath path;
    FontEngineStatus status = fe_shp_raster_build_path(commands, count, 1.0, 0.0, 0.0, flatness, &path);
    if (status == FONT_ENGINE_OK) {
        uint32_t written = font_engine_normalize_stroke_segments(path.segments, path.count);
        status = font_engine_stroke_outline(path.segments, written, width, cap, join, miter, out_commands,
                                                out_count);
    }
    free(path.segments);
    free(path.joins);
    return status;
}
