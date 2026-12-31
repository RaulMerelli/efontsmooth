#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TYPE3_DASH_COMMAND_LIMIT 100000u

typedef struct DashPoint { double x, y; } DashPoint;
typedef struct DashCurve { DashPoint p[4]; int cubic; } DashCurve;
typedef struct DashOutput {
    FontEngineVectorCommand *commands;
    uint32_t count, capacity;
} DashOutput;
typedef struct DashState {
    const PsGraphicsState *graphics;
    double inverse[4], remaining;
    uint32_t index, count;
    int drawing;
} DashState;

static DashPoint mix(DashPoint a, DashPoint b, double t)
{
    DashPoint p;
    p.x = a.x + (b.x - a.x) * t;
    p.y = a.y + (b.y - a.y) * t;
    return p;
}

static void split(const DashCurve *c, double t, DashCurve *a, DashCurve *b)
{
    DashPoint ab = mix(c->p[0], c->p[1], t);
    DashPoint bc = mix(c->p[1], c->p[2], t);
    DashPoint cd = mix(c->p[2], c->p[3], t);
    DashPoint abc = mix(ab, bc, t), bcd = mix(bc, cd, t);
    DashPoint mid = mix(abc, bcd, t);
    a->cubic = b->cubic = c->cubic;
    a->p[0] = c->p[0]; a->p[1] = ab; a->p[2] = abc; a->p[3] = mid;
    b->p[0] = mid; b->p[1] = bcd; b->p[2] = cd; b->p[3] = c->p[3];
}

static double speed(const DashState *s, const DashCurve *c, double t)
{
    double u = 1.0 - t;
    double x = 3.0 * (u*u*(c->p[1].x-c->p[0].x) + 2.0*u*t*(c->p[2].x-c->p[1].x)
                      + t*t*(c->p[3].x-c->p[2].x));
    double y = 3.0 * (u*u*(c->p[1].y-c->p[0].y) + 2.0*u*t*(c->p[2].y-c->p[1].y)
                      + t*t*(c->p[3].y-c->p[2].y));
    double a = s->inverse[0]*x + s->inverse[2]*y;
    double b = s->inverse[1]*x + s->inverse[3]*y;
    return sqrt(a*a + b*b);
}

/* Gauss integration in the user space of the CTM at stroke time. */
static double integrate(const DashState *s, const DashCurve *c, double lo, double hi)
{
    static const double x[4] = {0.1834346424956498, 0.5255324099163290, 0.7966664774136267, 0.9602898564975363};
    static const double w[4] = {0.3626837833783620, 0.3137066458778873, 0.2223810344533745, 0.1012285362903763};
    double mid = (lo + hi) * 0.5, half = (hi - lo) * 0.5, sum = 0.0;
    uint32_t i;
    for (i = 0u; i < 4u; ++i)
        sum += w[i] * (speed(s, c, mid - half*x[i]) + speed(s, c, mid + half*x[i]));
    return sum * half;
}

static double curve_length(const DashState *s, const DashCurve *c, double lo, double hi, uint32_t depth)
{
    double mid = (lo + hi) * 0.5;
    double whole = integrate(s, c, lo, hi);
    double halves = integrate(s, c, lo, mid) + integrate(s, c, mid, hi);
    if (depth >= 8u || fabs(whole - halves) <= 1.0e-8 * (1.0 + halves))
        return halves;
    return curve_length(s, c, lo, mid, depth + 1u) + curve_length(s, c, mid, hi, depth + 1u);
}

static double length_of(const DashState *s, const DashCurve *c)
{
    double x, y;
    if (c->cubic) return curve_length(s, c, 0.0, 1.0, 0u);
    x = c->p[3].x - c->p[0].x; y = c->p[3].y - c->p[0].y;
    {
        double a = s->inverse[0]*x + s->inverse[2]*y;
        double b = s->inverse[1]*x + s->inverse[3]*y;
        return sqrt(a*a + b*b);
    }
}

static double parameter(const DashState *s, const DashCurve *c, double distance, double length)
{
    double lo = 0.0, hi = 1.0;
    uint32_t i;
    if (!c->cubic) return distance / length;
    for (i = 0u; i < 32u; ++i) {
        double mid = (lo + hi) * 0.5;
        if (curve_length(s, c, 0.0, mid, 0u) < distance) lo = mid; else hi = mid;
    }
    return (lo + hi) * 0.5;
}

