#include "fontengine/reader/SfntTrueTypeCommands.h"

#include <string.h>

#define FE_SFNT_OUTLINE_MAX_COMMANDS 131072u

static FontEngineStatus append_command(FontEngineOutlineCommand *commands, uint32_t capacity,
                                          uint32_t *count, FontEngineOutlineOpcode opcode, double x1,
                                          double y1, double x2, double y2)
{
    FontEngineOutlineCommand *command;
    if (*count >= FE_SFNT_OUTLINE_MAX_COMMANDS)
        return FONT_ENGINE_INVALID_FONT;
    if (commands != 0 && *count < capacity) {
        command = &commands[*count];
        memset(command, 0, sizeof(*command));
        command->opcode = opcode;
        command->x1 = x1;
        command->y1 = y1;
        command->x2 = x2;
        command->y2 = y2;
    }
    ++*count;
    return FONT_ENGINE_OK;
}

static double midpoint_coordinate(double a, double b)
{
    return (a + b) / 2.0;
}

void fe_sfnt_truetype_normalize_origin(const SfntOutlinePointList *points,
                                         FontEngineOutlineCommand *commands, uint32_t capacity,
                                         uint32_t command_count)
{
    uint32_t index;
    if (points == 0 || commands == 0 || points->phantom_points[0][0] == 0.0)
        return;
    for (index = 0u; index < command_count && index < capacity; ++index)
        fe_sfnt_outline_transform_command(&commands[index], 1.0, 0.0, 0.0, 1.0,
                                           -points->phantom_points[0][0], 0.0, 1);
}

FontEngineStatus fe_sfnt_truetype_emit_points(const SfntOutlinePointList *points,
                                                  const uint16_t *contour_ends, uint32_t contour_count,
                                                  FontEngineOutlineCommand *commands, uint32_t capacity,
                                                  uint32_t *out_count)
{
    uint32_t first_point = 0u;
    uint32_t contour_index;
    uint32_t command_count;
    FontEngineStatus status;
    if (points == 0 || out_count == 0 || (contour_ends == 0 && contour_count != 0u) ||
        (commands == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    command_count = *out_count;
    for (contour_index = 0u; contour_index < contour_count; ++contour_index) {
        uint32_t end_point = (uint32_t)contour_ends[contour_index];
        uint32_t point_index;
        uint32_t contour_points;
        uint32_t last_point;
        double start_x, start_y;
        if (end_point < first_point || end_point >= points->count)
            return FONT_ENGINE_INVALID_FONT;
        last_point = end_point;
        if (points->points[first_point].on_curve) {
            start_x = points->points[first_point].x;
            start_y = points->points[first_point].y;
        } else if (points->points[last_point].on_curve) {
            start_x = points->points[last_point].x;
            start_y = points->points[last_point].y;
        } else {
            start_x = midpoint_coordinate(points->points[first_point].x, points->points[last_point].x);
            start_y = midpoint_coordinate(points->points[first_point].y, points->points[last_point].y);
        }
        status = append_command(commands, capacity, &command_count, FONT_ENGINE_OUTLINE_MOVE, start_x,
                                start_y, 0.0, 0.0);
        if (status != FONT_ENGINE_OK)
            return status;
        contour_points = last_point - first_point + 1u;
        point_index = 0u;
        while (point_index < contour_points) {
            uint32_t current_index = first_point + point_index;
            uint32_t next_index = current_index == last_point ? first_point : current_index + 1u;
            SfntOutlinePoint current = points->points[current_index];
            if (current.on_curve) {
                if (!(current.x == start_x && current.y == start_y && point_index == 0u)) {
                    status = append_command(commands, capacity, &command_count, FONT_ENGINE_OUTLINE_LINE,
                                            current.x, current.y, 0.0, 0.0);
                    if (status != FONT_ENGINE_OK)
                        return status;
                }
                ++point_index;
            } else {
                SfntOutlinePoint next = points->points[next_index];
                double end_x, end_y;
                if (next.on_curve) {
                    end_x = next.x;
                    end_y = next.y;
                    if (next_index == first_point)
                        point_index = contour_points;
                    else
                        point_index += 2u;
                } else {
                    end_x = midpoint_coordinate(current.x, next.x);
                    end_y = midpoint_coordinate(current.y, next.y);
                    ++point_index;
                }
                status = append_command(commands, capacity, &command_count, FONT_ENGINE_OUTLINE_QUADRATIC,
                                        current.x, current.y, end_x, end_y);
                if (status != FONT_ENGINE_OK)
                    return status;
            }
        }
        status = append_command(commands, capacity, &command_count, FONT_ENGINE_OUTLINE_CLOSE, 0.0, 0.0,
                                0.0, 0.0);
        if (status != FONT_ENGINE_OK)
            return status;
        first_point = end_point + 1u;
    }
    if (first_point != points->count)
        return FONT_ENGINE_INVALID_FONT;
    *out_count = command_count;
    return commands == 0 || capacity < command_count ? FONT_ENGINE_BUFFER_TOO_SMALL : FONT_ENGINE_OK;
}
