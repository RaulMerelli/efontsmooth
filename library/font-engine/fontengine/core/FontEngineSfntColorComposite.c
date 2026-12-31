#include "fontengine/core/FontEngineSfntColorComposite.h"

#include <math.h>

static double color_clamp(double value)
{
    if (value < 0.0)
        return 0.0;
    if (value > 1.0)
        return 1.0;
    return value;
}

static double color_linear(unsigned char value)
{
    double channel = (double)value / 255.0;
    if (channel <= 0.04045)
        return channel / 12.92;
    return pow((channel + 0.055) / 1.055, 2.4);
}

static unsigned char color_srgb(double value)
{
    double channel = color_clamp(value);
    double encoded;
    if (channel <= 0.0031308)
        encoded = channel * 12.92;
    else
        encoded = 1.055 * pow(channel, 1.0 / 2.4) - 0.055;
    return (unsigned char)(color_clamp(encoded) * 255.0 + 0.5);
}

static double color_luminosity(const double color[3])
{
    return color[0] * 0.3 + color[1] * 0.59 + color[2] * 0.11;
}

static double color_saturation(const double color[3])
{
    double minimum = fmin(color[0], fmin(color[1], color[2]));
    double maximum = fmax(color[0], fmax(color[1], color[2]));
    return maximum - minimum;
}

static void color_clip(double color[3])
{
    double luminosity = color_luminosity(color);
    double minimum = fmin(color[0], fmin(color[1], color[2]));
    double maximum = fmax(color[0], fmax(color[1], color[2]));
    uint32_t index;
    if (minimum < 0.0 && luminosity != minimum)
        for (index = 0u; index < 3u; ++index)
            color[index] = luminosity + (color[index] - luminosity) * luminosity / (luminosity - minimum);
    if (maximum > 1.0 && maximum != luminosity)
        for (index = 0u; index < 3u; ++index)
            color[index] =
                luminosity + (color[index] - luminosity) * (1.0 - luminosity) / (maximum - luminosity);
    for (index = 0u; index < 3u; ++index)
        color[index] = color_clamp(color[index]);
}

static void color_set_luminosity(double color[3], double luminosity)
{
    double delta = luminosity - color_luminosity(color);
    uint32_t index;
    for (index = 0u; index < 3u; ++index)
        color[index] += delta;
    color_clip(color);
}

static void color_set_saturation(double color[3], double saturation)
{
    uint32_t order[3] = {0u, 1u, 2u};
    uint32_t outer, inner;
    for (outer = 0u; outer < 2u; ++outer)
        for (inner = outer + 1u; inner < 3u; ++inner)
            if (color[order[outer]] > color[order[inner]]) {
                uint32_t swap = order[outer];
                order[outer] = order[inner];
                order[inner] = swap;
            }
    if (color[order[2]] > color[order[0]]) {
        color[order[1]] =
            (color[order[1]] - color[order[0]]) * saturation / (color[order[2]] - color[order[0]]);
        color[order[2]] = saturation;
    } else {
        color[order[1]] = 0.0;
        color[order[2]] = 0.0;
    }
    color[order[0]] = 0.0;
}

static double color_blend_channel(uint32_t mode, double backdrop, double source)
{
    double value;
    switch (mode) {
    case 13u:
        return backdrop + source - backdrop * source;
    case 14u:
        return backdrop <= 0.5 ? 2.0 * backdrop * source : 1.0 - 2.0 * (1.0 - backdrop) * (1.0 - source);
    case 15u:
        return fmin(backdrop, source);
    case 16u:
        return fmax(backdrop, source);
    case 17u:
        return backdrop <= 0.0 ? 0.0 : source >= 1.0 ? 1.0 : fmin(1.0, backdrop / (1.0 - source));
    case 18u:
        return backdrop >= 1.0 ? 1.0 : source <= 0.0 ? 0.0 : 1.0 - fmin(1.0, (1.0 - backdrop) / source);
    case 19u:
        return source <= 0.5 ? 2.0 * backdrop * source : 1.0 - 2.0 * (1.0 - backdrop) * (1.0 - source);
    case 20u:
        if (source <= 0.5)
            return backdrop - (1.0 - 2.0 * source) * backdrop * (1.0 - backdrop);
        value = backdrop <= 0.25 ? ((16.0 * backdrop - 12.0) * backdrop + 4.0) * backdrop : sqrt(backdrop);
        return backdrop + (2.0 * source - 1.0) * (value - backdrop);
    case 21u:
        return fabs(backdrop - source);
    case 22u:
        return backdrop + source - 2.0 * backdrop * source;
    case 23u:
        return backdrop * source;
    default:
        return source;
    }
}

