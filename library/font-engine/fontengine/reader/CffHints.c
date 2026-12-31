#include "fontengine/reader/CffOutlineInternal.h"

#include <math.h>
#include <string.h>

int fe_cff_record_stems(CffVm *vm, int vertical)
{
    uint32_t i;
    double previous = 0.0;
    uint32_t count;
    if (vm == 0 || (vm->stack_count & 1u) != 0u)
        return 0;
    count = vm->stack_count / 2u;
    if (vm->stems > CFF_HINT_LIMIT || count > CFF_HINT_LIMIT - vm->stems)
        return 0;
    if (vm->hints == 0) {
        vm->stems += count;
        vm->stack_count = 0u;
        return 1;
    }
    for (i = 0u; i < count; ++i) {
        double start = previous + vm->stack[i * 2u];
        double width = vm->stack[i * 2u + 1u];
        CffStemHint *hint = &vm->hints->stems[vm->stems++];
        previous = start + width;
        hint->vertical = (unsigned char)(vertical != 0);
        hint->active = 1u;
        hint->edge = 0u;
        if (width == -21.0) {
            hint->low = hint->high = start + width;
            hint->edge = 1u;
        } else if (width == -20.0) {
            hint->low = hint->high = start;
            hint->edge = 2u;
        } else {
            hint->low = start;
            hint->high = start + width;
        }
    }
    vm->stack_count = 0u;
    fe_cff_hint_rebuild(vm);
    return 1;
}

int fe_cff_consume_mask(CffVm *vm, const unsigned char *bytes, uint32_t length,
                         uint32_t *position, unsigned char op)
{
    uint32_t mask_bytes, i;
    if (vm == 0 || bytes == 0 || position == 0 || *position > length ||
        (vm->stack_count & 1u) != 0u || !fe_cff_record_stems(vm, 1) || vm->stems == 0u)
        return 0;
    mask_bytes = (vm->stems + 7u) / 8u;
    if (mask_bytes > length - *position)
        return 0;
    if ((vm->stems & 7u) != 0u) {
        unsigned int unused = (1u << (8u - (vm->stems & 7u))) - 1u;
        if (((unsigned int)bytes[*position + mask_bytes - 1u] & unused) != 0u)
            return 0;
    }
    if (op == 20u && vm->hints != 0) {
        CffHintState *state = vm->hints;
        if (state->counter_count >= CFF_HINT_LIMIT)
            return 0;
        memset(state->counter_masks[state->counter_count], 0, sizeof(state->counter_masks[0]));
        memcpy(state->counter_masks[state->counter_count++], bytes + *position, mask_bytes);
        fe_cff_hint_rebuild(vm);
    } else if (op == 19u && vm->hints != 0) {
        for (i = 0u; i < vm->stems; ++i)
            vm->hints->stems[i].active = (unsigned char)((bytes[*position + i / 8u] >> (7u - i % 8u)) & 1u);
        fe_cff_hint_rebuild(vm);
    }
    *position += mask_bytes;
    return 1;
}

static double pixel_round(double value)
{
    return floor(value + 0.5);
}

/* Flex depth is measured in the device axis perpendicular to the dominant
 * direction. Unhinted outlines retain the original curves. */
int fe_cff_flex_is_flat(const CffVm *vm, const double delta[12], double depth)
{
    double x = 0.0, y = 0.0, join_x = 0.0, join_y = 0.0, control_x = 0.0, control_y = 0.0;
    double scale, distance;
    int i, horizontal;
    if (vm->hints == 0 || !vm->hints->enabled || !(depth > 0.0))
        return 0;
    scale = vm->hints->ppem / vm->hints->units_per_em;
    if (!(scale > 0.0))
        return 0;
    for (i = 0; i < 6; i += 2) {
        join_x += delta[i];
        join_y += delta[i + 1];
    }
    for (i = 0; i < 10; i += 2) {
        control_x += delta[i];
        control_y += delta[i + 1];
    }
    x = control_x + delta[10];
    y = control_y + delta[11];
    horizontal = fabs(control_x) > fabs(control_y);
    if (horizontal) {
        if (x == 0.0) return 0;
        distance = fabs(join_y - join_x * y / x) * (vm->transform ? vm->matrix.v[3] : 1.0);
    } else {
        if (y == 0.0) return 0;
        distance = fabs(join_x - join_y * x / y) * (vm->transform ? vm->matrix.v[0] : 1.0);
    }
    return distance * scale < depth / 100.0;
}

