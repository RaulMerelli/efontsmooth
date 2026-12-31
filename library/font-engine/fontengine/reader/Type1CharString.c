#include "fontengine/reader/Type1FontInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TYPE1_STACK_LIMIT 48u
#define TYPE1_RESULT_LIMIT 256u
#define TYPE1_SUBR_DEPTH 16u
#define TYPE1_COMMAND_LIMIT 65536u
#define TYPE1_COORD_LIMIT 10000000.0

enum {
    TYPE1_EXEC_ACTIVE = 0,
    TYPE1_EXEC_RETURNED = 1,
    TYPE1_EXEC_FINISHED = 2
};

typedef struct Type1State {
    const Type1Blend *blend;
    double x;
    double y;
    double advance;
    double advance_y;
    double stack[TYPE1_STACK_LIMIT];
    uint32_t stack_count;
    double results[TYPE1_RESULT_LIMIT];
    uint32_t result_count;
    uint32_t last_opcode;
    uint32_t last_escape;
    int width_set;
    int flex_active;
    uint32_t flex_count;
    double flex_start_x, flex_start_y;
    double flex_x[7];
    double flex_y[7];
    double counter_values[CFF_HINT_LIMIT * 3u + 2u];
    uint32_t counter_count;
} Type1State;

static int pop_value(Type1State *state, double *out_value)
{
    if (state->stack_count == 0u)
        return 0;
    *out_value = state->stack[--state->stack_count];
    return 1;
}

static int push_value(Type1State *state, double value)
{
    if (state->stack_count >= TYPE1_STACK_LIMIT || value != value || fabs(value) > TYPE1_COORD_LIMIT)
        return 0;
    state->stack[state->stack_count++] = value;
    return 1;
}

int fe_type1_append_command(Type1Glyph *glyph, FontEngineOutlineOpcode opcode,
                          double x1, double y1, double x2, double y2, double x3, double y3)
{
    FontEngineOutlineCommand *replacement;
    uint32_t capacity;
    FontEngineOutlineCommand *command;

    if (glyph->command_count >= TYPE1_COMMAND_LIMIT)
        return 0;
    if (glyph->command_count == glyph->command_capacity) {
        capacity = glyph->command_capacity == 0u ? 32u : glyph->command_capacity * 2u;
        if (capacity > TYPE1_COMMAND_LIMIT)
            capacity = TYPE1_COMMAND_LIMIT;
        replacement = (FontEngineOutlineCommand *)realloc(glyph->commands,
                                                              capacity * sizeof(*replacement));
        if (replacement == 0)
            return 0;
        glyph->commands = replacement;
        glyph->command_capacity = capacity;
    }
    command = &glyph->commands[glyph->command_count++];
    memset(command, 0, sizeof(*command));
    command->opcode = opcode;
    command->x1 = x1;
    command->y1 = y1;
    command->x2 = x2;
    command->y2 = y2;
    command->x3 = x3;
    command->y3 = y3;
    return 1;
}

static int append_move(Type1State *state, Type1Glyph *glyph, double dx, double dy)
{
    state->x += dx;
    state->y += dy;
    if (state->flex_active)
        return fabs(state->x) <= TYPE1_COORD_LIMIT && fabs(state->y) <= TYPE1_COORD_LIMIT;
    return fabs(state->x) <= TYPE1_COORD_LIMIT && fabs(state->y) <= TYPE1_COORD_LIMIT &&
           fe_type1_append_command(glyph, FONT_ENGINE_OUTLINE_MOVE, state->x, state->y, 0, 0, 0, 0);
}

static int finish_flex(Type1State *state, Type1Glyph *glyph, const double *arguments)
{
    unsigned int index;
    if (!state->flex_active || state->flex_count != 7u || state->result_count + 2u > TYPE1_RESULT_LIMIT)
        return 0;
    if (!fe_type1_flex_event(glyph, state->flex_start_x, state->flex_start_y, arguments[0]))
        return 0;
    for (index = 1u; index < 7u; index += 3u) {
        if (!fe_type1_append_command(glyph, FONT_ENGINE_OUTLINE_CUBIC,
                                      state->flex_x[index], state->flex_y[index],
                                      state->flex_x[index + 1u], state->flex_y[index + 1u],
                                      state->flex_x[index + 2u], state->flex_y[index + 2u]))
            return 0;
    }
    state->x = state->flex_x[6];
    state->y = state->flex_y[6];
    state->flex_active = 0;
    state->flex_count = 0u;
    /* Two pop operators transfer x and then y to setcurrentpoint. */
    state->results[state->result_count++] = arguments[2];
    state->results[state->result_count++] = arguments[1];
    return 1;
}