static void color_blend_nonseparable(uint32_t mode, const double source[3], const double backdrop[3],
                                     double result[3])
{
    uint32_t index;
    double source_saturation = color_saturation(source);
    double backdrop_saturation = color_saturation(backdrop);
    if (mode == 24u || mode == 25u) {
        for (index = 0u; index < 3u; ++index)
            result[index] = mode == 24u ? source[index] : backdrop[index];
        color_set_saturation(result, mode == 24u ? backdrop_saturation : source_saturation);
        color_set_luminosity(result, color_luminosity(backdrop));
    } else if (mode == 26u) {
        for (index = 0u; index < 3u; ++index)
            result[index] = source[index];
        color_set_luminosity(result, color_luminosity(backdrop));
    } else {
        for (index = 0u; index < 3u; ++index)
            result[index] = backdrop[index];
        color_set_luminosity(result, color_luminosity(source));
    }
}

void font_engine_sfnt_color_composite(unsigned char *source, const unsigned char *backdrop, uint32_t mode)
{
    double source_color[3];
    double backdrop_color[3];
    double source_alpha;
    double backdrop_alpha;
    double result_alpha;
    double result_premultiplied[3];
    double source_factor = 1.0;
    double backdrop_factor = 0.0;
    uint32_t channel;
    if (source == 0 || backdrop == 0)
        return;
    if (mode > 27u)
        mode = 0u;
    source_alpha = (double)source[3] / 255.0;
    backdrop_alpha = (double)backdrop[3] / 255.0;
    for (channel = 0u; channel < 3u; ++channel) {
        source_color[channel] = color_linear(source[channel]);
        backdrop_color[channel] = color_linear(backdrop[channel]);
    }
    if (mode <= 12u) {
        switch (mode) {
        case 0u:
            source_factor = 0.0;
            backdrop_factor = 0.0;
            result_alpha = 0.0;
            break;
        case 1u:
            source_factor = 1.0;
            backdrop_factor = 0.0;
            result_alpha = source_alpha;
            break;
        case 2u:
            source_factor = 0.0;
            backdrop_factor = 1.0;
            result_alpha = backdrop_alpha;
            break;
        case 3u:
            source_factor = 1.0;
            backdrop_factor = 1.0 - source_alpha;
            result_alpha = source_alpha + backdrop_alpha * backdrop_factor;
            break;
        case 4u:
            source_factor = 1.0 - backdrop_alpha;
            backdrop_factor = 1.0;
            result_alpha = backdrop_alpha + source_alpha * source_factor;
            break;
        case 5u:
            source_factor = backdrop_alpha;
            backdrop_factor = 0.0;
            result_alpha = source_alpha * backdrop_alpha;
            break;
        case 6u:
            source_factor = 0.0;
            backdrop_factor = source_alpha;
            result_alpha = source_alpha * backdrop_alpha;
            break;
        case 7u:
            source_factor = 1.0 - backdrop_alpha;
            backdrop_factor = 0.0;
            result_alpha = source_alpha * source_factor;
            break;
        case 8u:
            source_factor = 0.0;
            backdrop_factor = 1.0 - source_alpha;
            result_alpha = backdrop_alpha * backdrop_factor;
            break;
        case 9u:
            source_factor = backdrop_alpha;
            backdrop_factor = 1.0 - source_alpha;
            result_alpha = backdrop_alpha;
            break;
        case 10u:
            source_factor = 1.0 - backdrop_alpha;
            backdrop_factor = source_alpha;
            result_alpha = source_alpha;
            break;
        case 11u:
            source_factor = 1.0 - backdrop_alpha;
            backdrop_factor = 1.0 - source_alpha;
            result_alpha = source_alpha * source_factor + backdrop_alpha * backdrop_factor;
            break;
        default:
            result_alpha = fmin(1.0, source_alpha + backdrop_alpha);
            for (channel = 0u; channel < 3u; ++channel)
                result_premultiplied[channel] = fmin(1.0, source_color[channel] * source_alpha +
                                                              backdrop_color[channel] * backdrop_alpha);
            goto write_result;
        }
        for (channel = 0u; channel < 3u; ++channel)
            result_premultiplied[channel] = source_color[channel] * source_alpha * source_factor +
                                            backdrop_color[channel] * backdrop_alpha * backdrop_factor;
    } else {
        double blend[3];
        if (mode <= 23u) {
            for (channel = 0u; channel < 3u; ++channel)
                blend[channel] = color_blend_channel(mode, backdrop_color[channel], source_color[channel]);
        } else {
            color_blend_nonseparable(mode, source_color, backdrop_color, blend);
        }
        result_alpha = source_alpha + backdrop_alpha - source_alpha * backdrop_alpha;
        for (channel = 0u; channel < 3u; ++channel)
            result_premultiplied[channel] = source_color[channel] * source_alpha * (1.0 - backdrop_alpha) +
                                            backdrop_color[channel] * backdrop_alpha * (1.0 - source_alpha) +
                                            blend[channel] * source_alpha * backdrop_alpha;
    }
write_result:
    if (result_alpha <= 0.0) {
        source[0] = source[1] = source[2] = source[3] = 0u;
        return;
    }
    for (channel = 0u; channel < 3u; ++channel)
        source[channel] = color_srgb(result_premultiplied[channel] / result_alpha);
    source[3] = (unsigned char)(color_clamp(result_alpha) * 255.0 + 0.5);
}
