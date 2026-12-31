#include "fontengine/reader/ShpOutlineInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

int fe_shp_valid_point(ShpPoint point)
{
    return point.x == point.x && point.y == point.y && point.x >= -1000000.0 && point.x <= 1000000.0 &&
           point.y >= -1000000.0 && point.y <= 1000000.0;
}

static ShpPoint fe_shp_transformed(const ShpState *state, ShpPoint point)
{
    ShpPoint result;
    result.x = state->xx * point.x + state->tx;
    result.y = state->yy * point.y + state->ty;
    return result;
}

int fe_shp_append_command(ShpVector *vector, const ShpState *state, int opcode, ShpPoint point)
{
    FontEngineVectorCommand *replacement;
    FontEngineVectorCommand command;
    ShpPoint output = fe_shp_transformed(state, point);
    uint32_t capacity;
    if (!fe_shp_valid_point(output) || vector->count >= SHP_VECTOR_LIMIT)
        return 0;
    if (vector->count == vector->capacity) {
        capacity = vector->capacity == 0u ? 64u : vector->capacity * 2u;
        if (capacity > SHP_VECTOR_LIMIT)
            capacity = SHP_VECTOR_LIMIT;
        replacement =
            (FontEngineVectorCommand *)realloc(vector->items, (size_t)capacity * sizeof(*replacement));
        if (replacement == 0)
            return 0;
        vector->items = replacement;
        vector->capacity = capacity;
    }
    memset(&command, 0, sizeof(command));
    command.opcode = (FontEngineVectorCommandOpcode)opcode;
    command.x1 = output.x;
    command.y1 = output.y;
    vector->items[vector->count++] = command;
    if (!vector->has_bounds || output.x > vector->right)
        vector->right = output.x;
    vector->has_bounds = 1;
    return 1;
}

int fe_shp_append_position(ShpVector *vector, ShpState *state, int pen_down)
{
    int opcode = pen_down ? FONT_ENGINE_VECTOR_LINE : FONT_ENGINE_VECTOR_MOVE;
    if (!fe_shp_append_command(vector, state, opcode, state->position))
        return 0;
    return 1;
}

double fe_shp_direction_x(uint32_t direction)
{
    switch (direction & 15u) {
    case 0u:
    case 1u:
    case 2u:
        return 1.0;
    case 3u:
        return 0.4142135623730951;
    case 4u:
        return 0.0;
    case 5u:
        return -0.4142135623730951;
    case 6u:
    case 7u:
    case 8u:
    case 9u:
    case 10u:
        return -1.0;
    case 11u:
        return -0.4142135623730951;
    case 12u:
        return 0.0;
    case 13u:
        return 0.4142135623730951;
    case 14u:
    case 15u:
        return 1.0;
    }
    return 0.0;
}

double fe_shp_direction_y(uint32_t direction)
{
    switch (direction & 15u) {
    case 0u:
    case 8u:
        return 0.0;
    case 1u:
        return 0.4142135623730951;
    case 2u:
    case 3u:
    case 4u:
    case 5u:
    case 6u:
        return 1.0;
    case 7u:
        return 0.4142135623730951;
    case 9u:
        return -0.4142135623730951;
    case 10u:
    case 11u:
    case 12u:
    case 13u:
    case 14u:
        return -1.0;
    case 15u:
        return -0.4142135623730951;
    }
    return 0.0;
}

int fe_shp_arc(ShpVector *vector, ShpState *state, ShpPoint start, ShpPoint center, double sweep)
{
    const double pi = 3.14159265358979323846;
    double dx = start.x - center.x, dy = start.y - center.y;
    double radius = sqrt(dx * dx + dy * dy);
    double angle;
    double requested_steps;
    uint32_t steps, index;
    if (!fe_shp_valid_point(start) || !fe_shp_valid_point(center) || sweep != sweep ||
        sweep < -2.0 * pi - 1.0e-6 || sweep > 2.0 * pi + 1.0e-6 || radius <= 0.0 || radius > 1000000.0)
        return 0;
    angle = atan2(dy, dx);
    requested_steps = ceil(fabs(sweep) * radius / 1.5);
    if (requested_steps < 1.0)
        steps = 1u;
    else if (requested_steps > 128.0)
        steps = 128u;
    else
        steps = (uint32_t)requested_steps;
    for (index = 1u; index <= steps; ++index) {
        ShpPoint point;
        double theta = angle + sweep * (double)index / (double)steps;
        point.x = center.x + radius * cos(theta);
        point.y = center.y + radius * sin(theta);
        if (!fe_shp_valid_point(point))
            return 0;
        state->position = point;
        if (!fe_shp_append_position(vector, state, state->pen_down))
            return 0;
    }
    return 1;
}

int fe_shp_bulge_arc(ShpVector *vector, ShpState *state, int8_t dx, int8_t dy, int8_t bulge)
{
    ShpPoint start = state->position, end, center, midpoint, normal;
    double chord, ratio, sweep;
    if (bulge == -128)
        return 0;
    end.x = start.x + (double)dx * state->scale;
    end.y = start.y + (double)dy * state->scale;
    if (!fe_shp_valid_point(end))
        return 0;
    if (bulge == 0) {
        state->position = end;
        return fe_shp_append_position(vector, state, state->pen_down);
    }
    chord = sqrt((end.x - start.x) * (end.x - start.x) + (end.y - start.y) * (end.y - start.y));
    if (chord <= 0.0)
        return 0;
    ratio = (double)bulge / 127.0;
    sweep = 4.0 * atan(ratio);
    midpoint.x = (start.x + end.x) * 0.5;
    midpoint.y = (start.y + end.y) * 0.5;
    normal.x = -(end.y - start.y) / chord;
    normal.y = (end.x - start.x) / chord;
    center.x = midpoint.x + normal.x * (chord * (1.0 - ratio * ratio) / (4.0 * ratio));
    center.y = midpoint.y + normal.y * (chord * (1.0 - ratio * ratio) / (4.0 * ratio));
    if (!fe_shp_arc(vector, state, start, center, sweep))
        return 0;
    state->position = end;
    return 1;
}
