#include "fontengine/reader/CffOutlineInternal.h"

#include <math.h>
#include <string.h>

void fe_cff_hint_private_init(CffHintPrivate *hints)
{
    memset(hints, 0, sizeof(*hints));
    hints->blue_scale = 0.039625;
    hints->blue_shift = 7.0;
    hints->blue_fuzz = 1.0;
}

/* Alignment zones are compared with transformed outline coordinates. */
void fe_cff_hint_transform_zones(CffHintPrivate *hints, double scale, double offset)
{
    uint32_t i;
    for (i = 0u; i < hints->zone_count * 2u; ++i)
        hints->zones[i] = hints->zones[i] * scale + offset;
    for (i = 0u; i < hints->family_count * 2u; ++i)
        hints->family_zones[i] = hints->family_zones[i] * scale + offset;
    hints->blue_fuzz *= scale;
    hints->blue_shift *= scale;
    hints->blue_scale /= scale;
}

void fe_cff_hint_private_read(CffHintPrivate *hints, unsigned int op, unsigned int escape,
                               const double *values, uint32_t count)
{
    uint32_t i;
    double value = 0.0;
    if (hints == 0 || values == 0)
        return;
    if ((op == 6u || op == 7u) && count % 2u == 0u) {
        for (i = 0u; i + 1u < count && hints->zone_count < 12u; i += 2u) {
            uint32_t zone = hints->zone_count++;
            value += values[i];
            hints->zones[zone * 2u] = value;
            value += values[i + 1u];
            hints->zones[zone * 2u + 1u] = value;
            hints->zone_top[zone] = (unsigned char)(op == 6u && i != 0u);
        }
    } else if ((op == 8u || op == 9u) && count % 2u == 0u) {
        for (i = 0u; i + 1u < count && hints->family_count < 12u; i += 2u) {
            uint32_t zone = hints->family_count++;
            value += values[i];
            hints->family_zones[zone * 2u] = value;
            value += values[i + 1u];
            hints->family_zones[zone * 2u + 1u] = value;
            hints->family_top[zone] = (unsigned char)(op == 8u && i != 0u);
        }
    } else if (count == 1u && op == 10u) {
        hints->standard[1] = values[0];
    } else if (count == 1u && op == 11u) {
        hints->standard[0] = values[0];
    } else if (op == 12u) {
        if (count == 1u && escape == 9u && values[0] > 0.0)
            hints->blue_scale = values[0];
        else if (count == 1u && escape == 10u && values[0] >= 0.0)
            hints->blue_shift = values[0];
        else if (count == 1u && escape == 11u && values[0] >= 0.0)
            hints->blue_fuzz = values[0];
        else if ((escape == 12u || escape == 13u) && count <= 12u) {
            int axis = escape == 12u ? 1 : 0;
            hints->snap_count[axis] = count;
            for (i = 0u; i < count; ++i) {
                value += values[i];
                hints->snaps[axis][i] = value;
            }
        }
    }
}

double fe_cff_hint_width(const CffHintPrivate *hints, int axis, double width, double scale, int *matched)
{
    double best = width, distance = 0.5;
    uint32_t i;
    *matched = 0;
    if (hints->standard[axis] > 0.0) {
        double d = (hints->standard[axis] - width) * scale;
        if (d < 0.0) d = -d;
        if (d < distance) { best = hints->standard[axis]; distance = d; *matched = 1; }
    }
    for (i = 0u; i < hints->snap_count[axis]; ++i) {
        double d = (hints->snaps[axis][i] - width) * scale;
        if (d < 0.0) d = -d;
        if (d < distance) { best = hints->snaps[axis][i]; distance = d; *matched = 1; }
    }
    return best;
}

double fe_cff_hint_blue(const CffHintPrivate *hints, double coordinate, int top,
                         double scale, int *matched)
{
    uint32_t i;
    double blue_scale = hints->blue_scale, max_height = 0.0;
    *matched = 0;
    if (!(scale > 0.0))
        return coordinate;
    for (i = 0u; i < hints->zone_count; ++i) {
        double height = hints->zones[i * 2u + 1u] - hints->zones[i * 2u];
        if (height > max_height) max_height = height;
    }
    if (max_height > 0.0 && blue_scale > 1.0 / max_height)
        blue_scale = 1.0 / max_height;
    for (i = 0u; i < hints->zone_count; ++i) {
        double low = hints->zones[i * 2u], high = hints->zones[i * 2u + 1u];
        double flat, family_flat, delta, fitted, flat_pixel, boost, distance;
        uint32_t j;
        if ((int)hints->zone_top[i] != top || coordinate < low - hints->blue_fuzz ||
            coordinate > high + hints->blue_fuzz)
            continue;
        flat = top ? low : high;
        delta = top ? coordinate - flat : flat - coordinate;
        family_flat = flat;
        distance = 1.0 / scale;
        /* Family alignment applies only within one device pixel of this edge. */
        for (j = 0u; j < hints->family_count; ++j) {
            double candidate, difference;
            if ((int)hints->family_top[j] != top) continue;
            candidate = hints->family_zones[j * 2u + (top ? 0u : 1u)];
            difference = fabs(candidate - flat);
            if (difference < distance) {
                family_flat = candidate;
                distance = difference;
            }
        }
        *matched = 1;
        /* At small sizes, move the flat edge toward the outside before rounding. */
        boost = blue_scale > scale ? 0.6 * (1.0 - scale / blue_scale) : 0.0;
        if (boost > 0.49999) boost = 0.49999;
        flat_pixel = floor(family_flat * scale + (top ? boost : -boost) + 0.5);
        if (scale < blue_scale)
            fitted = flat_pixel;
        else {
            fitted = floor((coordinate + family_flat - flat) * scale + 0.5);
            if (delta >= hints->blue_shift) {
                if (top && fitted < flat_pixel + 1.0) fitted = flat_pixel + 1.0;
                if (!top && fitted > flat_pixel - 1.0) fitted = flat_pixel - 1.0;
            }
        }
        return fitted / scale;
    }
    return coordinate;
}
