#include "fontengine/reader/ShpOutlineInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SHP_RECURSION_LIMIT 16u

static uint32_t find_glyph(const FontEngineShpView *view, uint16_t code)
{
    uint32_t low = 0u, high = view->glyph_index_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (view->glyph_indexes[middle].code <= code)
            low = middle + 1u;
        else
            high = middle;
    }
    if (low == 0u || view->glyph_indexes[low - 1u].code != code)
        return 0xffffffffu;
    return view->glyph_indexes[low - 1u].glyph_index;
}

static int skip_instruction(const uint16_t *instructions, uint32_t count, uint32_t *index, int bigfont)
{
    uint16_t code;
    uint32_t operands = 0u;
    if (instructions == 0 || index == 0 || *index >= count)
        return 0;
    code = instructions[(*index)++];
    if (code >= 0x10u)
        return 1;
    switch (code) {
    case 1u:
    case 2u:
    case 5u:
    case 6u:
    case 14u:
        return 1;
    case 3u:
    case 4u:
        operands = 1u;
        break;
    case 7u:
        operands = bigfont && *index + 5u < count && instructions[*index] == 0u ? 6u : 1u;
        break;
    case 8u:
    case 10u:
        operands = 2u;
        break;
    case 11u:
        operands = 5u;
        break;
    case 12u:
        operands = 3u;
        break;
    case 9u:
        while (*index + 1u < count) {
            uint16_t dx = instructions[(*index)++];
            uint16_t dy = instructions[(*index)++];
            if (dx == 0u && dy == 0u)
                return 1;
        }
        return 0;
    case 13u:
        while (*index + 1u < count) {
            uint16_t dx = instructions[(*index)++];
            uint16_t dy = instructions[(*index)++];
            if (dx == 0u && dy == 0u)
                return 1;
            if (*index >= count)
                return 0;
            ++*index;
        }
        return 0;
    default:
        return 0;
    }
    if (operands > count - *index)
        return 0;
    *index += operands;
    return 1;
}