static int append_line(Type1State *state, Type1Glyph *glyph, double dx, double dy)
{
    state->x += dx;
    state->y += dy;
    return fabs(state->x) <= TYPE1_COORD_LIMIT && fabs(state->y) <= TYPE1_COORD_LIMIT &&
           fe_type1_append_command(glyph, FONT_ENGINE_OUTLINE_LINE, state->x, state->y, 0, 0, 0, 0);
}

static int append_curve(Type1State *state, Type1Glyph *glyph, const double v[6])
{
    double x1 = state->x + v[0];
    double y1 = state->y + v[1];
    double x2 = x1 + v[2];
    double y2 = y1 + v[3];
    double x3 = x2 + v[4];
    double y3 = y2 + v[5];

    if (fabs(x3) > TYPE1_COORD_LIMIT || fabs(y3) > TYPE1_COORD_LIMIT || fabs(x1) > TYPE1_COORD_LIMIT ||
        fabs(y1) > TYPE1_COORD_LIMIT || fabs(x2) > TYPE1_COORD_LIMIT || fabs(y2) > TYPE1_COORD_LIMIT)
        return 0;
    state->x = x3;
    state->y = y3;
    return fe_type1_append_command(glyph, FONT_ENGINE_OUTLINE_CUBIC, x1, y1, x2, y2, x3, y3);
}

