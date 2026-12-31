#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineShpDash.h"
#include "fontengine/core/FontEngineShpRasterPath.h"
#include "fontengine/core/FontEngineShpStrokeOutline.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

int segments_connect(const ShpRasterSegment *previous, const ShpRasterSegment *next);

static double point_cross(double ax, double ay, double bx, double by)
{
    return ax * by - ay * bx;
}

static int append_point(ShpStrokePoint *points, uint32_t capacity, uint32_t *count, double x, double y)
{
    if (*count >= capacity)
        return 0;
    points[*count].x = x;
    points[*count].y = y;
    ++*count;
    return 1;
}

static void offset_point(const ShpRasterSegment *segment, int at_end, double side, double radius,
                         ShpStrokePoint *point)
{
    double dx = segment->x2 - segment->x1;
    double dy = segment->y2 - segment->y1;
    double length = sqrt(dx * dx + dy * dy);
    double x = at_end ? segment->x2 : segment->x1;
    double y = at_end ? segment->y2 : segment->y1;
    if (length == 0.0) {
        point->x = x;
        point->y = y;
    } else {
        point->x = x - side * dy * radius / length;
        point->y = y + side * dx * radius / length;
    }
}

static int append_join(ShpStrokePoint *points, uint32_t capacity, uint32_t *count,
                       const ShpRasterSegment *previous, const ShpRasterSegment *next, double side,
                       double radius, double stroke_width, int reverse, int line_join, double miter_limit)
{
    double previous_x = previous->x2 - previous->x1;
    double previous_y = previous->y2 - previous->y1;
    double next_x = next->x2 - next->x1;
    double next_y = next->y2 - next->y1;
    double previous_length = sqrt(previous_x * previous_x + previous_y * previous_y);
    double next_length = sqrt(next_x * next_x + next_y * next_y);
    double first_x, first_y, second_x, second_y, first_length, second_length;
    double turn, delta_x, delta_y, distance, previous_start_t, next_end_t;
    double shortcut_angle, previous_angle, angle_delta;
    ShpStrokePoint first, second, intersection, result[4];
    uint32_t result_count = 0u, index;
    ShpStrokePoint vertex;
    vertex.x = previous->x2;
    vertex.y = previous->y2;
    if (previous_length == 0.0 || next_length == 0.0)
        return 1;
    if (reverse) {
        first_x = -next_x / next_length;
        first_y = -next_y / next_length;
        second_x = -previous_x / previous_length;
        second_y = -previous_y / previous_length;
        first_length = next_length;
        second_length = previous_length;
        offset_point(next, 0, side, radius, &first);
        offset_point(previous, 1, side, radius, &second);
    } else {
        first_x = previous_x / previous_length;
        first_y = previous_y / previous_length;
        second_x = next_x / next_length;
        second_y = next_y / next_length;
        first_length = previous_length;
        second_length = next_length;
        offset_point(previous, 1, side, radius, &first);
        offset_point(next, 0, side, radius, &second);
    }
    turn = point_cross(first_x, first_y, second_x, second_y);
    if (fabs(turn) < 1.0e-12) {
        result[result_count++] = first;
        if ((first_x * second_x + first_y * second_y) < 0.0)
            result[result_count++] = vertex;
        result[result_count++] = second;
        goto append_result;
    }
    delta_x = second.x - first.x;
    delta_y = second.y - first.y;
    distance = (delta_x * second_y - delta_y * second_x) / turn;
    intersection.x = first.x + first_x * distance;
    intersection.y = first.y + first_y * distance;
    if (line_join >= 0) {
        double original_turn = point_cross(previous_x, previous_y, next_x, next_y);
        double dx = intersection.x - vertex.x, dy = intersection.y - vertex.y;
        if (original_turn * side < 0.0) {
            if (line_join == 1) {
                double a = atan2(first.y - vertex.y, first.x - vertex.x);
                double b = atan2(second.y - vertex.y, second.x - vertex.x);
                double sweep = b - a;
                uint32_t step, steps;
                if (turn > 0.0 && sweep < 0.0)
                    sweep += 2.0 * 3.14159265358979323846;
                if (turn < 0.0 && sweep > 0.0)
                    sweep -= 2.0 * 3.14159265358979323846;
                steps = (uint32_t)ceil(fabs(sweep) / (3.14159265358979323846 / 8.0));
                if (steps == 0u)
                    steps = 1u;
                for (step = 0u; step <= steps; ++step) {
                    double angle = a + sweep * (double)step / (double)steps;
                    if (!append_point(points, capacity, count, vertex.x + radius * cos(angle),
                                      vertex.y + radius * sin(angle)))
                        return 0;
                }
                return 1;
            }
            if (line_join == 2 || dx * dx + dy * dy > radius * radius * miter_limit * miter_limit)
                return append_point(points, capacity, count, first.x, first.y) &&
                       append_point(points, capacity, count, second.x, second.y);
        }
        return append_point(points, capacity, count, intersection.x, intersection.y);
    }
    previous_start_t = (distance + first_length) / first_length;
    next_end_t =
        ((intersection.x - second.x) * second_x + (intersection.y - second.y) * second_y) / second_length;
    /* Peare flips SHP y before QPainter stroking; these inputs are still y-up. */
    shortcut_angle = atan2(second.y - first.y, second.x - first.x);
    previous_angle = atan2(first_y, first_x);
    angle_delta = fmod(previous_angle - shortcut_angle, 2.0 * 3.14159265358979323846);
    if (angle_delta < 0.0)
        angle_delta += 2.0 * 3.14159265358979323846;
    if ((previous_start_t >= 0.0 && previous_start_t <= 1.0 && next_end_t >= 0.0 && next_end_t <= 1.0) ||
        angle_delta > 3.14159265358979323846 / 2.0) {
        result[result_count++] = vertex;
        result[result_count++] = second;
    } else {
        double miter_dx = intersection.x - first.x;
        double miter_dy = intersection.y - first.y;
        double miter_distance = sqrt(miter_dx * miter_dx + miter_dy * miter_dy);
        double miter_limit = stroke_width * 2.0;
        if (miter_distance <= miter_limit) {
            result[result_count++] = first;
            result[result_count++] = intersection;
        } else {
            ShpStrokePoint clipped_previous, clipped_next;
            clipped_previous.x = first.x + first_x * miter_limit;
            clipped_previous.y = first.y + first_y * miter_limit;
            clipped_next.x = second.x - second_x * miter_limit;
            clipped_next.y = second.y - second_y * miter_limit;
            result[result_count++] = clipped_previous;
            result[result_count++] = clipped_next;
        }
        result[result_count++] = second;
    }
append_result:
    for (index = 0u; index < result_count; ++index) {
        uint32_t result_index = reverse ? result_count - index - 1u : index;
        if (!append_point(points, capacity, count, result[result_index].x, result[result_index].y))
            return 0;
    }
    return 1;
}

