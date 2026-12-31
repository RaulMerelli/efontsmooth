#ifndef FONT_ENGINE_SFNT_COLOR_VARIATION_H
#define FONT_ENGINE_SFNT_COLOR_VARIATION_H

#include "fontengine/reader/SfntVariation.h"

FontEngineStatus font_engine_colr_var_coordinate(const unsigned char *colr, uint32_t colr_length,
                                                        const SfntHvar *variation_store,
                                                        uint32_t var_index_base, uint32_t sequence_index,
                                                        int32_t base_value, double *out_value);

FontEngineStatus font_engine_colr_var_value(const unsigned char *colr, uint32_t colr_length,
                                                   const SfntHvar *variation_store,
                                                   uint32_t var_index_base, uint32_t sequence_index,
                                                   int32_t base_value, int32_t minimum, int32_t maximum,
                                                   int32_t *out_value);
#endif
