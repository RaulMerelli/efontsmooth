#include "fontengine/reader/PcfFontReaderInternal.h"

#include <stdlib.h>
#include <string.h>

static uint16_t read16(const unsigned char *p, int big)
{
    return big ? (uint16_t)(((uint16_t)p[0] << 8) | p[1]) : (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read32(const unsigned char *p, int big)
{
    if (big) return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int table_header(const unsigned char *p, uint32_t size, uint32_t count, int compressed_ok,
                        int *big, int *compressed, uint32_t *start)
{
    uint32_t format;
    if (size < 6u) return 0;
    format = read32(p, 0);
    if ((format & ~(compressed_ok ? 0x13fu : 0x3fu)) != 0u) return 0;
    *big = (format & 4u) != 0u;
    *compressed = (format & 0x100u) != 0u;
    *start = *compressed ? 6u : 8u;
    if (size < *start) return 0;
    return (*compressed ? read16(p + 4u, *big) : read32(p + 4u, *big)) == count;
}

static int read_ink(FontEnginePcfView *view, const unsigned char *p, uint32_t size)
{
    uint32_t i, start, stride;
    int big, compressed;
    if (!table_header(p, size, view->glyph_count, 1, &big, &compressed, &start)) return 0;
    stride = compressed ? 5u : 12u;
    if (view->glyph_count > (size - start) / stride) return 0;
    for (i = 0u; i < view->glyph_count; ++i) {
        const unsigned char *r = p + start + i * stride;
        FontEnginePcfBounds *b = &view->details[i].ink_metrics;
        if (compressed) {
            b->left = (int32_t)r[0] - 128; b->right = (int32_t)r[1] - 128;
            b->advance = (int32_t)r[2] - 128; b->ascent = (int32_t)r[3] - 128;
            b->descent = (int32_t)r[4] - 128; b->attributes = 0u;
        } else {
            b->left = (int16_t)read16(r, big); b->right = (int16_t)read16(r + 2u, big);
            b->advance = (int16_t)read16(r + 4u, big); b->ascent = (int16_t)read16(r + 6u, big);
            b->descent = (int16_t)read16(r + 8u, big); b->attributes = read16(r + 10u, big);
        }
        view->details[i].flags |= FONT_ENGINE_PCF_GLYPH_HAS_INK_METRICS;
    }
    return 1;
}

static int read_widths(FontEnginePcfView *view, const unsigned char *p, uint32_t size)
{
    uint32_t i, start;
    int big, compressed;
    if (!table_header(p, size, view->glyph_count, 0, &big, &compressed, &start) ||
        view->glyph_count > (size - start) / 4u) return 0;
    for (i = 0u; i < view->glyph_count; ++i) {
        view->details[i].scalable_width = (int32_t)read32(p + start + i * 4u, big);
        view->details[i].flags |= FONT_ENGINE_PCF_GLYPH_HAS_SWIDTH;
    }
    return 1;
}

typedef struct PcfNameOffset {
    uint32_t offset, index;
} PcfNameOffset;

static int compare_name_offsets(const void *left, const void *right)
{
    const PcfNameOffset *a = (const PcfNameOffset *)left, *b = (const PcfNameOffset *)right;
    return a->offset < b->offset ? -1 : a->offset > b->offset ? 1 : 0;
}

static int read_names(FontEnginePcfView *view, const unsigned char *p, uint32_t size)
{
    uint32_t i, start, strings, length, end = 0u;
    int big, compressed, ok = 0;
    PcfNameOffset *offsets;
    if (!table_header(p, size, view->glyph_count, 0, &big, &compressed, &start) ||
        size - start < 4u || view->glyph_count > (size - start - 4u) / 4u) return 0;
    strings = start + view->glyph_count * 4u;
    length = read32(p + strings, big);
    strings += 4u;
    if (length > size - strings) return 0;
    offsets = (PcfNameOffset *)malloc(view->glyph_count * sizeof(*offsets));
    if (offsets == 0) return 0;
    for (i = 0u; i < view->glyph_count; ++i) {
        offsets[i].offset = read32(p + start + i * 4u, big);
        offsets[i].index = i;
        if (offsets[i].offset >= length) goto done;
    }
    qsort(offsets, view->glyph_count, sizeof(*offsets), compare_name_offsets);
    for (i = 0u; i < view->glyph_count; ++i) {
        uint32_t offset = offsets[i].offset;
        FontEnginePcfGlyphDetails *d = &view->details[offsets[i].index];
        if (i == 0u || offset > end) {
            const unsigned char *nul = (const unsigned char *)memchr(p + strings + offset, 0, length - offset);
            if (nul == 0) goto done;
            end = (uint32_t)(nul - (p + strings));
        }
        d->name = p + strings + offset;
        d->name_length = end - offset;
        d->flags |= FONT_ENGINE_PCF_GLYPH_HAS_NAME;
    }
    ok = 1;
done:
    free(offsets);
    return ok;
}

int fe_pcf_read_details(FontEnginePcfView *view, const unsigned char **data, const uint32_t *sizes)
{
    uint32_t i;
    view->details = (FontEnginePcfGlyphDetails *)calloc(view->glyph_count, sizeof(*view->details));
    if (view->details == 0) return 0;
    for (i = 0u; i < view->glyph_count; ++i) {
        FontEnginePcfGlyphDetails *d = &view->details[i];
        const PcfMetric *m = &view->metrics[i];
        d->struct_size = sizeof(*d); d->index = i;
        d->metrics.left = m->left; d->metrics.right = m->right; d->metrics.advance = m->advance;
        d->metrics.ascent = m->ascent; d->metrics.descent = m->descent; d->metrics.attributes = m->attributes;
        d->ink_metrics = d->metrics;
    }
    return (data[0] == 0 || read_ink(view, data[0], sizes[0])) &&
           (data[1] == 0 || read_widths(view, data[1], sizes[1])) &&
           (data[2] == 0 || read_names(view, data[2], sizes[2]));
}

FontEngineStatus font_engine_pcf_glyph_details(const FontEnginePcfView *view, uint32_t index,
                                                        FontEnginePcfGlyphDetails *out_info)
{
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(*out_info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->glyph_count) return FONT_ENGINE_NOT_FOUND;
    *out_info = view->details[index];
    return FONT_ENGINE_OK;
}
