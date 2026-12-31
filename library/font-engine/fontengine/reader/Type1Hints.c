#include "fontengine/reader/Type1FontInternal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TYPE1_HINT_EVENT_LIMIT 4096u

int fe_type1_flex_event(Type1Glyph *glyph, double x, double y, double depth)
{
    Type1Flex *events, *event;
    uint32_t capacity;
    if (!glyph->hints_supported) return 1;
    if (glyph->flex_count == TYPE1_HINT_EVENT_LIMIT) {
        glyph->hints_supported = 0u;
        return 1;
    }
    if (glyph->flex_count == glyph->flex_capacity) {
        capacity = glyph->flex_capacity ? glyph->flex_capacity * 2u : 8u;
        if (capacity > TYPE1_HINT_EVENT_LIMIT) capacity = TYPE1_HINT_EVENT_LIMIT;
        events = (Type1Flex *)realloc(glyph->flex, capacity * sizeof(*events));
        if (events == 0) return 0;
        glyph->flex = events;
        glyph->flex_capacity = capacity;
    }
    event = &glyph->flex[glyph->flex_count++];
    event->command_index = glyph->command_count;
    event->x = x;
    event->y = y;
    event->depth = fabs(depth);
    return 1;
}

int fe_type1_copy_flex(Type1Glyph *target, const Type1Glyph *source,
                        uint32_t start, double dx, double dy)
{
    uint32_t i;
    for (i = 0u; i < source->flex_count; ++i) {
        const Type1Flex *event = &source->flex[i];
        uint32_t count = target->flex_count;
        if (!fe_type1_flex_event(target, event->x + dx, event->y + dy, event->depth)) return 0;
        if (target->flex_count != count) target->flex[count].command_index = start + event->command_index;
    }
    return 1;
}

void fe_type1_transform_flex(Type1Glyph *glyph, const double matrix[6], double scale)
{
    uint32_t i;
    for (i = 0u; i < glyph->flex_count; ++i) {
        Type1Flex *event = &glyph->flex[i];
        event->x = (event->x * matrix[0] + matrix[4]) * scale;
        event->y = (event->y * matrix[3] + matrix[5]) * scale;
    }
}

static int counter_group(Type1Counters *c, int vertical, const double *low, const double *high, uint32_t count)
{
    uint32_t i;
    if (count < 2u || count > CFF_HINT_LIMIT - c->stem_count || c->group_count >= CFF_HINT_LIMIT)
        return 0;
    for (i = 0u; i < count; ++i)
        if (!(high[i] > low[i]) || (i != 0u && low[i] <= high[i - 1u]))
            return 0;
    c->groups[c->group_count].first = c->stem_count;
    c->groups[c->group_count++].count = count;
    for (i = 0u; i < count; ++i) {
        CffStemHint *stem = &c->stems[c->stem_count++];
        stem->low = low[i];
        stem->high = high[i];
        stem->vertical = (unsigned char)(vertical != 0);
        stem->active = 1u;
        stem->edge = 0u;
    }
    return 1;
}

static Type1Counters *counter_storage(Type1Glyph *glyph)
{
    if (glyph->counters == 0)
        glyph->counters = (Type1Counters *)calloc(1u, sizeof(*glyph->counters));
    return glyph->counters;
}

int fe_type1_read_counters(Type1Glyph *glyph, const double *values, uint32_t count)
{
    Type1Counters parsed;
    uint32_t pos = 0u;
    int axis;
    memset(&parsed, 0, sizeof(parsed));
    for (axis = 0; axis < 2; ++axis) {
        uint32_t groups, group;
        if (pos >= count || values[pos] < 0.0 || values[pos] > CFF_HINT_LIMIT ||
            values[pos] != floor(values[pos]))
            return 1; /* A two-pass interpreter may ignore unrecognized counter data. */
        groups = (uint32_t)values[pos++];
        for (group = 0u; group < groups; ++group) {
            double low[CFF_HINT_LIMIT], high[CFF_HINT_LIMIT];
            double previous = axis == 0 ? glyph->sidebearing_y : glyph->sidebearing_x;
            uint32_t n = 0u;
            int finished = 0;
            while (pos + 1u < count && n < CFF_HINT_LIMIT) {
                double edge = previous + values[pos++], width = values[pos++];
                if (width < 0.0) {
                    high[n] = edge;
                    low[n++] = edge + width;
                    finished = 1;
                    break;
                }
                low[n] = edge;
                high[n++] = edge + width;
                previous = edge + width;
            }
            if (!finished || !counter_group(&parsed, axis != 0, low, high, n))
                return 1;
        }
    }
    if (pos != count || parsed.group_count == 0u)
        return 1;
    if (counter_storage(glyph) == 0)
        return 0;
    *glyph->counters = parsed;
    return 1;
}

