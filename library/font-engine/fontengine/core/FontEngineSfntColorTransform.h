#ifndef FONT_ENGINE_SFNT_COLOR_TRANSFORM_H
#define FONT_ENGINE_SFNT_COLOR_TRANSFORM_H

#include "fontengine/reader/SfntVariation.h"

FontEngineStatus font_engine_colr_transform_parse(const unsigned char *colr, uint32_t colr_length,
                                                         const SfntHvar *variation_store,
                                                         uint32_t paint_offset, uint32_t *out_child_offset,
                                                         double matrix[6]);

#endif
