#include "fontengine/reader/SfntOutlinePoints.h"

#include <stdlib.h>
#include <string.h>

#define FE_SFNT_OUTLINE_MAX_POINTS 65535u

static const SfntTable *find_table(const SfntDirectory *directory, uint32_t tag)
{
    return fe_sfnt_directory_find(directory, tag);
}

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int16_t read_signed_be16(const unsigned char *bytes)
{
    uint16_t value = read_be16(bytes);
    if (value < 0x8000u)
        return (int16_t)value;
    return (int16_t)((int32_t)value - 0x10000);
}

FontEngineStatus fe_sfnt_outline_points_reserve(SfntOutlinePointList *list, uint32_t additional)
{
    uint32_t required;
    uint32_t capacity;
    SfntOutlinePoint *points;
    if (additional > FE_SFNT_OUTLINE_MAX_POINTS - list->count)
        return FONT_ENGINE_INVALID_FONT;
    required = list->count + additional;
    if (required <= list->capacity)
        return FONT_ENGINE_OK;
    capacity = list->capacity == 0u ? 32u : list->capacity;
    while (capacity < required)
        capacity = capacity > FE_SFNT_OUTLINE_MAX_POINTS / 2u ? FE_SFNT_OUTLINE_MAX_POINTS : capacity * 2u;
    points = (SfntOutlinePoint *)realloc(list->points, capacity * sizeof(*points));
    if (points == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    list->points = points;
    list->capacity = capacity;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_outline_contours_reserve(SfntOutlinePointList *list, uint32_t additional)
{
    uint32_t required;
    uint32_t capacity;
    uint16_t *contour_ends;
    if (additional > 65535u - list->contour_count)
        return FONT_ENGINE_INVALID_FONT;
    required = list->contour_count + additional;
    if (required <= list->contour_capacity)
        return FONT_ENGINE_OK;
    capacity = list->contour_capacity == 0u ? 16u : list->contour_capacity;
    while (capacity < required)
        capacity = capacity > 32767u ? 65535u : capacity * 2u;
    contour_ends = (uint16_t *)realloc(list->contour_ends, capacity * sizeof(*contour_ends));
    if (contour_ends == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    list->contour_ends = contour_ends;
    list->contour_capacity = capacity;
    return FONT_ENGINE_OK;
}

void fe_sfnt_outline_points_clear(SfntOutlinePointList *list)
{
    if (list == 0)
        return;
    free(list->points);
    free(list->contour_ends);
    memset(list, 0, sizeof(*list));
}

static int metric(const unsigned char *bytes, uint32_t length, uint16_t glyph_count, uint16_t metric_count,
                  uint32_t glyph_id, uint16_t *advance, int16_t *bearing)
{
    uint32_t offset;
    uint32_t metric_index;
    if (metric_count == 0u || metric_count > glyph_count || glyph_id >= glyph_count)
        return 0;
    if (glyph_id < metric_count) {
        metric_index = glyph_id;
        offset = metric_index * 4u;
        if (offset > length || length - offset < 4u)
            return 0;
        *advance = read_be16(bytes + offset);
        *bearing = read_signed_be16(bytes + offset + 2u);
        return 1;
    }
    metric_index = metric_count - 1u;
    offset = (uint32_t)metric_count * 4u + (glyph_id - metric_count) * 2u;
    if ((uint32_t)metric_count * 4u > length ||
        (glyph_id - metric_count) * 2u > length - (uint32_t)metric_count * 4u || length - offset < 2u)
        return 0;
    *advance = read_be16(bytes + metric_index * 4u);
    *bearing = read_signed_be16(bytes + offset);
    return 1;
}

FontEngineStatus fe_sfnt_outline_points_set_phantoms(const SfntDirectory *directory, uint32_t glyph_id,
                                                         const unsigned char *glyph, uint32_t glyph_length,
                                                         SfntOutlinePointList *list)
{
    const SfntTable *maxp = find_table(directory, 0x6d617870u);
    const SfntTable *hhea = find_table(directory, 0x68686561u);
    const SfntTable *hmtx = find_table(directory, 0x686d7478u);
    const SfntTable *vhea = find_table(directory, 0x76686561u);
    const SfntTable *vmtx = find_table(directory, 0x766d7478u);
    uint16_t glyph_count;
    uint16_t horizontal_count;
    uint16_t advance_width;
    int16_t left_bearing;
    int16_t x_min = 0;
    int16_t y_max = 0;
    if (maxp == 0 || maxp->length < 6u || hhea == 0 || hhea->length < 36u || hmtx == 0)
        return FONT_ENGINE_INVALID_FONT;
    glyph_count = read_be16(directory->bytes + maxp->offset + 4u);
    horizontal_count = read_be16(directory->bytes + hhea->offset + 34u);
    if (hmtx->offset > directory->byte_count || hmtx->length > directory->byte_count - hmtx->offset ||
        !metric(directory->bytes + hmtx->offset, hmtx->length, glyph_count, horizontal_count, glyph_id,
                &advance_width, &left_bearing))
        return FONT_ENGINE_INVALID_FONT;
    if (glyph != 0 && glyph_length >= 10u) {
        x_min = read_signed_be16(glyph + 2u);
        y_max = read_signed_be16(glyph + 8u);
    }
    list->phantom_points[0][0] = (double)x_min - (double)left_bearing;
    list->phantom_points[0][1] = 0.0;
    list->phantom_points[1][0] = list->phantom_points[0][0] + (double)advance_width;
    list->phantom_points[1][1] = 0.0;
    list->has_vertical_phantom_points = 0u;
    if ((vhea == 0) != (vmtx == 0))
        return FONT_ENGINE_INVALID_FONT;
    if (vhea != 0) {
        uint16_t vertical_count;
        uint16_t advance_height;
        int16_t top_bearing;
        if (vhea->length < 36u || vmtx->offset > directory->byte_count ||
            vmtx->length > directory->byte_count - vmtx->offset)
            return FONT_ENGINE_INVALID_FONT;
        vertical_count = read_be16(directory->bytes + vhea->offset + 34u);
        if (!metric(directory->bytes + vmtx->offset, vmtx->length, glyph_count, vertical_count, glyph_id,
                    &advance_height, &top_bearing))
            return FONT_ENGINE_INVALID_FONT;
        list->phantom_points[2][0] = 0.0;
        list->phantom_points[2][1] = (double)y_max + (double)top_bearing;
        list->phantom_points[3][0] = 0.0;
        list->phantom_points[3][1] = list->phantom_points[2][1] - (double)advance_height;
        list->has_vertical_phantom_points = 1u;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_outline_points_get(const SfntOutlinePointList *list, uint32_t index,
                                                double *out_x, double *out_y)
{
    uint32_t phantom_index;
    if (index < list->count) {
        *out_x = list->points[index].x;
        *out_y = list->points[index].y;
        return FONT_ENGINE_OK;
    }
    phantom_index = index - list->count;
    if (phantom_index >= 4u)
        return FONT_ENGINE_INVALID_FONT;
    if (phantom_index >= 2u && !list->has_vertical_phantom_points)
        return FONT_ENGINE_UNSUPPORTED;
    *out_x = list->phantom_points[phantom_index][0];
    *out_y = list->phantom_points[phantom_index][1];
    return FONT_ENGINE_OK;
}

double fe_sfnt_outline_grid_component_offset(double offset, const SfntOutlinePointList *list)
{
    double scaled;
    if (list == 0 || !(list->ppem > 0.0) || !(list->units_per_em > 0.0))
        return offset;
    scaled = offset * list->ppem / list->units_per_em;
    return (double)(int64_t)(scaled >= 0.0 ? scaled + 0.5 : scaled - 0.5) * list->units_per_em / list->ppem;
}

void fe_sfnt_outline_transform_command(FontEngineOutlineCommand *command, double a, double b, double c,
                                        double d, double dx, double dy, int write_command)
{
    double x;
    double y;
    unsigned int coordinate_count;
    unsigned int coordinate_index;
    if (!write_command || command->opcode == FONT_ENGINE_OUTLINE_CLOSE)
        return;
    coordinate_count =
        command->opcode == FONT_ENGINE_OUTLINE_MOVE || command->opcode == FONT_ENGINE_OUTLINE_LINE
            ? 1u
        : command->opcode == FONT_ENGINE_OUTLINE_QUADRATIC ? 2u
                                                               : 3u;
    for (coordinate_index = 0u; coordinate_index < coordinate_count; ++coordinate_index) {
        double *x_slot = coordinate_index == 0u   ? &command->x1
                         : coordinate_index == 1u ? &command->x2
                                                  : &command->x3;
        double *y_slot = coordinate_index == 0u   ? &command->y1
                         : coordinate_index == 1u ? &command->y2
                                                  : &command->y3;
        x = *x_slot;
        y = *y_slot;
        *x_slot = a * x + c * y + dx;
        *y_slot = b * x + d * y + dy;
    }
}
