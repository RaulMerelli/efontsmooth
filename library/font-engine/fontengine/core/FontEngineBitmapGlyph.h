#ifndef FONT_ENGINE_BITMAP_GLYPH_H
#define FONT_ENGINE_BITMAP_GLYPH_H

#include <stdint.h>

typedef struct FontEngineBitmapGlyph {
    unsigned char *samples;
    uint32_t sample_count;
    uint32_t intrinsic_rgba;
    int32_t width;
    int32_t height;
    int32_t bearing_x;
    double bearing_x_exact;
    uint32_t has_exact_bearing_x;
    int32_t bearing_y;
    uint32_t bmf_alpha_bits;
    uint32_t bmf_palette_size;
    uint32_t bmf_palette_variant_count;
    uint32_t bmf_palette_colors_per_variant;
    uint32_t bmf_palette[256];
} FontEngineBitmapGlyph;

#endif