static int emit(DashOutput *out, uint32_t opcode, const DashCurve *c)
{
    FontEngineVectorCommand *p, *cmd;
    uint32_t capacity;
    if (out->count >= TYPE3_DASH_COMMAND_LIMIT) return 0;
    if (out->count == out->capacity) {
        capacity = out->capacity == 0u ? 32u : out->capacity * 2u;
        if (capacity > TYPE3_DASH_COMMAND_LIMIT) capacity = TYPE3_DASH_COMMAND_LIMIT;
        p = (FontEngineVectorCommand *)realloc(out->commands, (size_t)capacity * sizeof(*p));
        if (p == 0) return 0;
        out->commands = p; out->capacity = capacity;
    }
    cmd = &out->commands[out->count++];
    memset(cmd, 0, sizeof(*cmd));
    cmd->opcode = (FontEngineVectorCommandOpcode)opcode;
    if (opcode == FONT_ENGINE_VECTOR_CUBIC) {
        cmd->x1 = c->p[1].x; cmd->y1 = c->p[1].y;
        cmd->x2 = c->p[2].x; cmd->y2 = c->p[2].y;
        cmd->x3 = c->p[3].x; cmd->y3 = c->p[3].y;
    } else if (opcode != FONT_ENGINE_VECTOR_CLOSE) {
        DashPoint pnt = opcode == FONT_ENGINE_VECTOR_MOVE ? c->p[0] : c->p[3];
        cmd->x1 = pnt.x; cmd->y1 = pnt.y;
    }
    return 1;
}

static void next_dash(DashState *s)
{
    s->index = (s->index + 1u) % s->count;
    s->remaining = s->graphics->dash[s->index % s->graphics->dash_count];
    s->drawing = (s->index & 1u) == 0u;
}

static void start_dash(DashState *s)
{
    double period = 0.0, offset;
    uint32_t i;
    s->count = s->graphics->dash_count * ((s->graphics->dash_count & 1u) ? 2u : 1u);
    for (i = 0u; i < s->count; ++i) period += s->graphics->dash[i % s->graphics->dash_count];
    offset = fmod(s->graphics->dash_offset, period);
    if (offset < 0.0) offset += period;
    s->index = 0u; s->drawing = 1; s->remaining = s->graphics->dash[0];
    while (offset > 0.0 && offset >= s->remaining) {
        offset -= s->remaining;
        next_dash(s);
    }
    s->remaining -= offset;
}

static int dash_curve(DashState *s, DashOutput *out, const DashCurve *curve, int *open)
{
    DashCurve rest = *curve;
    double length = length_of(s, &rest);
    uint32_t iterations = 0u;
    if (!(length >= 0.0 && length < 1.0e15)) return 0;
    if (length == 0.0) {
        if (s->drawing && (!*open && !emit(out, FONT_ENGINE_VECTOR_MOVE, &rest))) return 0;
        if (s->drawing) { *open = 1; return emit(out, FONT_ENGINE_VECTOR_LINE, &rest); }
        return 1;
    }
    while (length > 0.0) {
        DashCurve first, tail;
        double take;
        if (++iterations > TYPE3_DASH_COMMAND_LIMIT) return 0;
        if (s->remaining == 0.0) {
            if (s->drawing) {
                if (!emit(out, FONT_ENGINE_VECTOR_MOVE, &rest)) return 0;
                first = rest; first.p[3] = first.p[0];
                if (!emit(out, FONT_ENGINE_VECTOR_LINE, &first)) return 0;
            }
            *open = 0; next_dash(s); continue;
        }
        take = s->remaining < length ? s->remaining : length;
        if (take < length) {
            double t = parameter(s, &rest, take, length);
            if (!(t > 0.0 && t < 1.0)) return 0;
            split(&rest, t, &first, &tail);
        } else first = rest;
        if (s->drawing) {
            if (!*open && !emit(out, FONT_ENGINE_VECTOR_MOVE, &first)) return 0;
            if (!emit(out, first.cubic ? FONT_ENGINE_VECTOR_CUBIC : FONT_ENGINE_VECTOR_LINE, &first)) return 0;
            *open = 1;
        }
        if (take == s->remaining) { *open = 0; next_dash(s); }
        else s->remaining -= take;
        if (take == length) break;
        length -= take;
        rest = tail;
    }
    return 1;
}

static int same_point(DashPoint a, DashPoint b)
{
    return fabs(a.x - b.x) < 1.0e-8 && fabs(a.y - b.y) < 1.0e-8;
}

