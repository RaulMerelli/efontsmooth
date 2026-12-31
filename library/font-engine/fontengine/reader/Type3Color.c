#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <string.h>

static int named(const unsigned char *op, uint32_t length, const char *name)
{
    return length == strlen(name) && memcmp(op, name, length) == 0;
}

static double unit(double x)
{
    return fmax(0.0, fmin(1.0, x));
}

static uint32_t query_space(const PsGraphicsState *g)
{
    uint32_t space = g->color_space == 3u ? g->indexed_base : g->color_space;
    if (space == 4u)
        return g->special_colorant ? 5u : g->tint_base;
    return space;
}

static int push(PsExecution *s, double n)
{
    PsValue *value;
    if (s->stack_count >= 256u)
        return 0;
    value = &s->stack[s->stack_count++];
    memset(value, 0, sizeof(*value));
    value->kind = FE_PS_NUMBER;
    value->number = n;
    return 1;
}

/* The default device uses identity black generation and undercolor removal. */
static PsValue color_function(const PsValue *stored)
{
    static const unsigned char identity[] = "";
    PsValue result = *stored;
    if (!result.executable) {
        memset(&result, 0, sizeof(result));
        result.kind = FE_PS_PROCEDURE;
        result.executable = 1;
        result.procedure = identity;
    }
    return result;
}

static int apply_color_function(PsExecution *s, const PsValue *stored, double *value)
{
    PsValue proc = color_function(stored), arg;
    uint32_t old = s->stack_count;
    int ok;
    if (s->color_transform_active || old >= 256u)
        return 0;
    memset(&arg, 0, sizeof(arg));
    arg.kind = FE_PS_NUMBER;
    arg.real = 1;
    arg.number = *value;
    s->stack[s->stack_count++] = arg;
    s->color_transform_active = 1;
    ok = fe_type3_run_value(s, &proc, 1u);
    s->color_transform_active = 0;
    if (!ok || s->control || s->stack_count != old + 1u || s->stack[old].kind != FE_PS_NUMBER ||
        !isfinite(s->stack[old].number))
        return 0;
    *value = s->stack[old].number;
    s->stack_count = old;
    return 1;
}

static int current_space(PsExecution *s)
{
    PsValue array, name;
    const char *device;
    if (s->state.color_space >= 3u) {
        if (s->stack_count >= 256u)
            return 0;
        s->stack[s->stack_count++] = s->state.color_space == 5u   ? s->state.cie_space
                                     : s->state.color_space == 4u ? s->state.tint_space
                                                                  : s->state.indexed_space;
        return 1;
    }
    device = s->state.color_space == 0    ? "DeviceGray"
             : s->state.color_space == 1u ? "DeviceRGB"
                                          : "DeviceCMYK";
    memset(&name, 0, sizeof(name));
    name.kind = FE_PS_NAME;
    name.length = (uint32_t)strlen(device);
    memcpy(name.bytes, device, name.length);
    if (s->stack_count >= 256u || !fe_type3_array_create(s, 0, 1u, &array) ||
        !fe_type3_array_put(s, &array, 0u, &name))
        return 0;
    s->stack[s->stack_count++] = array;
    return 1;
}

static void hsb_to_rgb(const double *v, double *rgb)
{
    double h = v[0] == 1.0 ? 0.0 : v[0] * 6.0;
    double f = h - floor(h), p = v[2] * (1.0 - v[1]);
    double q = v[2] * (1.0 - v[1] * f), t = v[2] * (1.0 - v[1] * (1.0 - f));
    switch ((int)h) {
    case 0:
        rgb[0] = v[2];
        rgb[1] = t;
        rgb[2] = p;
        break;
    case 1:
        rgb[0] = q;
        rgb[1] = v[2];
        rgb[2] = p;
        break;
    case 2:
        rgb[0] = p;
        rgb[1] = v[2];
        rgb[2] = t;
        break;
    case 3:
        rgb[0] = p;
        rgb[1] = q;
        rgb[2] = v[2];
        break;
    case 4:
        rgb[0] = t;
        rgb[1] = p;
        rgb[2] = v[2];
        break;
    default:
        rgb[0] = v[2];
        rgb[1] = p;
        rgb[2] = q;
        break;
    }
}

