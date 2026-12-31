#ifndef FE_SFNT_TRUETYPE_HINT_ROUND_H
#define FE_SFNT_TRUETYPE_HINT_ROUND_H

#include <stdint.h>

double fe_sfnt_truetype_hint_round(double value, int mode, int custom, double period, double phase,
                                    double threshold);
int fe_sfnt_truetype_hint_round_parameters(int32_t selector, double grid_period, double *period,
                                            double *phase, double *threshold);

#endif
