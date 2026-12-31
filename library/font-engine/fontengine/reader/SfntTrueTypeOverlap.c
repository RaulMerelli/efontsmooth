#include "fontengine/reader/SfntTrueTypeOverlap.h"

#include <string.h>

static uint16_t u16(const unsigned char *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t u32(const unsigned char *p)
{
    return ((uint32_t)u16(p) << 16) | u16(p + 2);
}

static int overlap(const unsigned char *loca, uint32_t loca_length, const unsigned char *glyf,
                   uint32_t glyf_length, uint32_t glyph_count, int long_loca, uint32_t glyph,
                   unsigned int depth, uint32_t *budget)
{
    uint32_t start, end, pos, contours;
    const unsigned char *p;
    uint16_t flags;
    if (depth >= 32u || *budget == 0u || glyph >= glyph_count)
        return 1; /* Use the conservative raster path for malformed or excessive trees. */
    --*budget;
    if (long_loca) {
        if ((glyph_count + 1u) * 4u > loca_length) return 1;
        start = u32(loca + glyph * 4u);
        end = u32(loca + (glyph + 1u) * 4u);
    } else {
        if ((glyph_count + 1u) * 2u > loca_length) return 1;
        start = (uint32_t)u16(loca + glyph * 2u) * 2u;
        end = (uint32_t)u16(loca + (glyph + 1u) * 2u) * 2u;
    }
    if (start > end || end > glyf_length) return 1;
    if (start == end) return 0;
    if (end - start < 10u) return 1;
    p = glyf + start;
    end -= start;
    contours = u16(p);
    if (contours < 0x8000u) {
        uint32_t instructions;
        if (contours == 0u) return 0;
        pos = 10u + contours * 2u;
        if (pos > end || end - pos < 2u) return 1;
        instructions = u16(p + pos);
        pos += 2u;
        if (instructions >= end - pos) return 1;
        return (p[pos + instructions] & 0x40u) != 0u;
    }
    pos = 10u;
    do {
        uint32_t child, extra, transform;
        if (pos > end || end - pos < 4u) return 1;
        flags = u16(p + pos);
        child = u16(p + pos + 2u);
        if ((flags & 0x0400u) != 0u) return 1;
        pos += 4u;
        extra = (flags & 1u) ? 4u : 2u;
        transform = flags & (0x0008u | 0x0040u | 0x0080u);
        if (transform == 0x0008u) extra += 2u;
        else if (transform == 0x0040u) extra += 4u;
        else if (transform == 0x0080u) extra += 8u;
        else if (transform != 0u) return 1;
        if (extra > end - pos) return 1;
        pos += extra;
        if (overlap(loca, loca_length, glyf, glyf_length, glyph_count, long_loca, child, depth + 1u, budget))
            return 1;
    } while ((flags & 0x0020u) != 0u);
    return 0;
}

void fe_sfnt_truetype_overlap_init(const SfntDirectory *directory, SfntTrueTypeOverlapInfo *info)
{
    const SfntTable *head, *maxp, *loca, *glyf;
    uint16_t format;
    memset(info, 0, sizeof(*info));
    if (directory == 0) return;
    head = fe_sfnt_directory_find(directory, 0x68656164u);
    maxp = fe_sfnt_directory_find(directory, 0x6d617870u);
    loca = fe_sfnt_directory_find(directory, 0x6c6f6361u);
    glyf = fe_sfnt_directory_find(directory, 0x676c7966u);
    if (head == 0 || head->length < 52u || maxp == 0 || maxp->length < 6u || loca == 0 || glyf == 0)
        return;
    format = u16(directory->bytes + head->offset + 50u);
    if (format > 1u) return;
    info->loca = directory->bytes + loca->offset;
    info->glyf = directory->bytes + glyf->offset;
    info->loca_length = loca->length;
    info->glyf_length = glyf->length;
    info->glyph_count = u16(directory->bytes + maxp->offset + 4u);
    info->long_loca = format != 0u;
}

int fe_sfnt_truetype_has_overlap(const SfntTrueTypeOverlapInfo *info, uint32_t glyph_id)
{
    uint32_t budget = 65536u;
    if (info == 0 || info->loca == 0 || info->glyf == 0) return 1;
    return overlap(info->loca, info->loca_length, info->glyf, info->glyf_length, info->glyph_count,
                   info->long_loca, glyph_id, 0u, &budget);
}
