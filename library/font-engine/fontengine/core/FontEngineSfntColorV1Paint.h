#ifndef FONT_ENGINE_SFNT_COLOR_V1_PAINT_H
#define FONT_ENGINE_SFNT_COLOR_V1_PAINT_H

#include "fontengine/core/FontEngineSfntColorGradient.h"
#include "fontengine/reader/SfntVariation.h"

typedef struct ColrV1Layer {
    uint16_t glyph_id;
    uint32_t rgba;
    uint32_t operation;
    uint32_t composite_mode;
    FontEngineColorGradient *gradient;
    FontEngineGlyphImageInfo image;
    double transform[6];
} ColrV1Layer;

enum {
    FE_COLR_V1_OPERATION_GLYPH = 0u,
    FE_COLR_V1_OPERATION_BEGIN_GROUP = 1u,
    FE_COLR_V1_OPERATION_END_GROUP = 2u,
    FE_COLR_V1_OPERATION_COMPOSITE = 3u,
    FE_COLR_V1_OPERATION_BEGIN_MASK = 4u,
    FE_COLR_V1_OPERATION_END_MASK = 5u,
    FE_COLR_V1_OPERATION_FILL = 6u
};

FontEngineStatus font_engine_colr_v1_collect(const unsigned char *colr, uint32_t colr_length,
                                                    const unsigned char *cpal, uint32_t cpal_length,
                                                    const SfntHvar *variation_store, uint32_t glyph_id,
                                                    uint32_t palette_index, uint32_t foreground,
                                                    ColrV1Layer *layers, uint32_t layer_capacity,
                                                    uint32_t *layer_count);

#endif
