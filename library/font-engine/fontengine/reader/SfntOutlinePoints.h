#ifndef FE_SFNT_OUTLINE_POINTS_H
#define FE_SFNT_OUTLINE_POINTS_H

#include "fontengine/abi/FontEngineReaderAbi.h"
#include "fontengine/reader/SfntDirectory.h"

struct SfntTrueTypeHintCacheSlot;

typedef struct SfntOutlinePoint {
    double x;
    double y;
    unsigned char on_curve;
} SfntOutlinePoint;

typedef struct SfntOutlinePointList {
    SfntOutlinePoint *points;
    uint32_t count;
    uint32_t capacity;
    uint16_t *contour_ends;
    uint32_t contour_count;
    uint32_t contour_capacity;
    double phantom_points[4][2];
    unsigned char has_vertical_phantom_points;
    double ppem;
    double units_per_em;
    double point_size;
    uint32_t hint_render_flags;
    unsigned char hint_native_cleartype, hint_iup_mask, hint_composite, hint_compatibility;
    uint16_t scan_control;
    uint16_t scan_type;
    struct SfntTrueTypeHintCacheSlot *hint_cache_slot;
} SfntOutlinePointList;

FontEngineStatus fe_sfnt_outline_points_reserve(SfntOutlinePointList *list, uint32_t additional);
FontEngineStatus fe_sfnt_outline_contours_reserve(SfntOutlinePointList *list, uint32_t additional);
void fe_sfnt_outline_points_clear(SfntOutlinePointList *list);
FontEngineStatus fe_sfnt_outline_points_set_phantoms(const SfntDirectory *directory, uint32_t glyph_id,
                                                         const unsigned char *glyph, uint32_t glyph_length,
                                                         SfntOutlinePointList *list);
FontEngineStatus fe_sfnt_outline_points_get(const SfntOutlinePointList *list, uint32_t index,
                                                double *out_x, double *out_y);
double fe_sfnt_outline_grid_component_offset(double offset, const SfntOutlinePointList *list);
void fe_sfnt_outline_transform_command(FontEngineOutlineCommand *command, double a, double b, double c,
                                        double d, double dx, double dy, int write_command);

#endif