static int draw_shape(const FontEngineShpView *view, uint32_t glyph_index, ShpVector *vector,
                      ShpState *state, uint16_t *active, uint32_t depth, int vertical)
{
    const ShpGlyph *glyph;
    uint32_t i;
    if (depth > SHP_RECURSION_LIMIT || glyph_index >= view->glyph_count)
        return 0;
    glyph = &view->glyphs[glyph_index];
    for (i = 0u; i < depth; ++i)
        if (active[i] == glyph->code)
            return 0;
    active[depth] = glyph->code;
    for (i = 0u; i < glyph->instruction_count;) {
        uint16_t code = glyph->instructions[i++];
        if (code == 0u)
            break;
        if (code >= 0x10u) {
            uint32_t direction = code & 0x0fu;
            double length = (double)(code >> 4) * state->scale;
            state->position.x += fe_shp_direction_x(direction) * length;
            state->position.y += fe_shp_direction_y(direction) * length;
            if (!fe_shp_valid_point(state->position) ||
                !fe_shp_append_position(vector, state, state->pen_down))
                return 0;
            continue;
        }
        switch (code) {
        case 1u:
            state->pen_down = 1;
            if (!fe_shp_append_position(vector, state, 0))
                return 0;
            break;
        case 2u:
            state->pen_down = 0;
            if (!fe_shp_append_position(vector, state, 0))
                return 0;
            break;
        case 3u:
        case 4u:
            if (i >= glyph->instruction_count || glyph->instructions[i] == 0u)
                return 0;
            if (code == 3u)
                state->scale /= glyph->instructions[i++];
            else
                state->scale *= glyph->instructions[i++];
            if (state->scale != state->scale || state->scale < 1.0e-6 || state->scale > 1.0e6)
                return 0;
            break;
        case 5u:
            if (state->stack_count >= 4u)
                return 0;
            state->stack[state->stack_count++] = state->position;
            break;
        case 6u:
            if (state->stack_count == 0u)
                return 0;
            state->position = state->stack[--state->stack_count];
            if (!fe_shp_append_position(vector, state, state->pen_down))
                return 0;
            break;
        case 7u: {
            uint16_t child_code;
            uint32_t child_index;
            if ((view->flags & FONT_ENGINE_SHP_FLAG_BIGFONT) != 0u && i + 5u < glyph->instruction_count &&
                glyph->instructions[i] == 0u) {
                ShpState child_state;
                ShpPoint origin;
                double x_scale, y_scale;
                ++i;
                child_code = glyph->instructions[i++];
                origin.x = state->position.x + (double)(int8_t)glyph->instructions[i++] * state->scale;
                origin.y = state->position.y + (double)(int8_t)glyph->instructions[i++] * state->scale;
                x_scale = state->scale * glyph->instructions[i++] / 16.0;
                y_scale = state->scale * glyph->instructions[i++] / 16.0;
                child_index = find_glyph(view, child_code);
                if (child_index != 0xffffffffu) {
                    if (x_scale <= 0.0 || y_scale <= 0.0 || x_scale > 1.0e6 || y_scale > 1.0e6)
                        return 0;
                    memset(&child_state, 0, sizeof(child_state));
                    child_state.scale = 1.0;
                    child_state.pen_down = state->pen_down;
                    child_state.xx = state->xx * x_scale;
                    child_state.yy = state->yy * y_scale;
                    child_state.tx = state->xx * origin.x + state->tx;
                    child_state.ty = state->yy * origin.y + state->ty;
                    if (!draw_shape(view, child_index, vector, &child_state, active, depth + 1u, vertical))
                        return 0;
                    state->pen_down = child_state.pen_down;
                    state->position.x = origin.x + child_state.position.x * x_scale;
                    state->position.y = origin.y + child_state.position.y * y_scale;
                }
            } else {
                if (i >= glyph->instruction_count)
                    return 0;
                child_code = glyph->instructions[i++];
                child_index = find_glyph(view, child_code);
                if (child_index == 0xffffffffu) {
                    if ((view->flags & FONT_ENGINE_SHP_FLAG_BIGFONT) == 0u)
                        return 0;
                } else if (!draw_shape(view, child_index, vector, state, active, depth + 1u, vertical)) {
                    return 0;
                }
            }
            if (!fe_shp_valid_point(state->position))
                return 0;
            break;
        }
        case 8u: {
            ShpPoint point;
            if (i + 1u >= glyph->instruction_count)
                return 0;
            point.x = state->position.x + (double)(int8_t)glyph->instructions[i++] * state->scale;
            point.y = state->position.y + (double)(int8_t)glyph->instructions[i++] * state->scale;
            state->position = point;
            if (!fe_shp_valid_point(point) || !fe_shp_append_position(vector, state, state->pen_down))
                return 0;
            break;
        }
        case 9u:
            for (;;) {
                int8_t dx, dy;
                if (i + 1u >= glyph->instruction_count)
                    return 0;
                dx = (int8_t)glyph->instructions[i++];
                dy = (int8_t)glyph->instructions[i++];
                if (dx == 0 && dy == 0)
                    break;
                state->position.x += (double)dx * state->scale;
                state->position.y += (double)dy * state->scale;
                if (!fe_shp_valid_point(state->position) ||
                    !fe_shp_append_position(vector, state, state->pen_down))
                    return 0;
            }
            break;
        case 10u:
        case 11u: {
            double start_offset = 0.0, end_offset = 0.0;
            uint32_t radius;
            int packed;
            int direction;
            int start_octant, octants;
            double start_angle, sweep, scaled_radius;
            ShpPoint start, center;
            const double pi = 3.14159265358979323846;
            if (code == 10u) {
                if (i + 1u >= glyph->instruction_count)
                    return 0;
                radius = glyph->instructions[i++];
                packed = (int16_t)glyph->instructions[i++];
                packed = packed == -128 ? 0 : abs(packed);
            } else {
                if (i + 4u >= glyph->instruction_count)
                    return 0;
                start_offset = glyph->instructions[i++];
                end_offset = glyph->instructions[i++];
                radius = (uint32_t)glyph->instructions[i++] * 256u;
                radius += glyph->instructions[i++];
                packed = (int16_t)glyph->instructions[i++];
                packed = packed == -128 ? 0 : abs(packed);
            }
            direction = (int16_t)glyph->instructions[i - 1u] < 0 ? -1 : 1;
            start_octant = (packed >> 4) & 7;
            octants = packed & 15;
            start_angle =
                start_octant * pi / 4.0 + (code == 11u ? direction * start_offset * pi / 1024.0 : 0.0);
            if (code == 10u) {
                sweep = direction * (octants != 0 ? octants : 8) * pi / 4.0;
            } else {
                /* Include fractional offsets before deciding whether the arc crosses zero. */
                double span = direction * (octants - start_octant) * pi / 4.0 +
                              (end_offset - start_offset) * pi / 1024.0;
                if (span <= 0.0)
                    span += 2.0 * pi;
                sweep = direction * span;
            }
            start = state->position;
            scaled_radius = (double)radius * state->scale;
            center.x = start.x - scaled_radius * cos(start_angle);
            center.y = start.y - scaled_radius * sin(start_angle);
            if (scaled_radius <= 0.0 || !fe_shp_arc(vector, state, start, center, sweep))
                return 0;
            break;
        }
        case 12u: {
            int8_t dx, dy, bulge;
            if (i + 2u >= glyph->instruction_count)
                return 0;
            dx = (int8_t)glyph->instructions[i++];
            dy = (int8_t)glyph->instructions[i++];
            bulge = (int8_t)glyph->instructions[i++];
            if (!fe_shp_bulge_arc(vector, state, dx, dy, bulge))
                return 0;
            break;
        }
        case 13u:
            for (;;) {
                int8_t dx, dy, bulge;
                if (i + 1u >= glyph->instruction_count)
                    return 0;
                dx = (int8_t)glyph->instructions[i++];
                dy = (int8_t)glyph->instructions[i++];
                if (dx == 0 && dy == 0)
                    break;
                if (i >= glyph->instruction_count)
                    return 0;
                bulge = (int8_t)glyph->instructions[i++];
                if (!fe_shp_bulge_arc(vector, state, dx, dy, bulge))
                    return 0;
            }
            break;
        case 14u:
            if (view->modes != 2u)
                break;
            if (!vertical && !skip_instruction(glyph->instructions, glyph->instruction_count, &i,
                                               (view->flags & FONT_ENGINE_SHP_FLAG_BIGFONT) != 0u))
                return 0;
            break;
        default:
            return 0;
        }
    }
    return 1;
}

