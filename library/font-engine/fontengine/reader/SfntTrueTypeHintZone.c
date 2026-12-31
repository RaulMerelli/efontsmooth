#include "fontengine/reader/SfntTrueTypeHintZone.h"

#include <stdlib.h>

FontEngineStatus fe_sfnt_truetype_hint_zone_prepare(SfntOutlinePointList *zone,
                                                       uint32_t point_count, double ppem,
                                                       double point_size, double units_per_em,
                                                       double **original_points,
                                                       unsigned char **touched)
{
    SfntOutlinePoint *points;
    double *original;
    unsigned char *flags;
    if (zone == 0 || original_points == 0 || touched == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (point_count == 0u)
        return FONT_ENGINE_OK;
    if (zone->points != 0)
        return FONT_ENGINE_OK;
    if ((size_t)point_count > ((size_t)-1) / (2u * sizeof(*original)) ||
        (size_t)point_count > ((size_t)-1) / sizeof(*points))
        return FONT_ENGINE_OUT_OF_MEMORY;
    points = (SfntOutlinePoint *)calloc((size_t)point_count, sizeof(*points));
    original = (double *)calloc((size_t)point_count * 2u, sizeof(*original));
    flags = (unsigned char *)calloc(((size_t)point_count + 4u) * 2u, sizeof(*flags));
    if (points == 0 || original == 0 || flags == 0) {
        free(points);
        free(original);
        free(flags);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    zone->points = points;
    zone->count = point_count;
    zone->capacity = point_count;
    zone->ppem = ppem;
    zone->point_size = point_size;
    zone->units_per_em = units_per_em;
    *original_points = original;
    *touched = flags;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_truetype_hint_zone_prepare_for_instruction(
    unsigned char opcode, const int32_t *stack, uint32_t stack_count,
    int zp1, int zp2,
    SfntOutlinePointList *zone, uint32_t point_count, double ppem, double point_size,
    double units_per_em, double **original_points, unsigned char **touched)
{
    if ((opcode == 0x36u || opcode == 0x37u) && stack_count != 0u && stack[stack_count - 1u] == 0)
        return fe_sfnt_truetype_hint_zone_prepare(zone, point_count, ppem, point_size,
                                                   units_per_em, original_points, touched);
    if ((opcode >= 0x06u && opcode <= 0x09u) || opcode == 0x86u || opcode == 0x87u) {
        if ((zp1 == 0 || zp2 == 0) && stack_count >= 2u)
            return fe_sfnt_truetype_hint_zone_prepare(zone, point_count, ppem, point_size,
                                                       units_per_em, original_points, touched);
    }
    if ((opcode != 0x36u && opcode != 0x37u) || stack_count == 0u || stack[stack_count - 1u] != 0)
        return FONT_ENGINE_OK;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_sfnt_truetype_hint_zone_set_pointer(
    unsigned char opcode, int32_t *stack, uint32_t *stack_count,
    SfntOutlinePointList *zone, uint32_t point_count, double ppem, double point_size,
    double units_per_em, double **original_points, unsigned char **touched,
    int *zp0, int *zp1, int *zp2)
{
    int32_t selected;
    FontEngineStatus status;
    if (stack == 0 || stack_count == 0 || zone == 0 || zp0 == 0 || zp1 == 0 || zp2 == 0 ||
        opcode < 0x13u || opcode > 0x16u || *stack_count == 0u)
        return FONT_ENGINE_INVALID_FONT;
    selected = stack[--*stack_count];
    if (selected != 0 && selected != 1)
        return FONT_ENGINE_INVALID_FONT;
    if (selected == 0) {
        status = fe_sfnt_truetype_hint_zone_prepare(zone, point_count, ppem, point_size,
                                                     units_per_em, original_points, touched);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    if (opcode == 0x13u || opcode == 0x16u)
        *zp0 = (int)selected;
    if (opcode == 0x14u || opcode == 0x16u)
        *zp1 = (int)selected;
    if (opcode == 0x15u || opcode == 0x16u)
        *zp2 = (int)selected;
    return FONT_ENGINE_OK;
}

int fe_sfnt_truetype_hint_zone_opcode_supported(unsigned char opcode, int zp0, int zp1, int zp2)
{
    if (zp0 == 1 && zp1 == 1 && zp2 == 1)
        return 1;
    if (opcode == 0x17u || opcode == 0x29u || opcode == 0x2eu || opcode == 0x2fu ||
        opcode == 0x3eu || opcode == 0x3fu)
        return 1;
    if (opcode == 0x27u || opcode == 0x3au || opcode == 0x3bu || opcode == 0x3cu ||
        opcode == 0x49u || opcode == 0x4au || opcode >= 0xc0u)
        return 1;
    if (opcode == 0x0fu || opcode == 0x32u || opcode == 0x33u)
        return 1;
    if (opcode == 0x39u || opcode == 0x30u || opcode == 0x31u)
        return 1;
    if (opcode >= 0x80u && opcode <= 0x82u)
        return 1;
    if ((opcode == 0x34u || opcode == 0x35u) && zp2 == 1)
        return 1;
    if (opcode == 0x36u || opcode == 0x37u || opcode == 0x38u ||
        (opcode >= 0x46u && opcode <= 0x48u))
        return 1;
    return 0;
}
