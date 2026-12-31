#include "fontengine/reader/Os2OutlineReader.h"
#include "fontengine/reader/Os2ArcGeometry.h"

#include <math.h>
#include <string.h>

#define OS2_OUTLINE_MAX_GLYPH_COMMANDS 4096u
#define OS2_OUTLINE_MAX_CONTOUR_POINTS 65536u
#define OS2_OUTLINE_MAX_OUTPUT_COMMANDS 3000000u

static uint16_t read_le16(const unsigned char *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int32_t read_s8(unsigned char value)
{
    return value < 128u ? (int32_t)value : (int32_t)value - 256;
}

static int append_command(Os2OutlineSink *sink, FontEngineOutlineOpcode opcode, double x, double y)
{
    if (sink->count >= OS2_OUTLINE_MAX_OUTPUT_COMMANDS)
        return 0;
    if (sink->commands != 0) {
        if (sink->count >= sink->capacity)
            return 0;
        memset(&sink->commands[sink->count], 0, sizeof(sink->commands[sink->count]));
        sink->commands[sink->count].opcode = opcode;
        sink->commands[sink->count].x1 = x;
        sink->commands[sink->count].y1 = y;
    }
    ++sink->count;
    return 1;
}

int fe_os2_outline_close(Os2OutlineSink *sink)
{
    if (sink->contour_points == 0u)
        return 1;
    if (sink->contour_points >= 3u) {
        if (!append_command(sink, FONT_ENGINE_OUTLINE_CLOSE, 0.0, 0.0))
            return 0;
    } else {
        sink->count = sink->contour_start;
    }
    sink->contour_points = 0u;
    return 1;
}

int fe_os2_outline_point(Os2OutlineSink *sink, double x, double y)
{
    FontEngineOutlineOpcode opcode;
    if (sink->contour_points != 0u && fabs(sink->last_x - x) < 0.0001 && fabs(sink->last_y - y) < 0.0001)
        return 1;
    if (sink->contour_points >= OS2_OUTLINE_MAX_CONTOUR_POINTS)
        return 0;
    if (sink->contour_points == 0u) {
        sink->contour_start = sink->count;
        sink->first_x = x;
        sink->first_y = y;
        opcode = FONT_ENGINE_OUTLINE_MOVE;
    } else {
        opcode = FONT_ENGINE_OUTLINE_LINE;
    }
    if (!append_command(sink, opcode, x, y))
        return 0;
    sink->last_x = x;
    sink->last_y = y;
    ++sink->contour_points;
    return 1;
}

int fe_os2_outline_cubic(Os2OutlineSink *sink, double x1, double y1, double x2, double y2, double x3,
                          double y3)
{
    uint32_t index = sink->count;
    if (sink->contour_points == 0u || sink->contour_points > OS2_OUTLINE_MAX_CONTOUR_POINTS - 3u ||
        !append_command(sink, FONT_ENGINE_OUTLINE_CUBIC, x1, y1))
        return 0;
    if (sink->commands != 0) {
        sink->commands[index].x2 = x2;
        sink->commands[index].y2 = y2;
        sink->commands[index].x3 = x3;
        sink->commands[index].y3 = y3;
    }
    sink->last_x = x3;
    sink->last_y = y3;
    sink->contour_points += 3u;
    return 1;
}

static int emit_cubics(const unsigned char *bytes, uint32_t start, uint32_t end, int32_t ascent,
                       int given_position, double *current_x, double *current_y, int *has_current,
                       Os2OutlineSink *sink)
{
    uint32_t position = start;
    if (given_position) {
        if (end - position < 4u || (end - position - 4u) % 12u != 0u || !fe_os2_outline_close(sink))
            return 0;
        *current_x = (double)(int16_t)read_le16(bytes + position);
        *current_y = (double)(int16_t)read_le16(bytes + position + 2u);
        position += 4u;
        *has_current = 1;
    } else if (!*has_current || (end - position) % 12u != 0u) {
        return 0;
    }
    if (sink->contour_points == 0u && !fe_os2_outline_point(sink, *current_x, (double)ascent - *current_y))
        return 0;
    while (position < end) {
        double x1 = (double)(int16_t)read_le16(bytes + position);
        double y1 = (double)ascent - (double)(int16_t)read_le16(bytes + position + 2u);
        double x2 = (double)(int16_t)read_le16(bytes + position + 4u);
        double y2 = (double)ascent - (double)(int16_t)read_le16(bytes + position + 6u);
        *current_x = (double)(int16_t)read_le16(bytes + position + 8u);
        *current_y = (double)(int16_t)read_le16(bytes + position + 10u);
        if (!fe_os2_outline_cubic(sink, x1, y1, x2, y2, *current_x, (double)ascent - *current_y))
            return 0;
        position += 12u;
    }
    return 1;
}

static int emit_box(const unsigned char *bytes, uint32_t start, uint32_t end, int32_t ascent, int given,
                    double *current_x, double *current_y, int *has_current, Os2OutlineSink *sink)
{
    uint32_t pos = start, length = end - start;
    double x0 = *current_x, y0 = *current_y, x1, y1, rx = 0.0, ry = 0.0, sx, sy;
    const double k = 0.5522847498307936;
    uint32_t base = given ? 10u : 6u;
    if ((length != base && length != base + 2u && length != base + 4u) || (!given && !*has_current))
        return 0;
    pos += 2u; /* flags and reserved byte */
    if (given) {
        x0 = (double)(int16_t)read_le16(bytes + pos);
        y0 = (double)(int16_t)read_le16(bytes + pos + 2u);
        pos += 4u;
    }
    x1 = (double)(int16_t)read_le16(bytes + pos);
    y1 = (double)(int16_t)read_le16(bytes + pos + 2u);
    pos += 4u;
    if (length >= base + 2u)
        rx = (double)read_le16(bytes + pos) / 2.0;
    ry = length == base + 4u ? (double)read_le16(bytes + pos + 2u) / 2.0 : rx;
    if (!fe_os2_outline_close(sink))
        return 0;
    sx = x1 >= x0 ? 1.0 : -1.0;
    sy = y1 >= y0 ? 1.0 : -1.0;
    if (rx == 0.0 || ry == 0.0) {
        if (!fe_os2_outline_point(sink, x0, ascent - y0) || !fe_os2_outline_point(sink, x1, ascent - y0) ||
            !fe_os2_outline_point(sink, x1, ascent - y1) || !fe_os2_outline_point(sink, x0, ascent - y1))
            return 0;
    } else {
        if (2.0 * rx > fabs(x1 - x0) || 2.0 * ry > fabs(y1 - y0))
            return 0;
        if (!fe_os2_outline_point(sink, x0 + sx * rx, ascent - y0) ||
            !fe_os2_outline_point(sink, x1 - sx * rx, ascent - y0) ||
            !fe_os2_outline_cubic(sink, x1 - sx * rx * (1.0 - k), ascent - y0, x1,
                                   ascent - y0 - sy * ry * (1.0 - k), x1, ascent - y0 - sy * ry) ||
            !fe_os2_outline_point(sink, x1, ascent - y1 + sy * ry) ||
            !fe_os2_outline_cubic(sink, x1, ascent - y1 + sy * ry * (1.0 - k), x1 - sx * rx * (1.0 - k),
                                   ascent - y1, x1 - sx * rx, ascent - y1) ||
            !fe_os2_outline_point(sink, x0 + sx * rx, ascent - y1) ||
            !fe_os2_outline_cubic(sink, x0 + sx * rx * (1.0 - k), ascent - y1, x0,
                                   ascent - y1 + sy * ry * (1.0 - k), x0, ascent - y1 + sy * ry) ||
            !fe_os2_outline_point(sink, x0, ascent - y0 - sy * ry) ||
            !fe_os2_outline_cubic(sink, x0, ascent - y0 - sy * ry * (1.0 - k), x0 + sx * rx * (1.0 - k),
                                   ascent - y0, x0 + sx * rx, ascent - y0))
            return 0;
    }
    if (!fe_os2_outline_close(sink))
        return 0;
    *current_x = x0;
    *current_y = y0;
    *has_current = 1;
    return 1;
}

static int emit_point_list(const unsigned char *bytes, uint32_t start, uint32_t end, int32_t ascent,
                           Os2OutlineSink *sink)
{
    uint32_t position;
    if (((end - start) & 3u) != 0u)
        return 0;
    for (position = start; position < end; position += 4u) {
        const double x = (double)(int16_t)read_le16(bytes + position);
        const double y = (double)ascent - (double)(int16_t)read_le16(bytes + position + 2u);
        if (!fe_os2_outline_point(sink, x, y))
            return 0;
    }
    return 1;
}

static int emit_relative_lines(const unsigned char *bytes, uint32_t start, uint32_t end, int32_t ascent,
                               int given_position, double *current_x, double *current_y,
                               int *has_current_point, Os2OutlineSink *sink)
{
    uint32_t position = start;
    if (given_position) {
        if (end - position < 4u || ((end - position - 4u) & 1u) != 0u)
            return 0;
        if (!fe_os2_outline_close(sink))
            return 0;
        *current_x = (double)(int16_t)read_le16(bytes + position);
        *current_y = (double)(int16_t)read_le16(bytes + position + 2u);
        position += 4u;
        if (!fe_os2_outline_point(sink, *current_x, (double)ascent - *current_y))
            return 0;
    } else {
        if (!*has_current_point || ((end - position) & 1u) != 0u)
            return 0;
        if (sink->contour_points == 0u &&
            !fe_os2_outline_point(sink, *current_x, (double)ascent - *current_y))
            return 0;
    }
    while (position < end) {
        *current_x += (double)read_s8(bytes[position]);
        *current_y += (double)read_s8(bytes[position + 1u]);
        if (!fe_os2_outline_point(sink, *current_x, (double)ascent - *current_y))
            return 0;
        position += 2u;
    }
    *has_current_point = 1;
    return 1;
}

static int emit_sharp_fillet(double control_x, double control_y, double target_x, double target_y,
                             double weight, int32_t ascent, double *current_x, double *current_y,
                             Os2OutlineSink *sink)
{
    if (!fe_os2_outline_fillet(sink, *current_x, *current_y, control_x, control_y, target_x, target_y,
                                weight, (double)ascent))
        return 0;
    *current_x = target_x;
    *current_y = target_y;
    return 1;
}

static int emit_sharp_fillet_list(const unsigned char *bytes, uint32_t start, uint32_t end, int32_t ascent,
                                  double *current_x, double *current_y, Os2OutlineSink *sink)
{
    uint32_t payload_bytes, segment_count, segment;
    uint32_t points_start, sharpness_start;
    payload_bytes = end - start;
    /* Some IBM outline resources have a trailing word after the arrays. */
    if ((payload_bytes % 12u) == 2u && payload_bytes >= 14u)
        payload_bytes -= 2u;
    if ((payload_bytes % 12u) != 0u)
        return 0;
    segment_count = payload_bytes / 12u;
    points_start = start;
    sharpness_start = points_start + segment_count * 8u;
    for (segment = 0u; segment < segment_count; ++segment) {
        const uint32_t points = points_start + segment * 8u;
        const uint32_t sharpness = sharpness_start + segment * 4u;
        const double control_x = (double)(int16_t)read_le16(bytes + points);
        const double control_y = (double)(int16_t)read_le16(bytes + points + 2u);
        const double target_x = (double)(int16_t)read_le16(bytes + points + 4u);
        const double target_y = (double)(int16_t)read_le16(bytes + points + 6u);
        /* GPI short orders use signed 16.16 FIXED values. */
        const double weight = (double)(int32_t)read_le32(bytes + sharpness) / 65536.0;
        if (weight < 0.0)
            return 0;
        if (!emit_sharp_fillet(control_x, control_y, target_x, target_y, weight, ascent, current_x, current_y,
                               sink))
            return 0;
    }
    return 1;
}

/* Ordinary GPI fillets touch the midpoints of intermediate construction lines. */
static int emit_fillet(const unsigned char *bytes, uint32_t start, uint32_t end, int32_t ascent, int given,
                       double *current_x, double *current_y, int *has_current, Os2OutlineSink *sink)
{
    uint32_t pos = start;
    if (end - start < (given ? 8u : 4u) || ((end - start) & 3u) != 0u)
        return 0;
    if (given) {
        if (end - pos < 4u || !fe_os2_outline_close(sink))
            return 0;
        *current_x = (double)(int16_t)read_le16(bytes + pos);
        *current_y = (double)(int16_t)read_le16(bytes + pos + 2u);
        pos += 4u;
        *has_current = 1;
    } else if (!*has_current) {
        return 0;
    }
    if (pos == end)
        return 1;
    if (sink->contour_points == 0u && !fe_os2_outline_point(sink, *current_x, ascent - *current_y))
        return 0;
    while (pos < end) {
        double cx = (double)(int16_t)read_le16(bytes + pos);
        double cy = (double)(int16_t)read_le16(bytes + pos + 2u);
        double x = cx, y = cy;
        if (end - pos == 8u) {
            x = (double)(int16_t)read_le16(bytes + pos + 4u);
            y = (double)(int16_t)read_le16(bytes + pos + 6u);
        } else if (end - pos > 8u) {
            x = (cx + (double)(int16_t)read_le16(bytes + pos + 4u)) * 0.5;
            y = (cy + (double)(int16_t)read_le16(bytes + pos + 6u)) * 0.5;
        }
        if (end - pos == 4u) {
            if (!fe_os2_outline_point(sink, x, ascent - y))
                return 0;
        } else if (!fe_os2_outline_cubic(sink, (*current_x + 2.0 * cx) / 3.0,
                                          ascent - (*current_y + 2.0 * cy) / 3.0, (x + 2.0 * cx) / 3.0,
                                          ascent - (y + 2.0 * cy) / 3.0, x, ascent - y)) {
            return 0;
        }
        *current_x = x;
        *current_y = y;
        if (end - pos == 8u)
            break;
        pos += 4u;
    }
    return 1;
}

static FontEngineStatus parse_outline(const unsigned char *bytes, uint32_t byte_count, int32_t ascent,
                                         Os2OutlineSink *sink)
{
    uint32_t position = 0u, command_count = 0u;
    double current_x = 0.0, current_y = 0.0;
    Os2ArcParameters arc = {1.0, 1.0, 0.0, 0.0};
    double pending_x = 0.0, pending_y = 0.0, pending_weight = 0.0;
    int has_current_point = 1;
    int pending_fillet = 0;
    while (position < byte_count) {
        const unsigned char command = bytes[position++];
        uint32_t payload_length, payload_start, payload_end;
        if (++command_count > OS2_OUTLINE_MAX_GLYPH_COMMANDS)
            return FONT_ENGINE_INVALID_FONT;
        if (command == 0xFFu) {
            if (pending_fillet)
                return FONT_ENGINE_INVALID_FONT;
            if (!fe_os2_outline_close(sink))
                return FONT_ENGINE_INVALID_FONT;
            break;
        }
        if (command == 0x00u)
            continue;
        if (command == 0xFEu || byte_count - position < 1u)
            return FONT_ENGINE_INVALID_FONT;
        payload_length = bytes[position++];
        payload_start = position;
        payload_end = payload_start + payload_length;
        if (payload_end > byte_count)
            return FONT_ENGINE_INVALID_FONT;
        position = payload_end;
        if (command == 0x01u) /* GCOMT contains arbitrary comment bytes. */
            continue;
        /* IBM Courier also contains short A4 orders followed by the endpoint
         * in the next 81 order. Keep the two orders together. */
        if (pending_fillet) {
            uint32_t point_start;
            double target_x, target_y;
            if (command != 0x81u || payload_length < 4u || (payload_length & 3u) != 0u)
                return FONT_ENGINE_INVALID_FONT;
            target_x = (double)(int16_t)read_le16(bytes + payload_start);
            target_y = (double)(int16_t)read_le16(bytes + payload_start + 2u);
            if (!emit_sharp_fillet(pending_x, pending_y, target_x, target_y, pending_weight, ascent,
                                   &current_x, &current_y, sink))
                return FONT_ENGINE_INVALID_FONT;
            pending_fillet = 0;
            point_start = payload_start + 4u;
            if (point_start < payload_end) {
                if (!emit_point_list(bytes, point_start, payload_end, ascent, sink))
                    return FONT_ENGINE_INVALID_FONT;
                current_x = (double)(int16_t)read_le16(bytes + payload_end - 4u);
                current_y = (double)(int16_t)read_le16(bytes + payload_end - 2u);
            }
            has_current_point = 1;
            continue;
        }
        if (command == 0xC1u || command == 0xC5u || command == 0xE4u || command == 0xE5u) {
            if (!fe_os2_outline_close(sink))
                return FONT_ENGINE_INVALID_FONT;
            has_current_point = 0;
        }
        if (command == 0x22u) {
            if (payload_length != 8u)
                return FONT_ENGINE_INVALID_FONT;
            arc.p = (double)(int16_t)read_le16(bytes + payload_start);
            arc.q = (double)(int16_t)read_le16(bytes + payload_start + 2u);
            arc.r = (double)(int16_t)read_le16(bytes + payload_start + 4u);
            arc.s = (double)(int16_t)read_le16(bytes + payload_start + 6u);
        } else if (command == 0x87u || command == 0xc7u || command == 0xa3u || command == 0xe3u) {
            if (!fe_os2_outline_arc(bytes, payload_start, payload_end, ascent,
                                     command == 0xc7u || command == 0xe3u,
                                     command == 0x87u || command == 0xc7u, &arc, &current_x, &current_y,
                                     &has_current_point, sink))
                return FONT_ENGINE_INVALID_FONT;
        } else if (command == 0x80u || command == 0xC0u) {
            if (!emit_box(bytes, payload_start, payload_end, ascent, command == 0xC0u, &current_x, &current_y,
                          &has_current_point, sink))
                return FONT_ENGINE_INVALID_FONT;
        } else if (command == 0x85u || command == 0xC5u) {
            if (!emit_fillet(bytes, payload_start, payload_end, ascent, command == 0xC5u, &current_x,
                             &current_y, &has_current_point, sink))
                return FONT_ENGINE_INVALID_FONT;
        } else if (command == 0xA5u || command == 0xE5u) {
            if (!emit_cubics(bytes, payload_start, payload_end, ascent, command == 0xE5u, &current_x,
                             &current_y, &has_current_point, sink))
                return FONT_ENGINE_INVALID_FONT;
        } else if (command == 0xA1u || command == 0xE1u) {
            if (!emit_relative_lines(bytes, payload_start, payload_end, ascent, command == 0xE1u, &current_x,
                                     &current_y, &has_current_point, sink))
                return FONT_ENGINE_INVALID_FONT;
        } else if (command == 0xC1u || command == 0x81u) {
            if (command == 0x81u && payload_length != 0u && sink->contour_points == 0u &&
                (!has_current_point || !fe_os2_outline_point(sink, current_x, (double)ascent - current_y)))
                return FONT_ENGINE_INVALID_FONT;
            if (!emit_point_list(bytes, payload_start, payload_end, ascent, sink))
                return FONT_ENGINE_INVALID_FONT;
            if (payload_end > payload_start) {
                current_x = (double)(int16_t)read_le16(bytes + payload_end - 4u);
                current_y = (double)(int16_t)read_le16(bytes + payload_end - 2u);
                has_current_point = 1;
            }
        } else if (command == 0xE4u || command == 0xA4u) {
            uint32_t curve_start = payload_start;
            if (command == 0xE4u) {
                if (payload_length < 4u)
                    return FONT_ENGINE_INVALID_FONT;
                current_x = (double)(int16_t)read_le16(bytes + payload_start);
                current_y = (double)(int16_t)read_le16(bytes + payload_start + 2u);
                if (!fe_os2_outline_point(sink, current_x, (double)ascent - current_y))
                    return FONT_ENGINE_INVALID_FONT;
                has_current_point = 1;
                curve_start += 4u;
            } else {
                if (!has_current_point || sink->contour_points == 0u)
                    return FONT_ENGINE_INVALID_FONT;
            }
            if (command == 0xA4u && payload_length == 8u) {
                if (!has_current_point || sink->contour_points == 0u)
                    return FONT_ENGINE_INVALID_FONT;
                pending_x = (double)(int16_t)read_le16(bytes + curve_start);
                pending_y = (double)(int16_t)read_le16(bytes + curve_start + 2u);
                pending_weight = (double)(int32_t)read_le32(bytes + curve_start + 4u) / 65536.0;
                /* The split IBM order contains a negative sentinel instead of
                 * a valid sharpness; use a quadratic for that legacy form. */
                if (pending_weight < 0.0)
                    pending_weight = 1.0;
                pending_fillet = 1;
            } else if (!emit_sharp_fillet_list(bytes, curve_start, payload_end, ascent, &current_x,
                                               &current_y, sink)) {
                return FONT_ENGINE_INVALID_FONT;
            }
        } else {
            return FONT_ENGINE_UNSUPPORTED;
        }
    }
    if (!fe_os2_outline_close(sink))
        return FONT_ENGINE_INVALID_FONT;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_os2_decode_outline(const unsigned char *bytes, uint32_t byte_count,
                                                       int32_t ascent, FontEngineOutlineCommand *commands,
                                                       uint32_t capacity, uint32_t *out_required)
{
    Os2OutlineSink sink;
    FontEngineStatus status;
    if (out_required == 0 || (byte_count != 0u && bytes == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    memset(&sink, 0, sizeof(sink));
    status = parse_outline(bytes, byte_count, ascent, &sink);
    if (status != FONT_ENGINE_OK)
        return status;
    *out_required = sink.count;
    if (commands == 0 || capacity < sink.count)
        return sink.count == 0u ? FONT_ENGINE_OK : FONT_ENGINE_BUFFER_TOO_SMALL;
    memset(&sink, 0, sizeof(sink));
    sink.commands = commands;
    sink.capacity = capacity;
    status = parse_outline(bytes, byte_count, ascent, &sink);
    if (status != FONT_ENGINE_OK)
        return status;
    *out_required = sink.count;
    return FONT_ENGINE_OK;
}
