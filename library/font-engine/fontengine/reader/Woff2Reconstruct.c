#include "fontengine/reader/Woff2Reader.h"
#include "fontengine/reader/Woff2GlyfInternal.h"

#include "fontengine/reader/Woff2Transform.h"

#include <stdlib.h>
#include <string.h>

static uint32_t tag_value(const char tag[4])
{
    return ((uint32_t)(unsigned char)tag[0] << 24) | ((uint32_t)(unsigned char)tag[1] << 16) |
           ((uint32_t)(unsigned char)tag[2] << 8) | (uint32_t)(unsigned char)tag[3];
}

static int is_tag(const Woff2Table *table, const char tag[4])
{
    return table->tag == tag_value(tag);
}

static Woff2Table *find_table(Woff2Table *tables, uint32_t count, const char tag[4])
{
    uint32_t index;

    for (index = 0u; index < count; ++index) {
        if (is_tag(&tables[index], tag))
            return &tables[index];
    }
    return 0;
}

static int load_untransformed_glyph_metrics(const Woff2Table *glyf_table, const Woff2Table *loca_table,
                                            const Woff2Table *head_table, const Woff2Table *maxp_table,
                                            const unsigned char *stream, Woff2GlyphMetrics *metrics)
{
    const unsigned char *glyf;
    const unsigned char *loca;
    const unsigned char *head;
    const unsigned char *maxp;
    uint32_t glyph_count;
    uint32_t expected_loca_size;
    uint32_t glyph;
    uint32_t start;
    uint32_t end;
    uint32_t raw_x_min;
    int16_t loca_format;

    if (!glyf_table || !loca_table || !head_table || !maxp_table || !stream || !metrics ||
        head_table->original_length < 54u || maxp_table->original_length < 6u)
        return 0;
    glyf = stream + glyf_table->stream_offset;
    loca = stream + loca_table->stream_offset;
    head = stream + head_table->stream_offset;
    maxp = stream + maxp_table->stream_offset;
    glyph_count = fe_woff2_read_be16(maxp + 4u);
    raw_x_min = fe_woff2_read_be16(head + 50u);
    loca_format = raw_x_min <= 0x7fffu ? (int16_t)raw_x_min : (int16_t)((int32_t)raw_x_min - 65536);
    if (!glyph_count || (loca_format != 0 && loca_format != 1))
        return 0;
    expected_loca_size = (glyph_count + 1u) * (loca_format == 0 ? 2u : 4u);
    if (loca_table->original_length != expected_loca_size)
        return 0;
    metrics->x_mins = (int16_t *)calloc(glyph_count, sizeof(*metrics->x_mins));
    if (!metrics->x_mins)
        return 0;
    metrics->glyph_count = glyph_count;

    for (glyph = 0u; glyph < glyph_count; ++glyph) {
        if (loca_format == 0) {
            start = fe_woff2_read_be16(loca + glyph * 2u) * 2u;
            end = fe_woff2_read_be16(loca + (glyph + 1u) * 2u) * 2u;
        } else {
            start = fe_woff2_read_be32(loca + glyph * 4u);
            end = fe_woff2_read_be32(loca + (glyph + 1u) * 4u);
        }
        if (end < start || end > glyf_table->original_length)
            return 0;
        if (end != start) {
            if (end - start < 10u)
                return 0;
            raw_x_min = fe_woff2_read_be16(glyf + start + 2u);
            metrics->x_mins[glyph] =
                raw_x_min <= 0x7fffu ? (int16_t)raw_x_min : (int16_t)((int32_t)raw_x_min - 65536);
        }
    }
    return 1;
}

void fe_woff2_free_transformed_tables(Woff2Table *tables, uint32_t count)
{
    uint32_t index;

    if (!tables)
        return;
    for (index = 0u; index < count; ++index) {
        free(tables[index].transformed_bytes);
        tables[index].transformed_bytes = 0;
    }
}

