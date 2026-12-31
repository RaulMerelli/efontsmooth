#include "fontengine/reader/SfntTrueTypeHintRound.h"

#include <math.h>

double fe_sfnt_truetype_hint_round(double value, int mode, int custom, double period, double phase,
                                    double threshold)
{
    double magnitude, rounded;
    if (mode == 5 && !custom)
        return value;
    magnitude = fabs(value);
    if (custom) {
        rounded = floor((magnitude - phase + threshold) / period) * period + phase;
        if (rounded < 0.0)
            rounded = phase;
        return value < 0.0 ? -rounded : rounded;
    }
    if (mode == 1)
        rounded = floor(magnitude / 64.0) * 64.0 + 32.0;
    else if (mode == 2)
        rounded = floor(magnitude / 32.0 + 0.5) * 32.0;
    else if (mode == 3)
        rounded = floor(magnitude / 64.0) * 64.0;
    else if (mode == 4)
        rounded = ceil(magnitude / 64.0) * 64.0;
    else
        rounded = floor(magnitude / 64.0 + 0.5) * 64.0;
    return value < 0.0 ? -rounded : rounded;
}

int fe_sfnt_truetype_hint_round_parameters(int32_t selector, double grid_period, double *period,
                                            double *phase, double *threshold)
{
    uint32_t value = (uint32_t)selector & 0xffu;
    uint32_t period_code = (value >> 6) & 3u;
    uint32_t phase_code = (value >> 4) & 3u;
    uint32_t threshold_code = value & 15u;
    if (period_code == 3u || period == 0 || phase == 0 || threshold == 0 || !(grid_period > 0.0))
        return 0;
    *period = grid_period * (period_code == 0u ? 0.5 : period_code == 1u ? 1.0 : 2.0);
    *phase = *period * (double)phase_code / 4.0;
    *threshold = threshold_code == 0u ? *period - 1.0 : *period * ((double)threshold_code - 4.0) / 8.0;
    return 1;
}