int build_side(const ShpRasterSegment *segments, uint32_t first, uint32_t count, int closed, double side,
               double radius, double stroke_width, ShpStrokePoint *points, uint32_t capacity,
               uint32_t *out_count, int line_join, double miter_limit)
{
    uint32_t index;
    *out_count = 0u;
    if (count == 0u)
        return 1;
    if (closed) {
        for (index = 0u; index < count; ++index) {
            uint32_t previous_index = index == 0u ? count - 1u : index - 1u;
            if (!append_join(points, capacity, out_count, &segments[first + previous_index],
                             &segments[first + index], side, radius, stroke_width, side > 0.0, line_join,
                             miter_limit))
                return 0;
        }
        return *out_count >= 3u;
    }
    offset_point(&segments[first], 0, side, radius, &points[0]);
    *out_count = 1u;
    for (index = 1u; index < count; ++index) {
        if (!append_join(points, capacity, out_count, &segments[first + index - 1u], &segments[first + index],
                         side, radius, stroke_width, side > 0.0, line_join, miter_limit))
            return 0;
    }
    {
        ShpStrokePoint end;
        offset_point(&segments[first + count - 1u], 1, side, radius, &end);
        if (!append_point(points, capacity, out_count, end.x, end.y))
            return 0;
    }
    return *out_count >= 2u;
}

static int append_outline_point(FontEngineOutlineCommand *commands, uint32_t capacity, uint32_t *count,
                                uint32_t opcode, ShpStrokePoint point)
{
    FontEngineOutlineCommand *command;
    if (*count >= capacity)
        return 0;
    command = &commands[*count];
    memset(command, 0, sizeof(*command));
    command->opcode = (FontEngineOutlineOpcode)opcode;
    command->x1 = point.x;
    command->y1 = point.y;
    ++*count;
    return 1;
}

