#ifndef FONT_ENGINE_SFNT_COLOR_CLIP_H
#define FONT_ENGINE_SFNT_COLOR_CLIP_H

#include "fontengine/reader/SfntVariation.h"

typedef struct FontEngineColorClipBox {
    int32_t x_min;
    int32_t y_min;
    int32_t x_max;
    int32_t y_max;
    int present;
} FontEngineColorClipBox;

FontEngineStatus font_engine_colr_clip_box_parse(const unsigned char *colr, uint32_t colr_length,
                                                        const SfntHvar *variation_store, uint32_t glyph_id,
                                                        FontEngineColorClipBox *out_clip_box);

#endif
