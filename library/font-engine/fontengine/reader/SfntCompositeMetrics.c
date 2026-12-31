#include "fontengine/reader/SfntCompositeMetrics.h"

#include <string.h>

#define FE_SFNT_COMPOSITE_METRIC_DEPTH 32u

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int advance_from_hmtx(const SfntDirectory *directory, const SfntFontInfo *info,
                             uint32_t glyph_id, uint16_t *out_advance)
{
    uint32_t metric_index;
    uint32_t offset;
    if (glyph_id >= info->glyph_count || info->horizontal_metric_count == 0u)
        return 0;
    metric_index = glyph_id < info->horizontal_metric_count ? glyph_id : info->horizontal_metric_count - 1u;
    offset = info->hmtx_offset + metric_index * 4u;
    if (offset > directory->byte_count || directory->byte_count - offset < 2u ||
        metric_index * 4u > info->hmtx_length || info->hmtx_length - metric_index * 4u < 2u)
        return 0;
    *out_advance = read_be16(directory->bytes + offset);
    return 1;
}

static int lsb_from_hmtx(const SfntDirectory *directory, const SfntFontInfo *info, uint32_t glyph_id,
                         int16_t *out_lsb)
{
    uint32_t offset;
    if (glyph_id >= info->glyph_count || info->horizontal_metric_count == 0u)
        return 0;
    if (glyph_id < info->horizontal_metric_count)
        offset = glyph_id * 4u + 2u;
    else
        offset = (uint32_t)info->horizontal_metric_count * 4u +
                 (glyph_id - (uint32_t)info->horizontal_metric_count) * 2u;
    if (info->hmtx_offset > directory->byte_count ||
        info->hmtx_length > directory->byte_count - info->hmtx_offset || offset > info->hmtx_length ||
        info->hmtx_length - offset < 2u)
        return 0;
    *out_lsb = (int16_t)read_be16(directory->bytes + info->hmtx_offset + offset);
    return 1;
}

static int glyph_span(const SfntDirectory *directory, const SfntFontInfo *info, uint32_t glyph_id,
                      const unsigned char **out_glyph, uint32_t *out_length)
{
    uint32_t start_offset;
    uint32_t end_offset;
    if (info->glyph_count == 0u || glyph_id >= info->glyph_count ||
        info->loca_offset > directory->byte_count ||
        info->loca_length > directory->byte_count - info->loca_offset ||
        info->glyf_offset > directory->byte_count ||
        info->glyf_length > directory->byte_count - info->glyf_offset)
        return 0;
    if (info->loca_format == 0u) {
        uint32_t required = ((uint32_t)info->glyph_count + 1u) * 2u;
        if (required > info->loca_length)
            return 0;
        start_offset = (uint32_t)read_be16(directory->bytes + info->loca_offset + glyph_id * 2u) * 2u;
        end_offset = (uint32_t)read_be16(directory->bytes + info->loca_offset + (glyph_id + 1u) * 2u) * 2u;
    } else if (info->loca_format == 1u) {
        uint32_t required = ((uint32_t)info->glyph_count + 1u) * 4u;
        if (required > info->loca_length)
            return 0;
        start_offset = read_be32(directory->bytes + info->loca_offset + glyph_id * 4u);
        end_offset = read_be32(directory->bytes + info->loca_offset + (glyph_id + 1u) * 4u);
    } else
        return 0;
    if (start_offset > end_offset || end_offset > info->glyf_length)
        return 0;
    *out_glyph = directory->bytes + info->glyf_offset + start_offset;
    *out_length = end_offset - start_offset;
    return 1;
}

int fe_sfnt_simple_control_bounds(const SfntDirectory *directory, const SfntFontInfo *info,
                                   uint32_t glyph_id, double *left, double *top, double *right,
                                   double *bottom)
{
    const unsigned char *glyph;
    uint32_t length;
    int16_t x_min, y_min, x_max, y_max, bearing;
    if (!directory || !info || !left || !top || !right || !bottom || !info->has_glyf ||
        !glyph_span(directory, info, glyph_id, &glyph, &length) ||
        !lsb_from_hmtx(directory, info, glyph_id, &bearing))
        return 0;
    if (length == 0u || (length >= 10u && read_be16(glyph) == 0u)) {
        *left = *top = *right = *bottom = 0.0;
        return 1;
    }
    if (length < 10u || (int16_t)read_be16(glyph) < 0)
        return 0;
    x_min = (int16_t)read_be16(glyph + 2u);
    y_min = (int16_t)read_be16(glyph + 4u);
    x_max = (int16_t)read_be16(glyph + 6u);
    y_max = (int16_t)read_be16(glyph + 8u);
    if (x_max < x_min || y_max < y_min)
        return 0;
    /* Outline coordinates are relative to the left phantom point. */
    *left = (double)bearing;
    *right = (double)bearing + (double)x_max - (double)x_min;
    *top = (double)y_max;
    *bottom = (double)y_min;
    return 1;
}

