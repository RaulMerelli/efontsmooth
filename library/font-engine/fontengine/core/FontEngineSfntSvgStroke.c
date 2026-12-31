#include "fontengine/core/FontEngineSfntSvg.h"

#include <stdlib.h>
#include <string.h>

FontEngineStatus fe_ot_svg_stroke(const OtSvgLayer *layer, double scale, double px, double py,
                                      int left, int top, unsigned char *mask, int width, int height)
{
    FontEngineVectorCommand *vectors;
    FontEngineStatus status;
    uint32_t i;
    double x = 0.0, y = 0.0, start_x = 0.0, start_y = 0.0;
    if (layer->count > (size_t)-1 / sizeof(*vectors))
        return FONT_ENGINE_OUT_OF_MEMORY;
    vectors = (FontEngineVectorCommand *)calloc(layer->count, sizeof(*vectors));
    if (!vectors)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (i = 0u; i < layer->count; ++i) {
        const FontEngineOutlineCommand *c = &layer->stroke_commands[i];
        FontEngineVectorCommand *v = &vectors[i];
        if (c->opcode == FONT_ENGINE_OUTLINE_MOVE || c->opcode == FONT_ENGINE_OUTLINE_LINE) {
            v->opcode = c->opcode == FONT_ENGINE_OUTLINE_MOVE ? FONT_ENGINE_VECTOR_MOVE
                                                                  : FONT_ENGINE_VECTOR_LINE;
            x = v->x1 = c->x1;
            y = v->y1 = c->y1;
            if (v->opcode == FONT_ENGINE_VECTOR_MOVE) {
                start_x = x;
                start_y = y;
            }
        } else if (c->opcode == FONT_ENGINE_OUTLINE_QUADRATIC) {
            v->opcode = FONT_ENGINE_VECTOR_CUBIC;
            v->x1 = x + (c->x1 - x) * 2.0 / 3.0;
            v->y1 = y + (c->y1 - y) * 2.0 / 3.0;
            v->x2 = c->x2 + (c->x1 - c->x2) * 2.0 / 3.0;
            v->y2 = c->y2 + (c->y1 - c->y2) * 2.0 / 3.0;
            x = v->x3 = c->x2;
            y = v->y3 = c->y2;
        } else if (c->opcode == FONT_ENGINE_OUTLINE_CUBIC) {
            v->opcode = FONT_ENGINE_VECTOR_CUBIC;
            v->x1 = c->x1;
            v->y1 = c->y1;
            v->x2 = c->x2;
            v->y2 = c->y2;
            x = v->x3 = c->x3;
            y = v->y3 = c->y3;
        } else {
            v->opcode = FONT_ENGINE_VECTOR_CLOSE;
            x = start_x;
            y = start_y;
        }
    }
    status = font_engine_vector_stroke_transformed(
        vectors, layer->count, layer->stroke_width, layer->line_cap, layer->line_join, layer->miter_limit,
        layer->dash, layer->dash_percent, layer->dash_count, layer->dash_offset, layer->dash_offset_percent,
        layer->path_length, layer->stroke_transform, scale, px, py, left, top, mask, width, height, width);
    free(vectors);
    return status;
}
