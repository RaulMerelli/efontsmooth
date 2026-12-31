#ifndef FE_SHP_OUTLINE_INTERNAL_H
#define FE_SHP_OUTLINE_INTERNAL_H

#include "fontengine/reader/ShpFontInternal.h"

#define SHP_VECTOR_LIMIT 65536u

typedef struct ShpPoint {
    double x;
    double y;
} ShpPoint;

typedef struct ShpVector {
    FontEngineVectorCommand *items;
    uint32_t count;
    uint32_t capacity;
    double right;
    int has_bounds;
} ShpVector;

typedef struct ShpState {
    ShpPoint position;
    ShpPoint stack[4];
    uint32_t stack_count;
    double scale;
    double xx;
    double yy;
    double tx;
    double ty;
    int pen_down;
} ShpState;

int fe_shp_valid_point(ShpPoint point);
int fe_shp_append_command(ShpVector *vector, const ShpState *state, int opcode, ShpPoint point);
int fe_shp_append_position(ShpVector *vector, ShpState *state, int pen_down);
double fe_shp_direction_x(uint32_t direction);
double fe_shp_direction_y(uint32_t direction);
int fe_shp_arc(ShpVector *vector, ShpState *state, ShpPoint start, ShpPoint center, double sweep);
int fe_shp_bulge_arc(ShpVector *vector, ShpState *state, int8_t dx, int8_t dy, int8_t bulge);

#endif