static int component_metrics(const SfntDirectory *directory, const SfntFontInfo *info,
                             uint32_t glyph_id, uint32_t *glyph_stack, uint32_t depth, uint16_t *out_advance,
                             int16_t *out_lsb, int32_t *out_rsb, int *out_inherited)
{
    const unsigned char *glyph;
    uint32_t glyph_length;
    uint32_t cursor;
    uint32_t index;
    uint16_t flags = 0u;
    uint32_t metrics_glyph = 0u;
    int metrics_found = 0;
    *out_inherited = 0;
    if (depth >= FE_SFNT_COMPOSITE_METRIC_DEPTH)
        return 0;
    for (index = 0u; index < depth; ++index)
        if (glyph_stack[index] == glyph_id)
            return 0;
    glyph_stack[depth] = glyph_id;
    if (!advance_from_hmtx(directory, info, glyph_id, out_advance) ||
        !lsb_from_hmtx(directory, info, glyph_id, out_lsb))
        return 0;
    *out_rsb = (int32_t)*out_advance - (int32_t)*out_lsb;
    if (!info->has_glyf)
        return 1;
    if (!glyph_span(directory, info, glyph_id, &glyph, &glyph_length))
        return 0;
    if (glyph_length == 0u)
        return 1;
    if (glyph_length < 10u)
        return 0;
    if ((int16_t)read_be16(glyph) >= 0) {
        int16_t x_min = (int16_t)read_be16(glyph + 2u);
        int16_t x_max = (int16_t)read_be16(glyph + 6u);
        if (x_max < x_min)
            return 0;
        *out_rsb -= (int32_t)x_max - (int32_t)x_min;
        return 1;
    }
    cursor = 10u;
    do {
        uint16_t component_flags;
        uint32_t component_glyph;
        uint32_t argument_bytes;
        uint32_t transform_bytes = 0u;
        if (glyph_length - cursor < 4u)
            return 0;
        component_flags = read_be16(glyph + cursor);
        component_glyph = read_be16(glyph + cursor + 2u);
        cursor += 4u;
        argument_bytes = (component_flags & 1u) != 0u ? 4u : 2u;
        if (argument_bytes > glyph_length - cursor)
            return 0;
        cursor += argument_bytes;
        if ((component_flags & 0x0008u) != 0u)
            transform_bytes = 2u;
        else if ((component_flags & 0x0040u) != 0u)
            transform_bytes = 4u;
        else if ((component_flags & 0x0080u) != 0u)
            transform_bytes = 8u;
        if (transform_bytes > glyph_length - cursor)
            return 0;
        cursor += transform_bytes;
        if ((component_flags & 0x0200u) != 0u) {
            metrics_glyph = component_glyph;
            metrics_found = 1;
        }
        flags = component_flags;
    } while ((flags & 0x0020u) != 0u);
    if ((flags & 0x0100u) != 0u) {
        uint32_t instruction_length;
        if (glyph_length - cursor < 2u)
            return 0;
        instruction_length = read_be16(glyph + cursor);
        cursor += 2u;
        if (instruction_length > glyph_length - cursor)
            return 0;
        cursor += instruction_length;
    }
    if (cursor > glyph_length)
        return 0;
    if (!metrics_found)
        return 1;
    {
        int child_inherited;
        if (!component_metrics(directory, info, metrics_glyph, glyph_stack, depth + 1u, out_advance, out_lsb,
                               out_rsb, &child_inherited))
            return 0;
    }
    *out_inherited = 1;
    return 1;
}

int fe_sfnt_composite_advance(const SfntDirectory *directory, const SfntFontInfo *info,
                               uint32_t glyph_id, uint16_t *out_advance)
{
    const unsigned char *glyph;
    uint32_t length;
    uint32_t glyph_stack[FE_SFNT_COMPOSITE_METRIC_DEPTH];
    int16_t bearing;
    int32_t right_bearing;
    int inherited;
    if (directory == 0 || info == 0 || out_advance == 0 ||
        !advance_from_hmtx(directory, info, glyph_id, out_advance) ||
        !lsb_from_hmtx(directory, info, glyph_id, &bearing))
        return 0;
    if (!info->has_glyf)
        return 1;
    if (!glyph_span(directory, info, glyph_id, &glyph, &length))
        return 0;
    if (length == 0u)
        return 1;
    if (length < 10u)
        return 0;
    if ((int16_t)read_be16(glyph) >= 0)
        return (int16_t)read_be16(glyph + 6u) >= (int16_t)read_be16(glyph + 2u);
    /* Composite glyphs may inherit their advance from a component. */
    return component_metrics(directory, info, glyph_id, glyph_stack, 0u, out_advance, &bearing,
                             &right_bearing, &inherited);
}

int fe_sfnt_composite_metrics(const SfntDirectory *directory, const SfntFontInfo *info,
                               uint32_t glyph_id, uint16_t *out_advance, int16_t *out_lsb, int32_t *out_rsb,
                               int *out_inherited)
{
    uint32_t glyph_stack[FE_SFNT_COMPOSITE_METRIC_DEPTH];
    if (directory == 0 || info == 0 || out_advance == 0 || out_lsb == 0 || out_rsb == 0 || out_inherited == 0)
        return 0;
    return component_metrics(directory, info, glyph_id, glyph_stack, 0u, out_advance, out_lsb, out_rsb,
                             out_inherited);
}