int fe_type1_stem3_counters(Type1Glyph *glyph, int vertical, const double values[6])
{
    double low[3], high[3];
    Type1Counters *c = counter_storage(glyph);
    uint32_t i;
    if (c == 0) return 0;
    for (i = 0u; i < 3u; ++i) {
        low[i] = values[i * 2u] + (vertical ? glyph->sidebearing_x : glyph->sidebearing_y);
        high[i] = low[i] + values[i * 2u + 1u];
    }
    /* Malformed hints do not invalidate otherwise usable outlines. */
    (void)counter_group(c, vertical, low, high, 3u);
    return 1;
}

void fe_type1_counter_masks(const Type1Counters *c, CffVm *vm)
{
    uint32_t group, i, j;
    CffHintState *h = vm->hints;
    h->counter_count = 0u;
    if (c == 0) return;
    for (group = 0u; group < c->group_count; ++group) {
        unsigned char mask[(CFF_HINT_LIMIT + 7u) / 8u];
        uint32_t matched = 0u;
        memset(mask, 0, sizeof(mask));
        for (i = c->groups[group].first; i < c->groups[group].first + c->groups[group].count; ++i) {
            const CffStemHint *stem = &c->stems[i];
            for (j = 0u; j < vm->stems; ++j) {
                const CffStemHint *active = &h->stems[j];
                if (active->active && active->vertical == stem->vertical &&
                    fabs(active->low - stem->low) < 0.0001 && fabs(active->high - stem->high) < 0.0001) {
                    mask[j / 8u] |= (unsigned char)(0x80u >> (j % 8u));
                    ++matched;
                    break;
                }
            }
        }
        if (matched == c->groups[group].count && h->counter_count < CFF_HINT_LIMIT)
            memcpy(h->counter_masks[h->counter_count++], mask, sizeof(mask));
    }
}

void fe_type1_transform_counters(Type1Counters *c, double xs, double ys, double xo, double yo)
{
    uint32_t i;
    if (c == 0) return;
    for (i = 0u; i < c->stem_count; ++i) {
        CffStemHint *s = &c->stems[i];
        double scale = s->vertical ? xs : ys, offset = s->vertical ? xo : yo;
        s->low = s->low * scale + offset;
        s->high = s->high * scale + offset;
    }
}

int fe_type1_copy_counters(Type1Glyph *target, const Type1Glyph *source, double dx, double dy)
{
    Type1Counters *to;
    uint32_t i;
    if (source->counters == 0) return 1;
    to = counter_storage(target);
    if (to == 0) return 0;
    if (source->counters->stem_count > CFF_HINT_LIMIT - to->stem_count ||
        source->counters->group_count > CFF_HINT_LIMIT - to->group_count) {
        target->hints_supported = 0u;
        return 1;
    }
    for (i = 0u; i < source->counters->group_count; ++i) {
        Type1CounterGroup group = source->counters->groups[i];
        group.first += to->stem_count;
        to->groups[to->group_count++] = group;
    }
    memcpy(to->stems + to->stem_count, source->counters->stems,
           source->counters->stem_count * sizeof(to->stems[0]));
    for (i = 0u; i < source->counters->stem_count; ++i) {
        CffStemHint *s = &to->stems[to->stem_count + i];
        double offset = s->vertical ? dx : dy;
        s->low += offset;
        s->high += offset;
    }
    to->stem_count += source->counters->stem_count;
    return 1;
}