int append_contour(FontEngineOutlineCommand *commands, uint32_t capacity, uint32_t *command_count,
                   const ShpStrokePoint *points, uint32_t point_count, int reverse)
{
    uint32_t index;
    if (point_count < 3u ||
        !append_outline_point(commands, capacity, command_count, FONT_ENGINE_OUTLINE_MOVE,
                              points[reverse ? point_count - 1u : 0u]))
        return 0;
    if (reverse) {
        for (index = point_count - 1u; index > 0u; --index)
            if (!append_outline_point(commands, capacity, command_count, FONT_ENGINE_OUTLINE_LINE,
                                      points[index - 1u]))
                return 0;
    } else {
        for (index = 1u; index < point_count; ++index)
            if (!append_outline_point(commands, capacity, command_count, FONT_ENGINE_OUTLINE_LINE,
                                      points[index]))
                return 0;
    }
    if (*command_count >= capacity)
        return 0;
    memset(&commands[*command_count], 0, sizeof(commands[*command_count]));
    commands[*command_count].opcode = FONT_ENGINE_OUTLINE_CLOSE;
    ++*command_count;
    return 1;
}

int append_open_outline(FontEngineOutlineCommand *commands, uint32_t capacity, uint32_t *command_count,
                        const ShpStrokePoint *left_points, uint32_t left_count,
                        const ShpStrokePoint *right_points, uint32_t right_count,
                        const ShpRasterSegment *first, const ShpRasterSegment *last, double radius,
                        uint32_t cap)
{
    uint32_t index;
    if (left_count < 2u || right_count < 2u ||
        !append_outline_point(commands, capacity, command_count, FONT_ENGINE_OUTLINE_MOVE,
                              left_points[0]))
        return 0;
    for (index = 1u; index < left_count; ++index)
        if (!append_outline_point(commands, capacity, command_count, FONT_ENGINE_OUTLINE_LINE,
                                  left_points[index]))
            return 0;
    if (cap != 0u) {
        double dx = last->x2 - last->x1, dy = last->y2 - last->y1;
        double length = sqrt(dx * dx + dy * dy);
        ShpStrokePoint a = left_points[left_count - 1u], b = right_points[right_count - 1u];
        if (length > 0.0) {
            double tx = dx / length, ty = dy / length;
            if (cap == 2u) {
                a.x += radius * tx;
                a.y += radius * ty;
                b.x += radius * tx;
                b.y += radius * ty;
                if (!append_outline_point(commands, capacity, command_count, FONT_ENGINE_OUTLINE_LINE,
                                          a) ||
                    !append_outline_point(commands, capacity, command_count, FONT_ENGINE_OUTLINE_LINE, b))
                    return 0;
            } else if (cap == 1u) {
                /* Round caps are two quarter circles. */
                double nx = (a.x - b.x) * 0.5, ny = (a.y - b.y) * 0.5;
                double mx = (a.x + b.x) * 0.5 + radius * tx;
                double my = (a.y + b.y) * 0.5 + radius * ty;
                double k = 0.5522847498307936;
                FontEngineOutlineCommand *c;
                if (*command_count + 2u > capacity)
                    return 0;
                c = &commands[(*command_count)++];
                memset(c, 0, sizeof(*c));
                c->opcode = FONT_ENGINE_OUTLINE_CUBIC;
                c->x1 = a.x + k * radius * tx;
                c->y1 = a.y + k * radius * ty;
                c->x2 = mx + k * nx;
                c->y2 = my + k * ny;
                c->x3 = mx;
                c->y3 = my;
                c = &commands[(*command_count)++];
                memset(c, 0, sizeof(*c));
                c->opcode = FONT_ENGINE_OUTLINE_CUBIC;
                c->x1 = mx - k * nx;
                c->y1 = my - k * ny;
                c->x2 = b.x + k * radius * tx;
                c->y2 = b.y + k * radius * ty;
                c->x3 = b.x;
                c->y3 = b.y;
            }
        }
    }
    for (index = right_count; index > 0u; --index)
        if (!append_outline_point(commands, capacity, command_count, FONT_ENGINE_OUTLINE_LINE,
                                  right_points[index - 1u]))
            return 0;
    if (cap != 0u) {
        double dx = first->x1 - first->x2, dy = first->y1 - first->y2;
        double length = sqrt(dx * dx + dy * dy);
        ShpStrokePoint a = right_points[0], b = left_points[0];
        if (length > 0.0) {
            double tx = dx / length, ty = dy / length;
            if (cap == 2u) {
                a.x += radius * tx;
                a.y += radius * ty;
                b.x += radius * tx;
                b.y += radius * ty;
                if (!append_outline_point(commands, capacity, command_count, FONT_ENGINE_OUTLINE_LINE,
                                          a) ||
                    !append_outline_point(commands, capacity, command_count, FONT_ENGINE_OUTLINE_LINE, b))
                    return 0;
            } else if (cap == 1u) {
                double nx = (a.x - b.x) * 0.5, ny = (a.y - b.y) * 0.5;
                double mx = (a.x + b.x) * 0.5 + radius * tx;
                double my = (a.y + b.y) * 0.5 + radius * ty;
                double k = 0.5522847498307936;
                FontEngineOutlineCommand *c;
                if (*command_count + 2u > capacity)
                    return 0;
                c = &commands[(*command_count)++];
                memset(c, 0, sizeof(*c));
                c->opcode = FONT_ENGINE_OUTLINE_CUBIC;
                c->x1 = a.x + k * radius * tx;
                c->y1 = a.y + k * radius * ty;
                c->x2 = mx + k * nx;
                c->y2 = my + k * ny;
                c->x3 = mx;
                c->y3 = my;
                c = &commands[(*command_count)++];
                memset(c, 0, sizeof(*c));
                c->opcode = FONT_ENGINE_OUTLINE_CUBIC;
                c->x1 = mx - k * nx;
                c->y1 = my - k * ny;
                c->x2 = b.x + k * radius * tx;
                c->y2 = b.y + k * radius * ty;
                c->x3 = b.x;
                c->y3 = b.y;
            }
        }
    }
    if (*command_count >= capacity)
        return 0;
    memset(&commands[*command_count], 0, sizeof(commands[*command_count]));
    commands[*command_count].opcode = FONT_ENGINE_OUTLINE_CLOSE;
    ++*command_count;
    return 1;
}
int segments_connect(const ShpRasterSegment *previous, const ShpRasterSegment *next)
{
    return next->joins_previous && previous->x2 == next->x1 && previous->y2 == next->y1;
}