static FontEngineStatus shp_glyph_vector(const FontEngineShpView *view, uint32_t glyph_index,
                                            int vertical, FontEngineVectorCommand *commands,
                                            uint32_t capacity, uint32_t *out_count, double *out_advance,
                                            int vertical_advance)
{
    ShpVector vector;
    ShpState state;
    uint16_t active[SHP_RECURSION_LIMIT + 1u];
    FontEngineVectorCommand stroke;
    uint32_t required;
    double line_height;
    if (view == 0 || out_count == 0 || out_advance == 0 || (commands == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    *out_advance = 0.0;
    if (glyph_index >= view->glyph_count)
        return FONT_ENGINE_NOT_FOUND;
    memset(&vector, 0, sizeof(vector));
    memset(&state, 0, sizeof(state));
    state.scale = 1.0;
    state.xx = 1.0;
    state.yy = 1.0;
    state.pen_down = 1;
    if (!draw_shape(view, glyph_index, &vector, &state, active, 0u, vertical) || state.stack_count != 0u) {
        free(vector.items);
        return FONT_ENGINE_INVALID_FONT;
    }
    if (vertical_advance &&
        (view->modes != 2u || fabs(state.position.x) > 1.0e-7 || state.position.y > 0.0)) {
        free(vector.items);
        return FONT_ENGINE_UNSUPPORTED;
    }
    if (vector.count != 0u) {
        memset(&stroke, 0, sizeof(stroke));
        stroke.opcode = FONT_ENGINE_VECTOR_STROKE;
        line_height = (double)view->above + (double)view->below;
        stroke.stroke_width = line_height > 0.0 ? line_height / 16.0 : 1.0;
        stroke.line_cap = 0u;
        if (vector.count >= SHP_VECTOR_LIMIT) {
            free(vector.items);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        if (vector.count == vector.capacity) {
            FontEngineVectorCommand *replacement;
            uint32_t next = vector.capacity + 1u;
            replacement =
                (FontEngineVectorCommand *)realloc(vector.items, (size_t)next * sizeof(*replacement));
            if (replacement == 0) {
                free(vector.items);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
            vector.items = replacement;
            vector.capacity = next;
        }
        vector.items[vector.count++] = stroke;
    }
    required = vector.count;
    *out_count = required;
    *out_advance = vertical_advance ? -state.position.y
                   : state.position.x > 0.0
                       ? state.position.x
                       : (vector.right + 1.0 > (double)view->above * 0.35 ? vector.right + 1.0
                                                                          : (double)view->above * 0.35);
    if (capacity < required) {
        free(vector.items);
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    if (required != 0u)
        memcpy(commands, vector.items, (size_t)required * sizeof(*commands));
    free(vector.items);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shp_glyph_vector(const FontEngineShpView *view, uint32_t glyph_index,
                                                     FontEngineVectorCommand *commands, uint32_t capacity,
                                                     uint32_t *out_count, double *out_advance)
{
    return shp_glyph_vector(view, glyph_index, 0, commands, capacity, out_count, out_advance, 0);
}

FontEngineStatus font_engine_shp_glyph_vector_oriented(const FontEngineShpView *view,
                                                              uint32_t glyph_index, uint32_t vertical,
                                                              FontEngineVectorCommand *commands,
                                                              uint32_t capacity, uint32_t *out_count,
                                                              double *out_advance)
{
    if (vertical > 1u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    return shp_glyph_vector(view, glyph_index, (int)vertical, commands, capacity, out_count, out_advance, 0);
}

FontEngineStatus font_engine_shp_glyph_vector_vertical(const FontEngineShpView *view,
                                                              uint32_t glyph_index,
                                                              FontEngineVectorCommand *commands,
                                                              uint32_t capacity, uint32_t *out_count,
                                                              double *out_advance)
{
    return shp_glyph_vector(view, glyph_index, 1, commands, capacity, out_count, out_advance, 1);
}