static void add_anchor(CffHintState *state, int axis, double design, double fitted)
{
    uint32_t count = state->anchor_count[axis], i;
    CffHintAnchor *anchors = state->anchors[axis];
    if (count >= CFF_HINT_LIMIT * 2u)
        return;
    for (i = 0u; i < count && anchors[i].design < design; ++i) {}
    if (i < count && anchors[i].design == design)
        return;
    memmove(anchors + i + 1u, anchors + i, (count - i) * sizeof(*anchors));
    anchors[i].design = design;
    anchors[i].fitted = fitted;
    state->anchor_count[axis] = count + 1u;
}

static CffHintAnchor *find_anchor(CffHintState *state, int axis, double design)
{
    uint32_t i;
    for (i = 0u; i < state->anchor_count[axis]; ++i)
        if (state->anchors[axis][i].design == design)
            return &state->anchors[axis][i];
    return 0;
}

/* Preserve the relative widths of the counters within each declared group.
 * Keep its outer stems and blue zones fixed. Earlier groups take priority. */
static void fit_counters(CffVm *vm, double scale)
{
    CffHintState *state = vm->hints;
    unsigned char used[CFF_HINT_LIMIT];
    uint32_t group;
    memset(used, 0, sizeof(used));
    for (group = 0u; group < state->counter_count; ++group) {
        int axis;
        for (axis = 0; axis < 2; ++axis) {
            uint32_t indices[CFF_HINT_LIMIT], count = 0u, i;
            double low[CFF_HINT_LIMIT], high[CFF_HINT_LIMIT], widths[CFF_HINT_LIMIT];
            double original_gaps = 0.0, fitted_gaps, remaining, position;
            int valid = 1;
            for (i = 0u; i < vm->stems; ++i) {
                const CffStemHint *stem = &state->stems[i];
                uint32_t j;
                if (!(state->counter_masks[group][i / 8u] & (0x80u >> (i % 8u))) ||
                    !stem->active || (stem->vertical ? 0 : 1) != axis || stem->edge || stem->high <= stem->low)
                    continue;
                if (used[i]) { valid = 0; break; }
                for (j = count; j > 0u && state->stems[indices[j - 1u]].low > stem->low; --j)
                    indices[j] = indices[j - 1u];
                indices[j] = i;
                ++count;
            }
            if (!valid || count < 2u) continue;
            if (count == 2u) {
                for (i = 0u; i < count; ++i) used[indices[i]] = 1u;
                continue;
            }
            for (i = 0u; i < count; ++i) {
                const CffStemHint *stem = &state->stems[indices[i]];
                CffHintAnchor *a, *b;
                double factor = vm->transform ? vm->matrix.v[axis == 0 ? 0 : 3] : 1.0;
                double offset = vm->transform ? vm->matrix.v[axis == 0 ? 4 : 5] : 0.0;
                double design_low = stem->low * factor + offset, design_high = stem->high * factor + offset;
                int blue_low = 0, blue_high = 0;
                a = find_anchor(state, axis, design_low);
                b = find_anchor(state, axis, design_high);
                if (axis == 1) {
                    fe_cff_hint_blue(&state->private_dict, design_low, 0, scale, &blue_low);
                    fe_cff_hint_blue(&state->private_dict, design_high, 1, scale, &blue_high);
                }
                if (a == 0 || b == 0 || (i > 0u && stem->low <= state->stems[indices[i - 1u]].high) ||
                    (i > 0u && i + 1u < count && (blue_low || blue_high))) { valid = 0; break; }
                low[i] = a->fitted * scale;
                high[i] = b->fitted * scale;
                widths[i] = high[i] - low[i];
                if (widths[i] <= 0.0) { valid = 0; break; }
                if (i > 0u) original_gaps += (stem->low - state->stems[indices[i - 1u]].high) * factor * scale;
            }
            if (!valid || !(original_gaps > 0.0)) continue;
            fitted_gaps = high[count - 1u] - low[0];
            for (i = 0u; i < count; ++i) fitted_gaps -= widths[i];
            if (fitted_gaps < (double)(count - 1u)) continue;
            position = high[0];
            remaining = fitted_gaps;
            for (i = 1u; i + 1u < count; ++i) {
                const CffStemHint *stem = &state->stems[indices[i]];
                const CffStemHint *previous = &state->stems[indices[i - 1u]];
                double factor = vm->transform ? vm->matrix.v[axis == 0 ? 0 : 3] : 1.0;
                double offset = vm->transform ? vm->matrix.v[axis == 0 ? 4 : 5] : 0.0;
                double gap = pixel_round((stem->low - previous->high) * factor * scale * fitted_gaps / original_gaps);
                double maximum = remaining - (double)(count - 1u - i);
                double next;
                CffHintAnchor *a = find_anchor(state, axis, stem->low * factor + offset);
                CffHintAnchor *b = find_anchor(state, axis, stem->high * factor + offset);
                if (gap < 1.0) gap = 1.0;
                if (gap > maximum) gap = maximum;
                next = position + gap;
                remaining -= gap;
                a->fitted = next / scale;
                b->fitted = (next + widths[i]) / scale;
                position = next + widths[i];
            }
            for (i = 0u; i < count; ++i) used[indices[i]] = 1u;
        }
    }
}