/* A closed path joins the last dash to the first when both touch its seam. */
static int close_seam(DashOutput *out, uint32_t first, DashPoint start)
{
    uint32_t i, last = first, second = 0u, moves = 0u, tail, head, middle;
    FontEngineVectorCommand *copy;
    FontEngineVectorCommand *end;
    DashPoint a, b;
    if (out->count <= first + 1u) return 1;
    end = &out->commands[out->count - 1u];
    a.x = end->opcode == FONT_ENGINE_VECTOR_CUBIC ? end->x3 : end->x1;
    a.y = end->opcode == FONT_ENGINE_VECTOR_CUBIC ? end->y3 : end->y1;
    b.x = out->commands[first].x1; b.y = out->commands[first].y1;
    if (!same_point(a, start) || !same_point(b, start)) return 1;
    for (i = first; i < out->count; ++i)
        if (out->commands[i].opcode == FONT_ENGINE_VECTOR_MOVE) {
            last = i;
            if (++moves == 2u) second = i;
        }
    if (moves == 1u) {
        DashCurve empty;
        memset(&empty, 0, sizeof(empty));
        return emit(out, FONT_ENGINE_VECTOR_CLOSE, &empty);
    }
    if (moves < 2u) return 1;
    tail = out->count - last;
    head = first + 1u;
    middle = second - head;
    copy = (FontEngineVectorCommand *)malloc((size_t)(out->count - first) * sizeof(*copy));
    if (copy == 0) return 0;
    memcpy(copy, out->commands + last, (size_t)tail * sizeof(*copy));
    if (middle != 0u)
        memcpy(copy + tail, out->commands + head, (size_t)middle * sizeof(*copy));
    if (last > second)
        memcpy(copy + tail + middle, out->commands + second, (size_t)(last - second) * sizeof(*copy));
    memcpy(out->commands + first, copy, (size_t)(tail + middle + last - second) * sizeof(*copy));
    --out->count;
    free(copy);
    return 1;
}

static int path_part(DashState *s, DashOutput *out, const FontEngineVectorCommand *commands,
                     uint32_t begin, uint32_t end)
{
    DashPoint start, current;
    uint32_t i, first = out->count;
    int open = 0, closed = 0;
    start.x = commands[begin].x1; start.y = commands[begin].y1;
    current = start;
    start_dash(s);
    for (i = begin + 1u; i < end; ++i) {
        const FontEngineVectorCommand *cmd = &commands[i];
        DashCurve c;
        memset(&c, 0, sizeof(c));
        c.p[0] = current;
        if (cmd->opcode == FONT_ENGINE_VECTOR_LINE) {
            c.p[3].x = cmd->x1; c.p[3].y = cmd->y1;
        } else if (cmd->opcode == FONT_ENGINE_VECTOR_CUBIC) {
            c.cubic = 1;
            c.p[1].x = cmd->x1; c.p[1].y = cmd->y1;
            c.p[2].x = cmd->x2; c.p[2].y = cmd->y2;
            c.p[3].x = cmd->x3; c.p[3].y = cmd->y3;
        } else if (cmd->opcode == FONT_ENGINE_VECTOR_CLOSE) {
            c.p[3] = start;
            closed = i + 1u == end;
        } else return 0;
        if (!c.cubic) { c.p[1] = mix(c.p[0], c.p[3], 1.0/3.0); c.p[2] = mix(c.p[0], c.p[3], 2.0/3.0); }
        if (!dash_curve(s, out, &c, &open)) return 0;
        current = c.p[3];
    }
    return !closed || close_seam(out, first, start);
}

int fe_type3_dash_path(PsExecution *state)
{
    PsGraphicsState *g = &state->state;
    DashState s;
    DashOutput out;
    double det = g->scale_x * g->scale_y - g->skew_x * g->skew_y;
    uint32_t begin = 0u, end;
    if (det == 0.0 || det != det) return 0;
    memset(&s, 0, sizeof(s));
    memset(&out, 0, sizeof(out));
    s.graphics = g;
    s.inverse[0] = g->scale_y / det; s.inverse[1] = -g->skew_y / det;
    s.inverse[2] = -g->skew_x / det; s.inverse[3] = g->scale_x / det;
    while (begin < state->current_path_count) {
        if (state->current_path[begin].opcode != FONT_ENGINE_VECTOR_MOVE) goto fail;
        end = begin + 1u;
        while (end < state->current_path_count && state->current_path[end].opcode != FONT_ENGINE_VECTOR_MOVE) ++end;
        if (!path_part(&s, &out, state->current_path, begin, end)) goto fail;
        begin = end;
    }
    free(state->current_path);
    state->current_path = out.commands;
    state->current_path_count = out.count;
    state->current_path_capacity = out.capacity;
    return 1;
fail:
    free(out.commands);
    return 0;
}
