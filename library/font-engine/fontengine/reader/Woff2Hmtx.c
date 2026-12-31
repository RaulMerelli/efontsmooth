#include "fontengine/reader/Woff2Transform.h"

#include "fontengine/reader/Woff2GlyfInternal.h"

#include <stdlib.h>

#define WOFF2_MAX_BYTES (64u * 1024u * 1024u)

static int read_signed16(Woff2Cursor *cursor, int16_t *value)
{
    uint16_t raw;
    int32_t signed_value;

    if (!fe_woff2_cursor_u16(cursor, &raw))
        return 0;
    signed_value = raw < 0x8000u ? (int32_t)raw : (int32_t)raw - 65536;
    *value = (int16_t)signed_value;
    return 1;
}

int fe_woff2_reconstruct_hmtx(const unsigned char *input, uint32_t input_size, const unsigned char *hhea,
                               uint32_t hhea_size, const Woff2GlyphMetrics *metrics,
                               unsigned char **out_hmtx, uint32_t *out_size)
{
    Woff2Cursor cursor;
    uint32_t glyph;
    uint32_t output_size;
    uint32_t output_offset;
    uint32_t num_hmetrics;
    unsigned char hmtx_flags;
    uint16_t *advances;
    int16_t *lsbs;
    unsigned char *output;
    int has_proportional_lsbs;
    int has_monospace_lsbs;

    if (!input || !input_size || !hhea || hhea_size < 36u || !metrics || !metrics->glyph_count ||
        !metrics->x_mins || !out_hmtx || !out_size)
        return 0;
    *out_hmtx = 0;
    *out_size = 0u;
    num_hmetrics = fe_woff2_read_be16(hhea + 34u);
    if (!num_hmetrics || num_hmetrics > metrics->glyph_count)
        return 0;
    cursor.bytes = input;
    cursor.size = input_size;
    cursor.position = 0u;
    if (!fe_woff2_cursor_u8(&cursor, &hmtx_flags) || (hmtx_flags & 0xfcu) != 0u)
        return 0;
    has_proportional_lsbs = (hmtx_flags & 1u) == 0u;
    has_monospace_lsbs = (hmtx_flags & 2u) == 0u;
    if (has_proportional_lsbs && has_monospace_lsbs)
        return 0;
    if (num_hmetrics > (WOFF2_MAX_BYTES / 2u) || metrics->glyph_count > (WOFF2_MAX_BYTES / 2u))
        return 0;
    advances = (uint16_t *)malloc((size_t)num_hmetrics * sizeof(*advances));
    lsbs = (int16_t *)malloc((size_t)metrics->glyph_count * sizeof(*lsbs));
    if (!advances || !lsbs) {
        free(advances);
        free(lsbs);
        return 0;
    }
    for (glyph = 0u; glyph < num_hmetrics; ++glyph) {
        if (!fe_woff2_cursor_u16(&cursor, &advances[glyph])) {
            free(advances);
            free(lsbs);
            return 0;
        }
    }
    for (glyph = 0u; glyph < num_hmetrics; ++glyph) {
        if (has_proportional_lsbs) {
            if (!read_signed16(&cursor, &lsbs[glyph])) {
                free(advances);
                free(lsbs);
                return 0;
            }
        } else {
            lsbs[glyph] = metrics->x_mins[glyph];
        }
    }
    for (glyph = num_hmetrics; glyph < metrics->glyph_count; ++glyph) {
        if (has_monospace_lsbs) {
            if (!read_signed16(&cursor, &lsbs[glyph])) {
                free(advances);
                free(lsbs);
                return 0;
            }
        } else {
            lsbs[glyph] = metrics->x_mins[glyph];
        }
    }
    if (cursor.position != cursor.size) {
        free(advances);
        free(lsbs);
        return 0;
    }
    output_size = metrics->glyph_count * 2u + num_hmetrics * 2u;
    if (output_size > WOFF2_MAX_BYTES) {
        free(advances);
        free(lsbs);
        return 0;
    }
    output = (unsigned char *)malloc(output_size ? output_size : 1u);
    if (!output) {
        free(advances);
        free(lsbs);
        return 0;
    }
    output_offset = 0u;
    for (glyph = 0u; glyph < metrics->glyph_count; ++glyph) {
        if (glyph < num_hmetrics) {
            fe_woff2_write_be16(output + output_offset, advances[glyph]);
            output_offset += 2u;
        }
        fe_woff2_write_be16(output + output_offset, (uint16_t)lsbs[glyph]);
        output_offset += 2u;
    }
    free(advances);
    free(lsbs);
    *out_hmtx = output;
    *out_size = output_size;
    return 1;
}