int stroke_point(double x, double y, double radius, FontEngineOutlineCommand *commands, uint32_t capacity,
                 uint32_t *count)
{
    FontEngineOutlineCommand *c;
    double k = radius * 0.5522847498307936;
    if (*count > capacity || capacity - *count < 6u)
        return 0;
    c = commands + *count;
    *count += 6u;
    memset(c, 0, 6u * sizeof(*c));
    c[0].opcode = FONT_ENGINE_OUTLINE_MOVE;
    c[0].x1 = x + radius;
    c[0].y1 = y;
    c[1].opcode = FONT_ENGINE_OUTLINE_CUBIC;
    c[1].x1 = x + radius;
    c[1].y1 = y + k;
    c[1].x2 = x + k;
    c[1].y2 = y + radius;
    c[1].x3 = x;
    c[1].y3 = y + radius;
    c[2].opcode = FONT_ENGINE_OUTLINE_CUBIC;
    c[2].x1 = x - k;
    c[2].y1 = y + radius;
    c[2].x2 = x - radius;
    c[2].y2 = y + k;
    c[2].x3 = x - radius;
    c[2].y3 = y;
    c[3].opcode = FONT_ENGINE_OUTLINE_CUBIC;
    c[3].x1 = x - radius;
    c[3].y1 = y - k;
    c[3].x2 = x - k;
    c[3].y2 = y - radius;
    c[3].x3 = x;
    c[3].y3 = y - radius;
    c[4].opcode = FONT_ENGINE_OUTLINE_CUBIC;
    c[4].x1 = x + k;
    c[4].y1 = y - radius;
    c[4].x2 = x + radius;
    c[4].y2 = y - k;
    c[4].x3 = x + radius;
    c[4].y3 = y;
    c[5].opcode = FONT_ENGINE_OUTLINE_CLOSE;
    return 1;
}

