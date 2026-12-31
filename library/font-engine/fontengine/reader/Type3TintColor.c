#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <string.h>

static int named(const PsValue *value, const char *name)
{
    size_t length = strlen(name);
    return value->kind == FE_PS_NAME && value->length == length && memcmp(value->bytes, name, length) == 0;
}

int fe_type3_device_space(PsExecution *state, PsValue value)
{
    if (value.kind == FE_PS_ARRAY) {
        PsValue item;
        if (value.number_count == 2u || value.number_count == 4u)
            return fe_type3_set_cie_space(state, &value) ? 5 : -1;
        if (value.number_count != 1u || !fe_type3_readable(state, &value) ||
            !fe_type3_array_get(state, &value, 0u, &item))
            return -1;
        value = item;
    }
    return named(&value, "DeviceGray")   ? 0
           : named(&value, "DeviceRGB")  ? 1
           : named(&value, "DeviceCMYK") ? 2
                                         : -1;
}

static int colorant_name(PsExecution *state, const PsValue *value)
{
    if (value->kind == FE_PS_NAME)
        return value->length != 0u;
    return value->kind == FE_PS_STRING && value->length != 0u && fe_type3_readable(state, value);
}

static int colorant_is(PsExecution *state, const PsValue *value, const char *name)
{
    const unsigned char *bytes;
    size_t length = strlen(name);
    if (value->kind == FE_PS_NAME)
        return named(value, name);
    if (value->kind != FE_PS_STRING || value->length != length || !fe_type3_readable(state, value))
        return 0;
    bytes = fe_type3_string_data(state, value);
    return bytes != 0 && memcmp(bytes, name, length) == 0;
}

/* A composite RGB device uses the alternative space for unavailable colorants.
   All and None have special meanings even on a composite device. */
int fe_type3_set_tint_space(PsExecution *s, const PsValue *space)
{
    PsValue family, names, base, transform, name;
    PsGraphicsState *g = &s->state;
    uint32_t count, i;
    int kind, separation;
    double components[4] = {0, 0, 0, 0};
    if (space->kind != FE_PS_ARRAY || space->number_count != 4u || !fe_type3_readable(s, space) ||
        !fe_type3_array_get(s, space, 0u, &family) ||
        (!(separation = named(&family, "Separation")) && !named(&family, "DeviceN")) ||
        !fe_type3_array_get(s, space, 1u, &names) || !fe_type3_array_get(s, space, 2u, &base) ||
        !fe_type3_array_get(s, space, 3u, &transform))
        return 0;
    if (separation) {
        if (!colorant_name(s, &names))
            return 0;
        count = 1u;
    } else {
        if (names.kind != FE_PS_ARRAY || !fe_type3_readable(s, &names) || !names.number_count ||
            names.number_count > FE_PS_COLOR_COMPONENTS)
            return 0;
        count = names.number_count;
        for (i = 0u; i < count; ++i)
            if (!fe_type3_array_get(s, &names, i, &name) || !colorant_name(s, &name) ||
                colorant_is(s, &name, "All") || colorant_is(s, &name, "None"))
                return 0;
    }
    if (separation && (colorant_is(s, &names, "None") || colorant_is(s, &names, "All")))
        kind = 0;
    else if (!fe_type3_is_procedure(&transform) || (kind = fe_type3_device_space(s, base)) < 0)
        return 0;
    g->color_space = 4u;
    g->tint_space = *space;
    g->tint_count = count;
    g->tint_base = (uint32_t)kind;
    g->no_paint = separation && colorant_is(s, &names, "None");
    g->special_colorant = g->no_paint || (separation && colorant_is(s, &names, "All"));
    for (i = 0u; i < count; ++i)
        g->tints[i] = 1.0;
    if (!fe_type3_tint_color(s, g, g->tints, g->color, components, 0u))
        return 0;
    memcpy(g->color_components, components, sizeof(components));
    return 1;
}

int fe_type3_tint_color(PsExecution *s, const PsGraphicsState *g, const double *tints, double rgb[3],
                         double components[4], uint32_t depth)
{
    PsValue transform, value;
    uint32_t i, old_count = s->stack_count;
    uint32_t count = g->tint_base == 5u ? g->cie_count :
                     g->tint_base == 0u ? 1u : g->tint_base == 1u ? 3u : 4u;
    int ok;
    if (depth > 24u || !fe_type3_array_get(s, &g->tint_space, 3u, &transform))
        return 0;
    if (g->special_colorant) {
        for (i = 0u; i < 3u; ++i)
            rgb[i] = 1.0 - tints[0];
        memset(components, 0, 4u * sizeof(double));
        return 1;
    }
    if (s->color_transform_active || old_count + g->tint_count > 256u)
        return 0;
    memset(&value, 0, sizeof(value));
    value.kind = FE_PS_NUMBER;
    value.real = 1;
    for (i = 0u; i < g->tint_count; ++i) {
        value.number = tints[i];
        s->stack[s->stack_count++] = value;
    }
    s->color_transform_active = 1;
    ok = fe_type3_run_value(s, &transform, depth + 1u);
    s->color_transform_active = 0;
    if (!ok || s->control || s->stack_count != old_count + count)
        return 0;
    for (i = 0u; i < count; ++i) {
        value = s->stack[old_count + i];
        if (value.kind != FE_PS_NUMBER || !isfinite(value.number))
            return 0;
        components[i] = g->tint_base == 5u ?
                        fmax(g->cie_range[2u * i], fmin(g->cie_range[2u * i + 1u], value.number)) :
                        fmax(0.0, fmin(1.0, value.number));
    }
    s->stack_count = old_count;
    if (g->tint_base == 5u)
        return fe_type3_cie_color(s, g, components, rgb, depth + 1u);
    for (i = 0u; i < 3u; ++i)
        rgb[i] = count == 1u   ? components[0]
                 : count == 3u ? components[i]
                               : 1.0 - fmin(1.0, components[i] + components[3]);
    return 1;
}