int fe_woff2_reconstruct_tables(Woff2Table *tables, uint32_t count, const unsigned char *stream)
{
    Woff2Table *glyf_table;
    Woff2Table *loca_table;
    Woff2Table *hmtx_table;
    Woff2Table *hhea_table;
    Woff2Table *head_table;
    Woff2Table *maxp_table;
    Woff2GlyphMetrics metrics;
    unsigned char *glyf;
    unsigned char *loca;
    unsigned char *hmtx;
    unsigned char *head;
    uint32_t hmtx_size;
    uint32_t glyf_size;
    int glyf_transformed;
    int loca_transformed;
    int hmtx_transformed;

    if (!tables || !count || !stream)
        return 0;
    glyf_table = find_table(tables, count, "glyf");
    loca_table = find_table(tables, count, "loca");
    hmtx_table = find_table(tables, count, "hmtx");
    hhea_table = find_table(tables, count, "hhea");
    head_table = find_table(tables, count, "head");
    maxp_table = find_table(tables, count, "maxp");
    glyf_transformed = glyf_table && glyf_table->transformed;
    loca_transformed = loca_table && loca_table->transformed;
    hmtx_transformed = hmtx_table && hmtx_table->transformed;
    memset(&metrics, 0, sizeof(metrics));
    glyf = loca = hmtx = head = 0;

    if ((glyf_table && glyf_transformed != loca_transformed) || (!glyf_table && loca_transformed) ||
        (hmtx_transformed && !glyf_table)) {
        return 0;
    }
    if (!glyf_transformed && !hmtx_transformed)
        return 1;
    if (!glyf_table || !loca_table || !head_table || !hhea_table || !maxp_table ||
        maxp_table->original_length < 6u)
        return 0;

    if (glyf_transformed) {
        if (!fe_woff2_reconstruct_glyf(stream + glyf_table->stream_offset, glyf_table->stream_length,
                                        loca_table->original_length, &glyf,
                                        &loca, &glyf_size, &metrics)) {
            goto failed;
        }
        /* The transformed glyph count and the SFNT maxp count describe the same glyph array. */
        if (fe_woff2_read_be16(stream + maxp_table->stream_offset + 4u) != metrics.glyph_count)
            goto failed;
        if (head_table->original_length < 54u) {
            goto failed;
        }
        head = (unsigned char *)malloc(head_table->original_length);
        if (!head)
            goto failed;
        memcpy(head, stream + head_table->stream_offset, head_table->original_length);
        fe_woff2_write_be16(head + 50u, (uint16_t)metrics.index_format);
        glyf_table->transformed_bytes = glyf;
        glyf_table->original_length = glyf_size;
        loca_table->transformed_bytes = loca;
        loca_table->original_length = ((uint32_t)metrics.glyph_count + 1u) *
                                      (metrics.index_format ? 4u : 2u);
        head_table->transformed_bytes = head;
        glyf = loca = head = 0;
    } else if (hmtx_transformed && !load_untransformed_glyph_metrics(glyf_table, loca_table, head_table,
                                                                     maxp_table, stream, &metrics)) {
        goto failed;
    }
    if (hmtx_transformed) {
        if (!fe_woff2_reconstruct_hmtx(stream + hmtx_table->stream_offset, hmtx_table->stream_length,
                                        stream + hhea_table->stream_offset, hhea_table->original_length,
                                        &metrics, &hmtx, &hmtx_size)) {
            goto failed;
        }
        /* The reconstructed size follows hhea and maxp, not advisory origLength. */
        hmtx_table->original_length = hmtx_size;
        hmtx_table->transformed_bytes = hmtx;
        hmtx = 0;
    }
    fe_woff2_release_glyph_metrics(&metrics);
    return 1;

failed:
    free(glyf);
    free(loca);
    free(hmtx);
    free(head);
    fe_woff2_free_transformed_tables(tables, count);
    fe_woff2_release_glyph_metrics(&metrics);
    return 0;
}