int fe_type1_hint_event(Type1Glyph *glyph, uint32_t command_index, int reset,
                         int vertical, double start, double width)
{
    Type1HintEvent *events, *event;
    uint32_t capacity;
    if (!glyph->hints_supported)
        return 1;
    if (glyph->hint_count == TYPE1_HINT_EVENT_LIMIT) {
        glyph->hints_supported = 0u;
        return 1;
    }
    if (glyph->hint_count == glyph->hint_capacity) {
        capacity = glyph->hint_capacity == 0u ? 8u : glyph->hint_capacity * 2u;
        if (capacity > TYPE1_HINT_EVENT_LIMIT) capacity = TYPE1_HINT_EVENT_LIMIT;
        events = (Type1HintEvent *)realloc(glyph->hint_events, capacity * sizeof(*events));
        if (events == 0) return 0;
        glyph->hint_events = events;
        glyph->hint_capacity = capacity;
    }
    event = &glyph->hint_events[glyph->hint_count++];
    memset(event, 0, sizeof(*event));
    event->command_index = command_index;
    event->reset = (unsigned char)(reset != 0);
    event->stem.vertical = (unsigned char)(vertical != 0);
    event->stem.active = 1u;
    if (width == -21.0 || width == -20.0) {
        event->stem.edge = (unsigned char)(width == -21.0 ? 1u : 2u);
        event->stem.low = event->stem.high = start + (width == -21.0 ? width : 0.0);
    } else {
        event->stem.low = start;
        event->stem.high = start + width;
    }
    return 1;
}

void fe_type1_transform_hints(FontEngineType1View *view, const double matrix[6])
{
    CffHintPrivate *h = &view->hints;
    double xscale = matrix[0] * view->units_per_em, yscale = matrix[3] * view->units_per_em;
    double xoffset = matrix[4] * view->units_per_em, yoffset = matrix[5] * view->units_per_em;
    uint32_t i, axis;
    for (i = 0u; i < h->zone_count * 2u; ++i) h->zones[i] = h->zones[i] * yscale + yoffset;
    for (i = 0u; i < h->family_count * 2u; ++i)
        h->family_zones[i] = h->family_zones[i] * yscale + yoffset;
    for (axis = 0u; axis < 2u; ++axis) {
        double scale = axis == 0u ? xscale : yscale;
        h->standard[axis] *= scale;
        for (i = 0u; i < h->snap_count[axis]; ++i) h->snaps[axis][i] *= scale;
    }
    h->blue_fuzz *= yscale;
    h->blue_shift *= yscale;
    if (yscale > 0.0) h->blue_scale /= yscale;
    (void)xoffset;
}

/* Type 1 flex uses the same device-space depth test as Type 2 flex. */
static int flat_flex(const FontEngineType1View *view, const Type1Glyph *glyph,
                     const Type1Flex *event, CffVm *vm);

/* Hint in the positively oriented font axes, then restore device axes.
 * Signed permutations preserve the perpendicular stem and blue-zone distances. */
static void hint_axes(const FontEngineType1View *view, double *x, double *y, int inverse)
{
    double a = *x, b = *y;
    if (view->hints_axes_swapped) {
        if (inverse) {
            *x = view->hints_y_sign * b;
            *y = view->hints_x_sign * a;
        } else {
            *x = view->hints_x_sign * b;
            *y = view->hints_y_sign * a;
        }
    } else {
        *x = view->hints_x_sign * a;
        *y = view->hints_y_sign * b;
    }
}

static int flat_flex(const FontEngineType1View *view, const Type1Glyph *glyph,
                     const Type1Flex *event, CffVm *vm)
{
    const FontEngineOutlineCommand *a, *b;
    double delta[12], x[7], y[7];
    uint32_t i;
    if (event->command_index + 1u >= glyph->command_count) return 0;
    a = &glyph->commands[event->command_index];
    b = a + 1;
    if (a->opcode != FONT_ENGINE_OUTLINE_CUBIC || b->opcode != FONT_ENGINE_OUTLINE_CUBIC) return 0;
    x[0] = event->x; y[0] = event->y;
    x[1] = a->x1; y[1] = a->y1; x[2] = a->x2; y[2] = a->y2; x[3] = a->x3; y[3] = a->y3;
    x[4] = b->x1; y[4] = b->y1; x[5] = b->x2; y[5] = b->y2; x[6] = b->x3; y[6] = b->y3;
    for (i = 0u; i < 7u; ++i) hint_axes(view, &x[i], &y[i], 0);
    for (i = 0u; i < 6u; ++i) {
        delta[i * 2u] = x[i + 1u] - x[i];
        delta[i * 2u + 1u] = y[i + 1u] - y[i];
    }
    return fe_cff_flex_is_flat(vm, delta, event->depth);
}