static int execute(const unsigned char *bytes, uint32_t byte_count, const unsigned char **subr_bytes,
                   const uint32_t *subr_lengths, uint32_t subr_count, Type1State *state,
                   Type1Glyph *glyph, uint32_t depth, int *out_ended)
{
    uint32_t position = 0u;

    if (depth > TYPE1_SUBR_DEPTH)
        return 0;
    while (position < byte_count) {
        unsigned char code = bytes[position++];
        state->last_opcode = code;
        state->last_escape = 0xffffffffu;
        if (code >= 32u) {
            double value;
            if (code <= 246u) {
                value = (double)((int)code - 139);
            } else if (code <= 250u) {
                if (position >= byte_count)
                    return 0;
                value = (double)(((int)code - 247) * 256 + bytes[position++] + 108);
            } else if (code <= 254u) {
                if (position >= byte_count)
                    return 0;
                value = (double)(-(((int)code - 251) * 256 + bytes[position++] + 108));
            } else {
                uint32_t raw;
                int32_t signed_raw;
                if (byte_count - position < 4u)
                    return 0;
                raw = ((uint32_t)bytes[position] << 24) | ((uint32_t)bytes[position + 1u] << 16) |
                      ((uint32_t)bytes[position + 2u] << 8) | bytes[position + 3u];
                position += 4u;
                signed_raw = (int32_t)raw;
                /* Type 1 uses a signed integer here; Type 2 uses 16.16 fixed-point. */
                value = (double)signed_raw;
            }
            if (!push_value(state, value))
                return 0;
            continue;
        }
        if (code == 1u || code == 3u) {
            if (state->stack_count != 2u)
                return 0;
            if (!fe_type1_hint_event(glyph, glyph->command_count, 0, code == 3u,
                                      state->stack[0] + (code == 3u ? glyph->sidebearing_x : glyph->sidebearing_y),
                                      state->stack[1]))
                return 0;
            state->stack_count = 0u;
        } else if (code == 4u || code == 22u) {
            double dy;
            if (!pop_value(state, &dy) || state->stack_count != 0u ||
                !append_move(state, glyph, code == 22u ? dy : 0.0, code == 4u ? dy : 0.0))
                return 0;
        } else if (code == 5u) {
            double dx, dy;
            if (state->stack_count != 2u || !pop_value(state, &dy) || !pop_value(state, &dx) ||
                !append_line(state, glyph, dx, dy))
                return 0;
        } else if (code == 6u || code == 7u) {
            double distance;
            if (state->stack_count != 1u || !pop_value(state, &distance) ||
                !append_line(state, glyph, code == 6u ? distance : 0.0, code == 7u ? distance : 0.0))
                return 0;
        } else if (code == 8u) {
            double values[6];
            int index;
            if (state->stack_count != 6u)
                return 0;
            for (index = 5; index >= 0; --index)
                if (!pop_value(state, &values[index]))
                    return 0;
            if (!append_curve(state, glyph, values))
                return 0;
        } else if (code == 9u) {
            if (state->stack_count != 0u ||
                !fe_type1_append_command(glyph, FONT_ENGINE_OUTLINE_CLOSE, 0, 0, 0, 0, 0, 0))
                return 0;
        } else if (code == 10u) {
            double index_value;
            uint32_t index;
            int subroutine_end = TYPE1_EXEC_ACTIVE;
            if (!pop_value(state, &index_value) || index_value < 0.0 || index_value >= (double)subr_count ||
                index_value != floor(index_value))
                return 0;
            index = (uint32_t)index_value;
            if (subr_bytes[index] == 0 ||
                !execute(subr_bytes[index], subr_lengths[index], subr_bytes, subr_lengths, subr_count,
                         state, glyph, depth + 1u, &subroutine_end) ||
                subroutine_end == TYPE1_EXEC_ACTIVE)
                return 0;
            if (subroutine_end == TYPE1_EXEC_FINISHED) {
                *out_ended = TYPE1_EXEC_FINISHED;
                return 1;
            }
        } else if (code == 11u) {
            if (depth == 0u)
                return 0;
            *out_ended = TYPE1_EXEC_RETURNED;
            return 1;
        } else if (code == 13u) {
            double width, bearing;
            if (state->width_set || !pop_value(state, &width) || !pop_value(state, &bearing) ||
                state->stack_count != 0u)
                return 0;
            state->x = bearing;
            state->y = 0.0;
            glyph->sidebearing_x = bearing;
            glyph->sidebearing_y = 0.0;
            state->advance = width;
            state->width_set = 1;
        } else if (code == 14u) {
            if (state->stack_count != 0u || !state->width_set || state->flex_active)
                return 0;
            *out_ended = TYPE1_EXEC_FINISHED;
            return 1;
        } else if (code == 21u) {
            double dy, dx;
            if (!pop_value(state, &dy) || !pop_value(state, &dx) || state->stack_count != 0u ||
                !append_move(state, glyph, dx, dy))
                return 0;
        } else if (code == 30u || code == 31u) {
            double values[4];
            double x1, y1, x2, y2, x3, y3;
            int index;
            if (state->stack_count != 4u)
                return 0;
            for (index = 3; index >= 0; --index)
                if (!pop_value(state, &values[index]))
                    return 0;
            if (code == 31u) {
                x1 = state->x + values[0];
                y1 = state->y;
                x2 = x1 + values[1];
                y2 = y1 + values[2];
                x3 = x2;
                y3 = y2 + values[3];
            } else {
                x1 = state->x;
                y1 = state->y + values[0];
                x2 = x1 + values[1];
                y2 = y1 + values[2];
                x3 = x2 + values[3];
                y3 = y2;
            }
            if (fabs(x1) > TYPE1_COORD_LIMIT || fabs(y1) > TYPE1_COORD_LIMIT ||
                fabs(x2) > TYPE1_COORD_LIMIT || fabs(y2) > TYPE1_COORD_LIMIT ||
                fabs(x3) > TYPE1_COORD_LIMIT || fabs(y3) > TYPE1_COORD_LIMIT)
                return 0;
            state->x = x3;
            state->y = y3;
            if (!fe_type1_append_command(glyph, FONT_ENGINE_OUTLINE_CUBIC, x1, y1, x2, y2, x3, y3))
                return 0;
        } else if (code == 12u) {
            unsigned char escape;
            state->last_escape = 0u;
            if (position >= byte_count)
                return 0;
            escape = bytes[position++];
            state->last_escape = escape;
            if (escape == 0u || escape == 1u || escape == 2u) {
                uint32_t i;
                if (state->stack_count != (escape == 0u ? 0u : 6u))
                    return 0;
                if (escape != 0u)
                    for (i = 0u; i < 6u; i += 2u) {
                        if (!fe_type1_hint_event(glyph, glyph->command_count, 0, escape == 1u,
                                state->stack[i] + (escape == 1u ? glyph->sidebearing_x : glyph->sidebearing_y),
                                state->stack[i + 1u])) return 0;
                    }
                if (escape != 0u && !fe_type1_stem3_counters(glyph, escape == 1u, state->stack))
                    return 0;
                state->stack_count = 0u;
            } else if (escape == 12u) {
                double denominator, numerator;
                if (!pop_value(state, &denominator) || !pop_value(state, &numerator) || denominator == 0.0 ||
                    !push_value(state, numerator / denominator))
                    return 0;
            } else if (escape == 6u) {
                double accent, base, dy, dx, side_bearing;
                if (!pop_value(state, &accent) || !pop_value(state, &base) || !pop_value(state, &dy) ||
                    !pop_value(state, &dx) || !pop_value(state, &side_bearing) || state->stack_count != 0u ||
                    state->flex_active ||
                    accent < 0.0 || accent > 255.0 || accent != floor(accent) ||
                    base < 0.0 || base > 255.0 || base != floor(base))
                    return 0;
                glyph->seac_asb = side_bearing;
                glyph->seac_adx = dx;
                glyph->seac_ady = dy;
                glyph->seac_base_code = (uint32_t)base;
                glyph->seac_accent_code = (uint32_t)accent;
                glyph->seac_pending = 1u;
                *out_ended = TYPE1_EXEC_FINISHED;
                return 1;
            } else if (escape == 16u) {
                double subr_value, count_value, arguments[48];
                uint32_t count, index;
                int signed_index;
                if (!pop_value(state, &subr_value) || !pop_value(state, &count_value) || count_value < 0.0 ||
                    count_value > 48.0 || subr_value < 0.0 || subr_value > 65535.0 ||
                    subr_value != floor(subr_value) || count_value != floor(count_value))
                    return 0;
                count = (uint32_t)count_value;
                if (state->stack_count < count)
                    return 0;
                for (index = count; index > 0u; --index)
                    if (!pop_value(state, &arguments[index - 1u]))
                        return 0;
                signed_index = (int)subr_value;
                if (signed_index == 0) {
                    if (count != 3u || !finish_flex(state, glyph, arguments))
                        return 0;
                } else if (signed_index == 1) {
                    if (count != 0u || state->flex_active)
                        return 0;
                    state->flex_active = 1;
                    state->flex_count = 0u;
                    state->flex_start_x = state->x;
                    state->flex_start_y = state->y;
                } else if (signed_index == 2) {
                    if (count != 0u || !state->flex_active || state->flex_count >= 7u)
                        return 0;
                    state->flex_x[state->flex_count] = state->x;
                    state->flex_y[state->flex_count++] = state->y;
                } else if (signed_index == 3 && count == 1u) {
                    if (state->result_count >= TYPE1_RESULT_LIMIT ||
                        !fe_type1_hint_event(glyph, glyph->command_count, 1, 0, 0.0, 0.0))
                        return 0;
                    state->results[state->result_count++] = arguments[0];
                } else if (signed_index == 12 || signed_index == 13) {
                    if (count > 22u || count > sizeof(state->counter_values) / sizeof(state->counter_values[0])
                                              - state->counter_count)
                        return 0;
                    memmove(state->counter_values + count, state->counter_values,
                            state->counter_count * sizeof(double));
                    memcpy(state->counter_values, arguments, count * sizeof(double));
                    state->counter_count += count;
                    if (signed_index == 13) {
                        if (!fe_type1_read_counters(glyph, state->counter_values, state->counter_count))
                            return 0;
                        state->counter_count = 0u;
                    }
                } else if (signed_index >= 14 && signed_index <= 18) {
                    if (!fe_type1_blend_results(state->blend, (uint32_t)signed_index, arguments, count,
                                                state->results, &state->result_count))
                        return 0;
                } else
                    return 0;
            } else if (escape == 17u) {
                if (state->result_count == 0u || !push_value(state, state->results[--state->result_count]))
                    return 0;
            } else if (escape == 7u) {
                double wy, wx, sy, sx;
                if (state->width_set || !pop_value(state, &wy) || !pop_value(state, &wx) ||
                    !pop_value(state, &sy) || !pop_value(state, &sx) || state->stack_count != 0u)
                    return 0;
                state->x = sx;
                state->y = sy;
                glyph->sidebearing_x = sx;
                glyph->sidebearing_y = sy;
                state->advance = wx;
                state->advance_y = wy;
                state->width_set = 1;
            } else if (escape == 33u) {
                double y, x;
                if (!pop_value(state, &y) || !pop_value(state, &x) || state->stack_count != 0u)
                    return 0;
                state->x = x;
                state->y = y;
            } else {
                return 0;
            }
        } else {
            return 0;
        }
        if (fabs(state->x) > TYPE1_COORD_LIMIT || fabs(state->y) > TYPE1_COORD_LIMIT ||
            fabs(state->advance) > TYPE1_COORD_LIMIT || fabs(state->advance_y) > TYPE1_COORD_LIMIT)
            return 0;
    }
    return 0;
}

int fe_type1_interpret_charstring(const unsigned char *bytes, uint32_t byte_count,
                                   const unsigned char **subr_bytes, const uint32_t *subr_lengths,
                                   uint32_t subr_count, const Type1Blend *blend, Type1Glyph *glyph)
{
    Type1State state;
    int ended;

    if (bytes == 0 || glyph == 0 || (subr_count != 0u && (subr_bytes == 0 || subr_lengths == 0)))
        return 0;
    memset(&state, 0, sizeof(state));
    glyph->hints_supported = 1u;
    state.blend = blend;
    ended = 0;
    if (!execute(bytes, byte_count, subr_bytes, subr_lengths, subr_count, &state, glyph, 0u, &ended) ||
        ended != TYPE1_EXEC_FINISHED || !state.width_set)
        return 0;
    glyph->advance = state.advance;
    glyph->advance_y = state.advance_y;
    return 1;
}