void fe_cff_hint_rebuild(CffVm *vm)
{
    CffHintState *state = vm->hints;
    double scale;
    uint32_t i;
    if (state == 0 || !state->enabled)
        return;
    state->anchor_count[0] = state->anchor_count[1] = 0u;
    scale = state->ppem / state->units_per_em;
    for (i = 0u; i < vm->stems; ++i) {
        const CffStemHint *stem = &state->stems[i];
        int axis = stem->vertical ? 0 : 1;
        double factor = vm->transform ? vm->matrix.v[axis == 0 ? 0 : 3] : 1.0;
        double offset = vm->transform ? vm->matrix.v[axis == 0 ? 4 : 5] : 0.0;
        double low, high, fitted_low, width, fitted_high, blue, blue_high = 0.0;
        int bottom_match = 0, top_match = 0;
        /* Antialiased rendering retains horizontal subpixel positions. */
        if (!stem->active || (axis == (state->swap_hint_axes ? 1 : 0) &&
                              !(state->flags & FONT_ENGINE_RENDER_MONOCHROME)))
            continue;
        low = stem->low * factor + offset;
        high = stem->high * factor + offset;
        if (high < low || !(scale > 0.0))
            continue;
        fitted_low = low * scale;
        if (axis == 1)
            blue = fe_cff_hint_blue(&state->private_dict, low, stem->edge == 2u, scale, &bottom_match);
        if (stem->edge || high == low) {
            fitted_low = bottom_match ? blue * scale : pixel_round(fitted_low);
            add_anchor(state, axis, low, fitted_low / scale);
            continue;
        }
        /* Nearby standard widths share a pixel width at small sizes.
         * Otherwise preserve the design width while translating the pair. */
        width = (high - low) * scale;
        {
            int matched;
            double design_width = (high - low) / factor;
            double snapped = fe_cff_hint_width(&state->private_dict, axis, design_width,
                                                 scale * factor, &matched);
            if (matched && snapped > 0.0) {
                double fitted_width = pixel_round(snapped * factor * scale);
                width = fitted_width < 1.0 ? 1.0 : fitted_width;
            }
        }
        fitted_high = fitted_low + width;
        if (axis == 1) {
            blue_high = fe_cff_hint_blue(&state->private_dict, high, 1, scale, &top_match);
            if (bottom_match)
                fitted_low = fe_cff_hint_blue(&state->private_dict, low, 0, scale, &bottom_match) * scale;
            if (top_match && !bottom_match)
                fitted_low = blue_high * scale - width;
        }
        if (!bottom_match && !top_match) {
            double low_move = pixel_round(fitted_low) - fitted_low;
            double high_move = pixel_round(fitted_high) - fitted_high;
            fitted_low += fabs(low_move) < fabs(high_move) ? low_move : high_move;
        }
        fitted_high = top_match && bottom_match ? blue_high * scale : fitted_low + width;
        add_anchor(state, axis, low, fitted_low / scale);
        add_anchor(state, axis, high, fitted_high / scale);
    }
    if (state->counter_count != 0u && scale > 0.0)
        fit_counters(vm, scale);
}

double fe_cff_hint_coordinate(const CffVm *vm, double coordinate, int vertical)
{
    const CffHintState *state = vm->hints;
    int axis = vertical ? 0 : 1;
    const CffHintAnchor *anchors;
    uint32_t count, i;
    if (state == 0 || !state->enabled)
        return coordinate;
    anchors = state->anchors[axis];
    count = state->anchor_count[axis];
    if (count == 0u)
        return coordinate;
    if (coordinate <= anchors[0].design)
        return coordinate + anchors[0].fitted - anchors[0].design;
    for (i = 1u; i < count; ++i) {
        if (coordinate <= anchors[i].design) {
            double t = (coordinate - anchors[i - 1u].design) / (anchors[i].design - anchors[i - 1u].design);
            return anchors[i - 1u].fitted + t * (anchors[i].fitted - anchors[i - 1u].fitted);
        }
    }
    return coordinate + anchors[count - 1u].fitted - anchors[count - 1u].design;
}
