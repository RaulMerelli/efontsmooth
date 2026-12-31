#ifndef FE_WOFF2_TRANSFORM_H
#define FE_WOFF2_TRANSFORM_H

#include <stdint.h>

typedef struct Woff2GlyphMetrics {
    uint32_t glyph_count;
    uint32_t index_format;
    int16_t *x_mins;
} Woff2GlyphMetrics;

int fe_woff2_reconstruct_glyf(const unsigned char *input, uint32_t input_size, uint32_t loca_size,
                               unsigned char **out_glyf, unsigned char **out_loca,
                               uint32_t *out_glyf_size, Woff2GlyphMetrics *out_metrics);
int fe_woff2_reconstruct_hmtx(const unsigned char *input, uint32_t input_size, const unsigned char *hhea,
                               uint32_t hhea_size, const Woff2GlyphMetrics *metrics,
                               unsigned char **out_hmtx, uint32_t *out_size);
void fe_woff2_release_glyph_metrics(Woff2GlyphMetrics *metrics);

#endif
