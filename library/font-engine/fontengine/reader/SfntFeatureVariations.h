#ifndef FE_SFNT_FEATURE_VARIATIONS_H
#define FE_SFNT_FEATURE_VARIATIONS_H

#include "fontengine/abi/FontEngineTypes.h"

FontEngineStatus fe_sfnt_feature_variations_select(const unsigned char *bytes, uint32_t length,
                                                       uint32_t variations, const double *coordinates,
                                                       uint16_t coordinate_count, uint32_t *out_substitution);
FontEngineStatus fe_sfnt_feature_variation_alternate(const unsigned char *bytes, uint32_t length,
                                                         uint32_t substitution, uint16_t feature_index,
                                                         uint16_t feature_count, uint32_t *out_feature);

#endif
