#include "fontengine/reader/Type3FontInternal.h"

#include <math.h>
#include <string.h>

static int name_is(const PsValue *value, const char *name)
{
    size_t length = strlen(name);
    return value->kind == FE_PS_NAME && value->length == length && memcmp(value->bytes, name, length) == 0;
}

static int base_space(PsExecution *state, PsValue value)
{
    if (value.kind == FE_PS_ARRAY) {
        PsValue item;
        if (value.number_count == 4u) {
            if (!fe_type3_set_tint_space(state, &value))
                return -1;
            return 4;
        }
        if (value.number_count == 2u)
            return fe_type3_set_cie_space(state, &value) ? 5 : -1;
        if (value.number_count != 1u || !fe_type3_readable(state, &value) ||
            !fe_type3_array_get(state, &value, 0u, &item))
            return -1;
        value = item;
    }
    return name_is(&value, "DeviceGray")   ? 0
           : name_is(&value, "DeviceRGB")  ? 1
           : name_is(&value, "DeviceCMYK") ? 2
                                           : -1;
}

int fe_type3_indexed_color(PsExecution *state, const PsGraphicsState *g, double index, double rgb[3],
                            uint32_t depth)
{
    PsValue lookup, value;
    double components[4] = {0, 0, 0, 0}, values[FE_PS_COLOR_COMPONENTS];
    uint32_t count = g->indexed_base == 4u ? g->tint_count :
                     g->indexed_base == 5u ? g->cie_count :
                     g->indexed_base == 0u ? 1u : g->indexed_base == 1u ? 3u : 4u;
    uint32_t i, entry;
    if (depth > 24u || !isfinite(index) || !fe_type3_array_get(state, &g->indexed_space, 3u, &lookup))
        return 0;
    entry = index <= 0.0 ? 0u : index >= g->indexed_high ? g->indexed_high : (uint32_t)floor(index + 0.5);
    if (lookup.kind == FE_PS_STRING) {
        const unsigned char *bytes = fe_type3_string_data(state, &lookup);
        if (!bytes || !fe_type3_readable(state, &lookup) || lookup.length != (g->indexed_high + 1u) * count)
            return 0;
        for (i = 0u; i < count; ++i) {
            double x = bytes[entry * count + i] / 255.0;
            values[i] = g->indexed_base == 5u ?
                fmax(g->cie_range[2u * i], fmin(g->cie_range[2u * i + 1u], x)) : x;
        }
    } else {
        uint32_t old_count = state->stack_count;
        int ok;
        if (state->color_transform_active || !fe_type3_is_procedure(&lookup) || old_count + count > 256u)
            return 0;
        memset(&value, 0, sizeof(value));
        value.kind = FE_PS_NUMBER;
        value.number = entry;
        state->stack[state->stack_count++] = value;
        state->color_transform_active = 1;
        ok = fe_type3_run_value(state, &lookup, depth + 1u);
        state->color_transform_active = 0;
        if (!ok || state->control || state->stack_count != old_count + count)
            return 0;
        for (i = 0u; i < count; ++i) {
            value = state->stack[old_count + i];
            if (value.kind != FE_PS_NUMBER || !isfinite(value.number))
                return 0;
            values[i] = g->indexed_base == 5u ?
                fmax(g->cie_range[2u * i], fmin(g->cie_range[2u * i + 1u], value.number)) :
                fmax(0.0, fmin(1.0, value.number));
        }
        state->stack_count = old_count;
    }
    if (g->indexed_base == 4u) {
        if (!fe_type3_tint_color(state, g, values, rgb, components, depth + 1u))
            return 0;
    } else if (g->indexed_base == 5u) {
        memcpy(components, values, count * sizeof(double));
        if (!fe_type3_cie_color(state, g, values, rgb, depth + 1u))
            return 0;
    } else {
        memcpy(components, values, count * sizeof(double));
        for (i = 0u; i < 3u; ++i)
            rgb[i] = count == 1u   ? components[0]
                     : count == 3u ? components[i]
                                   : 1.0 - fmin(1.0, components[i] + components[3]);
    }
    if (g == &state->state)
        memcpy(state->state.color_components, components, sizeof(components));
    return 1;
}

int fe_type3_set_indexed_space(PsExecution *state, const PsValue *space)
{
    PsValue family, base, high, lookup;
    PsGraphicsState *g = &state->state;
    int kind;
    uint32_t count;
    if (space->kind != FE_PS_ARRAY || space->number_count != 4u || !fe_type3_readable(state, space) ||
        !fe_type3_array_get(state, space, 0u, &family) || !name_is(&family, "Indexed") ||
        !fe_type3_array_get(state, space, 1u, &base) || (kind = base_space(state, base)) < 0 ||
        !fe_type3_array_get(state, space, 2u, &high) || high.kind != FE_PS_NUMBER || high.real ||
        high.number < 0.0 || high.number > 4095.0 || floor(high.number) != high.number ||
        !fe_type3_array_get(state, space, 3u, &lookup))
        return 0;
    count = kind == 4 ? g->tint_count : kind == 5 ? g->cie_count : kind == 0 ? 1u : kind == 1 ? 3u : 4u;
    if (lookup.kind == FE_PS_STRING) {
        if (!fe_type3_readable(state, &lookup) || lookup.length != ((uint32_t)high.number + 1u) * count)
            return 0;
    } else if (!fe_type3_is_procedure(&lookup))
        return 0;
    g->color_space = 3u;
    g->indexed_base = (uint32_t)kind;
    g->indexed_high = (uint32_t)high.number;
    g->indexed_space = *space;
    g->color_index = 0.0;
    return fe_type3_indexed_color(state, g, 0.0, g->color, 0u);
}
