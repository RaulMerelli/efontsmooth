#ifndef FONT_ENGINE_SFNT_COLOR_V1_BOUNDS_H
#define FONT_ENGINE_SFNT_COLOR_V1_BOUNDS_H

#include "fontengine/core/FontEngineSfntColorV1Paint.h"

FontEngineStatus font_engine_colr_v1_bounds(const ColrV1Layer *layers, uint32_t layer_count,
                                                   int32_t *left, int32_t *top, int32_t *right,
                                                   int32_t *bottom, uint32_t *unbounded);

#endif