/* Apply each hint set to the commands following it, including replacement sets. */
FontEngineStatus fe_type1_hinted_outline(const FontEngineType1View *view, uint32_t index,
    double ppem, uint32_t flags, FontEngineOutlineCommand *commands, uint32_t capacity, uint32_t *out_count)
{
    const Type1Glyph *glyph;
    CffHintState hints;
    CffVm vm;
    uint32_t i, event_index = 0u, flex_index = 0u;
    int flatten_next = 0;
    if (view == 0 || out_count == 0 || (commands == 0 && capacity != 0u) ||
        !(ppem > 0.0) || ppem > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->glyph_count) return FONT_ENGINE_NOT_FOUND;
    glyph = &view->glyphs[index];
    *out_count = glyph->command_count;
    if (!view->hints_axis_aligned || !glyph->hints_supported)
        return FONT_ENGINE_UNSUPPORTED;
    if (commands == 0) return FONT_ENGINE_OK;
    if (capacity < glyph->command_count) return FONT_ENGINE_BUFFER_TOO_SMALL;
    memset(&hints, 0, sizeof(hints));
    memset(&vm, 0, sizeof(vm));
    hints.enabled = 1;
    hints.swap_hint_axes = view->hints_axes_swapped;
    hints.ppem = ppem;
    hints.units_per_em = view->units_per_em;
    hints.flags = flags;
    hints.private_dict = view->hints;
    vm.hints = &hints;
    for (i = 0u; i < glyph->command_count; ++i) {
        int changed = 0;
        while (event_index < glyph->hint_count && glyph->hint_events[event_index].command_index <= i) {
            const Type1HintEvent *event = &glyph->hint_events[event_index++];
            if (event->reset) vm.stems = 0u;
            else if (vm.stems < CFF_HINT_LIMIT) hints.stems[vm.stems++] = event->stem;
            else return FONT_ENGINE_UNSUPPORTED;
            changed = 1;
        }
        if (changed) {
            fe_type1_counter_masks(glyph->counters, &vm);
            fe_cff_hint_rebuild(&vm);
        }
        commands[i] = glyph->commands[i];
        if (commands[i].opcode != FONT_ENGINE_OUTLINE_CLOSE) {
            hint_axes(view, &commands[i].x1, &commands[i].y1, 0);
            if (commands[i].opcode == FONT_ENGINE_OUTLINE_CUBIC) {
                hint_axes(view, &commands[i].x2, &commands[i].y2, 0);
                hint_axes(view, &commands[i].x3, &commands[i].y3, 0);
            }
        }
        if (flatten_next) {
            commands[i].opcode = FONT_ENGINE_OUTLINE_LINE;
            commands[i].x1 = commands[i].x3;
            commands[i].y1 = commands[i].y3;
            flatten_next = 0;
        } else if (flex_index < glyph->flex_count && glyph->flex[flex_index].command_index == i) {
            if (flat_flex(view, glyph, &glyph->flex[flex_index], &vm)) {
                const FontEngineOutlineCommand *end = &glyph->commands[i + 1u];
                commands[i].opcode = FONT_ENGINE_OUTLINE_LINE;
                commands[i].x1 = end->x3;
                commands[i].y1 = end->y3;
                hint_axes(view, &commands[i].x1, &commands[i].y1, 0);
                flatten_next = 1;
            }
            ++flex_index;
        }
        if (commands[i].opcode == FONT_ENGINE_OUTLINE_CLOSE) continue;
        commands[i].x1 = fe_cff_hint_coordinate(&vm, commands[i].x1, 1);
        commands[i].y1 = fe_cff_hint_coordinate(&vm, commands[i].y1, 0);
        if (commands[i].opcode == FONT_ENGINE_OUTLINE_CUBIC) {
            commands[i].x2 = fe_cff_hint_coordinate(&vm, commands[i].x2, 1);
            commands[i].y2 = fe_cff_hint_coordinate(&vm, commands[i].y2, 0);
            commands[i].x3 = fe_cff_hint_coordinate(&vm, commands[i].x3, 1);
            commands[i].y3 = fe_cff_hint_coordinate(&vm, commands[i].y3, 0);
            hint_axes(view, &commands[i].x2, &commands[i].y2, 1);
            hint_axes(view, &commands[i].x3, &commands[i].y3, 1);
        }
        hint_axes(view, &commands[i].x1, &commands[i].y1, 1);
    }
    return FONT_ENGINE_OK;
}