int fe_type3_color_operator(const unsigned char *op, uint32_t length, PsExecution *s)
{
    PsGraphicsState *g = &s->state;
    double v[4], hi, lo, delta;
    uint32_t n, i;
    int hsb = named(op, length, "sethsbcolor");
    int set_bg = named(op, length, "setblackgeneration");
    int set_ucr = named(op, length, "setundercolorremoval");
    if (set_bg || set_ucr) {
        PsValue proc;
        if (s->color_transform_active || !s->stack_count)
            return 0;
        proc = s->stack[--s->stack_count];
        if (!fe_type3_is_procedure(&proc))
            return 0;
        if (set_bg)
            g->black_generation = proc;
        else
            g->undercolor_removal = proc;
        return 1;
    }
    if (named(op, length, "currentblackgeneration") || named(op, length, "currentundercolorremoval")) {
        if (s->stack_count >= 256u)
            return 0;
        s->stack[s->stack_count++] = color_function(
            named(op, length, "currentblackgeneration") ? &g->black_generation : &g->undercolor_removal);
        return 1;
    }
    if (s->color_transform_active && (named(op, length, "setcolorspace") || named(op, length, "setcolor") ||
                                      named(op, length, "setgray") || named(op, length, "setrgbcolor") ||
                                      hsb || named(op, length, "setcmykcolor")))
        return 0;
    if (named(op, length, "setcolorspace")) {
        PsValue space;
        if (!s->stack_count)
            return 0;
        space = s->stack[--s->stack_count];
        if (space.kind == FE_PS_ARRAY && space.number_count == 2u) {
            if (!fe_type3_set_cie_space(s, &space))
                return 0;
            g->explicit_color = s->glyph->has_color = 1;
            return 1;
        }
        if (space.kind == FE_PS_ARRAY && space.number_count == 4u) {
            PsValue family;
            if (!fe_type3_array_get(s, &space, 0u, &family))
                return 0;
            if (family.kind == FE_PS_NAME &&
                ((family.length == 11u && memcmp(family.bytes, "CIEBasedDEF", 11u) == 0) ||
                 (family.length == 12u && memcmp(family.bytes, "CIEBasedDEFG", 12u) == 0))) {
                if (!fe_type3_set_cie_space(s, &space))
                    return 0;
                g->explicit_color = s->glyph->has_color = 1;
                return 1;
            }
        }
        if (space.kind == FE_PS_ARRAY && space.number_count == 4u) {
            PsValue family;
            if (!fe_type3_array_get(s, &space, 0u, &family) ||
                !(family.kind == FE_PS_NAME && family.length == 7u &&
                          memcmp(family.bytes, "Indexed", 7u) == 0
                      ? fe_type3_set_indexed_space(s, &space)
                      : fe_type3_set_tint_space(s, &space)))
                return 0;
            if (g->color_space == 3u && g->indexed_base != 4u)
                g->no_paint = 0;
            g->explicit_color = s->glyph->has_color = 1;
            return 1;
        }
        if (space.kind == FE_PS_ARRAY) {
            PsValue item;
            if (space.number_count != 1u || !fe_type3_readable(s, &space) ||
                !fe_type3_array_get(s, &space, 0u, &item))
                return 0;
            space = item;
        }
        if (space.kind != FE_PS_NAME)
            return 0;
        if (space.length == 10u && memcmp(space.bytes, "DeviceGray", 10u) == 0)
            n = 1u;
        else if (space.length == 9u && memcmp(space.bytes, "DeviceRGB", 9u) == 0)
            n = 3u;
        else if (space.length == 10u && memcmp(space.bytes, "DeviceCMYK", 10u) == 0)
            n = 4u;
        else
            return 0;
        g->color_space = n == 1u ? 0u : n == 3u ? 1u : 2u;
        g->no_paint = 0;
        memset(g->color_components, 0, sizeof(g->color_components));
        if (n == 4u)
            g->color_components[3] = 1.0;
        memset(g->color, 0, sizeof(g->color));
        g->explicit_color = 1;
        s->glyph->has_color = 1;
        return 1;
    }
    if (named(op, length, "setcolor")) {
        if (g->color_space == 5u) {
            if (!fe_type3_pop_numbers(s, g->cie_count, v) || !fe_type3_cie_color(s, g, v, g->color, 0u))
                return 0;
            for (i = 0u; i < g->cie_count; ++i)
                g->cie_components[i] = fmax(g->cie_range[2u * i], fmin(g->cie_range[2u * i + 1u], v[i]));
            g->explicit_color = s->glyph->has_color = 1;
            return 1;
        }
        if (g->color_space == 4u) {
            double components[4] = {0, 0, 0, 0};
            if (s->stack_count < g->tint_count)
                return 0;
            for (i = 0u; i < g->tint_count; ++i) {
                const PsValue *value = &s->stack[s->stack_count - g->tint_count + i];
                if (value->kind != FE_PS_NUMBER || !isfinite(value->number))
                    return 0;
                g->tints[i] = unit(value->number);
            }
            s->stack_count -= g->tint_count;
            if (!fe_type3_tint_color(s, g, g->tints, g->color, components, 0u))
                return 0;
            memcpy(g->color_components, components, sizeof(components));
            g->explicit_color = s->glyph->has_color = 1;
            return 1;
        }
        if (g->color_space == 3u) {
            if (!fe_type3_pop_numbers(s, 1u, v) || !fe_type3_indexed_color(s, g, v[0], g->color, 0u))
                return 0;
            g->color_index = v[0] <= 0.0               ? 0.0
                             : v[0] >= g->indexed_high ? g->indexed_high
                                                       : floor(v[0] + 0.5);
            g->explicit_color = s->glyph->has_color = 1;
            return 1;
        }
        n = g->color_space == 0 ? 1u : g->color_space == 1u ? 3u : 4u;
        /* Dispatch to the device color setter with the original operands. */
        return fe_type3_color_operator((const unsigned char *)(n == 1u   ? "setgray"
                                                                : n == 3u ? "setrgbcolor"
                                                                          : "setcmykcolor"),
                                        n == 1u   ? 7u
                                        : n == 3u ? 11u
                                                  : 12u,
                                        s);
    }
    if (named(op, length, "setgray"))
        n = 1u;
    else if (named(op, length, "setrgbcolor") || hsb)
        n = 3u;
    else if (named(op, length, "setcmykcolor"))
        n = 4u;
    else
        n = 0u;
    if (n) {
        if (!fe_type3_pop_numbers(s, n, v))
            return 0;
        for (i = 0u; i < n; ++i)
            g->color_components[i] = v[i] = unit(v[i]);
        g->color_space = n == 1u ? 0u : n == 3u ? 1u : 2u;
        g->no_paint = 0;
        if (hsb) {
            hsb_to_rgb(v, g->color);
            memcpy(g->color_components, g->color, sizeof(g->color));
        } else {
            for (i = 0u; i < 3u; ++i) {
                double c = n == 1u ? v[0] : v[i];
                g->color[i] = n == 4u ? 1.0 - fmin(1.0, c + v[3]) : c;
            }
        }
        g->explicit_color = s->glyph->has_color = 1;
        return 1;
    }
    if (named(op, length, "currentcolorspace"))
        return current_space(s);
    if (named(op, length, "currentcolor")) {
        if (g->color_space == 5u) {
            for (i = 0u; i < g->cie_count; ++i)
                if (!push(s, g->cie_components[i]))
                    return 0;
            return 1;
        }
        if (g->color_space == 3u)
            return push(s, g->color_index);
        if (g->color_space == 4u) {
            for (i = 0u; i < g->tint_count; ++i)
                if (!push(s, g->tints[i]))
                    return 0;
            return 1;
        }
        n = g->color_space == 0 ? 1u : g->color_space == 1u ? 3u : 4u;
        for (i = 0u; i < n; ++i)
            if (!push(s, g->color_components[i]))
                return 0;
        return 1;
    }
    if (named(op, length, "currentgray")) {
        uint32_t base;
        double gray;
        base = query_space(g);
        if (base == 5u)
            return push(s, 0.0);
        gray = base == 0    ? g->color_components[0]
               : base == 2u ? 1.0 - fmin(1.0, 0.3 * g->color_components[0] + 0.59 * g->color_components[1] +
                                                  0.11 * g->color_components[2] + g->color_components[3])
                            : 0.3 * g->color[0] + 0.59 * g->color[1] + 0.11 * g->color[2];
        return push(s, gray);
    }
    if (named(op, length, "currentrgbcolor") && query_space(g) == 5u)
        return push(s, 0.0) && push(s, 0.0) && push(s, 0.0);
    if (named(op, length, "currentrgbcolor"))
        return push(s, g->color[0]) && push(s, g->color[1]) && push(s, g->color[2]);
    if (named(op, length, "currentcmykcolor")) {
        if (query_space(g) == 5u)
            return push(s, 0.0) && push(s, 0.0) && push(s, 0.0) && push(s, 0.0);
        if (query_space(g) == 2u)
            memcpy(v, g->color_components, sizeof(v));
        else if (query_space(g) == 0) {
            v[0] = v[1] = v[2] = 0.0;
            v[3] = 1.0 - g->color_components[0];
        } else {
            double k = 1.0 - fmax(g->color[0], fmax(g->color[1], g->color[2]));
            double black = k, removal = k;
            if (!apply_color_function(s, &g->black_generation, &black) ||
                !apply_color_function(s, &g->undercolor_removal, &removal))
                return 0;
            for (i = 0u; i < 3u; ++i)
                v[i] = unit(1.0 - g->color[i] - removal);
            v[3] = unit(black);
        }
        return push(s, v[0]) && push(s, v[1]) && push(s, v[2]) && push(s, v[3]);
    }
    if (!named(op, length, "currenthsbcolor"))
        return -1;
    if (query_space(g) == 5u)
        return push(s, 0.0) && push(s, 0.0) && push(s, 0.0);
    hi = fmax(g->color[0], fmax(g->color[1], g->color[2]));
    lo = fmin(g->color[0], fmin(g->color[1], g->color[2]));
    delta = hi - lo;
    v[0] = 0.0;
    if (delta != 0.0) {
        if (hi == g->color[0])
            v[0] = (g->color[1] - g->color[2]) / delta;
        else if (hi == g->color[1])
            v[0] = 2.0 + (g->color[2] - g->color[0]) / delta;
        else
            v[0] = 4.0 + (g->color[0] - g->color[1]) / delta;
        if (v[0] < 0.0)
            v[0] += 6.0;
        v[0] /= 6.0;
    }
    return push(s, v[0]) && push(s, hi ? delta / hi : 0.0) && push(s, hi);
}