FontEngineStatus font_engine_vector_stroke(const FontEngineVectorCommand *commands, uint32_t count,
                                                  double stroke_width, uint32_t line_cap, uint32_t line_join,
                                                  double miter_limit, double device_scale, double subpixel_x,
                                                  double subpixel_y, int origin_x, int origin_y,
                                                  unsigned char *coverage, int width, int height, int stride,
                                                  uint32_t flags)
{
    ShpRasterPath path;
    FontEngineStatus status =
        fe_shp_raster_build_path(commands, count, device_scale, subpixel_x, -subpixel_y, 0.05, &path);
    if (status == FONT_ENGINE_OK) {
        double effective_width = stroke_width * device_scale;
        if (effective_width == 0.0)
            effective_width = 1.0;
        if (line_cap <= 2u)
            status = font_engine_stroke_coverage_with_caps(
                path.segments, path.count, effective_width, line_cap, line_join, miter_limit, origin_x,
                origin_y, coverage, width, height, stride, flags);
        else
            status = FONT_ENGINE_INVALID_ARGUMENT;
    }
    free(path.segments);
    free(path.joins);
    return status;
}

FontEngineStatus font_engine_vector_stroke_transformed(
    const FontEngineVectorCommand *commands, uint32_t count, double stroke_width, uint32_t line_cap,
    uint32_t line_join, double miter_limit, const double *dash, const unsigned char *percent,
    uint32_t dash_count, double dash_offset, int offset_percent, double path_length,
    const double transform[6], double scale, double px, double py, int origin_x, int origin_y,
    unsigned char *coverage, int width, int height, int stride)
{
    ShpRasterPath path;
    ShpRasterSegment *dashed = 0;
    const ShpRasterSegment *segments;
    uint32_t segment_count;
    double magnification =
        transform
            ? scale * (fabs(transform[0]) + fabs(transform[1]) + fabs(transform[2]) + fabs(transform[3]))
            : scale;
    double flatness = magnification > 0.0 ? 0.05 / magnification : 0.05;
    FontEngineStatus status = fe_shp_raster_build_path(commands, count, 1.0, 0.0, 0.0, flatness, &path);
    segments = path.segments;
    segment_count = path.count;
    if (status == FONT_ENGINE_OK) {
        uint32_t i;
        /* SVG gives zero length subpaths square caps as well as round caps. */
        for (i = 0u; i < path.count; ++i) {
            ShpRasterSegment *s = &path.segments[i];
            if (s->x1 == s->x2 && s->y1 == s->y2) {
                s->has_point_tangent = 1;
                s->point_tangent_x = 1.0;
            }
        }
    }
    if (status == FONT_ENGINE_OK && dash_count) {
        double values[FE_SVG_DASH_LIMIT], sum = 0.0, length_scale = 1.0;
        uint32_t i;
        if (dash_count > FE_SVG_DASH_LIMIT || !dash || !percent)
            status = FONT_ENGINE_INVALID_ARGUMENT;
        else {
            if (path_length >= 0.0) {
                double length = 0.0;
                for (i = 0u; i < path.count; ++i) {
                    double x = path.segments[i].x2 - path.segments[i].x1;
                    double y = path.segments[i].y2 - path.segments[i].y1;
                    length += sqrt(x * x + y * y);
                }
                length_scale = path_length == 0.0 ? 1.0e18 : length / path_length;
            }
            for (i = 0u; i < dash_count; ++i) {
                values[i] = dash[i] * (percent[i] ? 1.0 : length_scale);
                sum += values[i];
            }
            if (!offset_percent)
                dash_offset *= length_scale;
            if (sum > 0.0) {
                status = fe_shp_dash_segments(path.segments, path.count, values, dash_count, dash_offset,
                                               &dashed, &segment_count);
                segments = dashed;
            }
        }
    }
    if (status == FONT_ENGINE_OK)
        status = font_engine_stroke_coverage_transformed(
            segments, segment_count, stroke_width, line_cap, line_join, miter_limit, transform, scale, px, py,
            origin_x, origin_y, coverage, width, height, stride, 0u);
    free(dashed);
    free(path.segments);
    free(path.joins);
    return status;
}
