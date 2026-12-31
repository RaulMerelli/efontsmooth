#include "fontengine/core/FontEngineSfntColorV1Bounds.h"

#define FE_COLR_V1_BOUNDS_DEPTH_LIMIT 32u

typedef struct ColrV1Bounds {
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;
    uint32_t has_bounds;
    uint32_t unbounded;
} ColrV1Bounds;

static ColrV1Bounds colr_v1_empty_bounds(void)
{
    ColrV1Bounds bounds;
    bounds.left = 0;
    bounds.top = 0;
    bounds.right = 0;
    bounds.bottom = 0;
    bounds.has_bounds = 0u;
    bounds.unbounded = 0u;
    return bounds;
}

static void colr_v1_union_bounds(ColrV1Bounds *target, const ColrV1Bounds *source)
{
    if (source->unbounded) {
        target->unbounded = 1u;
        return;
    }
    if (!source->has_bounds)
        return;
    if (!target->has_bounds) {
        target->left = source->left;
        target->top = source->top;
        target->right = source->right;
        target->bottom = source->bottom;
        target->has_bounds = 1u;
        return;
    }
    if (source->left < target->left)
        target->left = source->left;
    if (source->top < target->top)
        target->top = source->top;
    if (source->right > target->right)
        target->right = source->right;
    if (source->bottom > target->bottom)
        target->bottom = source->bottom;
}

static ColrV1Bounds colr_v1_glyph_bounds(const FontEngineGlyphImageInfo *image)
{
    ColrV1Bounds bounds = colr_v1_empty_bounds();
    if (image->width <= 0 || image->height <= 0)
        return bounds;
    bounds.left = image->bearing_x;
    bounds.top = -image->bearing_y;
    bounds.right = bounds.left + image->width;
    bounds.bottom = bounds.top + image->height;
    bounds.has_bounds = 1u;
    return bounds;
}

static ColrV1Bounds colr_v1_intersect_bounds(const ColrV1Bounds *content, const ColrV1Bounds *mask)
{
    ColrV1Bounds result = colr_v1_empty_bounds();
    if (!mask->has_bounds)
        return result;
    if (content->unbounded)
        return *mask;
    if (!content->has_bounds)
        return result;
    result.left = content->left > mask->left ? content->left : mask->left;
    result.top = content->top > mask->top ? content->top : mask->top;
    result.right = content->right < mask->right ? content->right : mask->right;
    result.bottom = content->bottom < mask->bottom ? content->bottom : mask->bottom;
    result.has_bounds = result.left < result.right && result.top < result.bottom;
    return result;
}

static ColrV1Bounds colr_v1_composite_bounds(uint32_t mode, const ColrV1Bounds *source,
                                                 const ColrV1Bounds *backdrop)
{
    ColrV1Bounds result = colr_v1_empty_bounds();
    switch (mode) {
    case 0u:
        return result;
    case 1u:
    case 7u:
        return *source;
    case 2u:
    case 8u:
        return *backdrop;
    case 5u:
    case 6u:
        if (source->unbounded)
            return *backdrop;
        if (backdrop->unbounded)
            return *source;
        return colr_v1_intersect_bounds(source, backdrop);
    default:
        colr_v1_union_bounds(&result, source);
        colr_v1_union_bounds(&result, backdrop);
        return result;
    }
}

FontEngineStatus font_engine_colr_v1_bounds(const ColrV1Layer *layers, uint32_t layer_count,
                                                   int32_t *left, int32_t *top, int32_t *right,
                                                   int32_t *bottom, uint32_t *unbounded)
{
    ColrV1Bounds scopes[FE_COLR_V1_BOUNDS_DEPTH_LIMIT];
    ColrV1Bounds masks[FE_COLR_V1_BOUNDS_DEPTH_LIMIT];
    ColrV1Bounds values[FE_COLR_V1_BOUNDS_DEPTH_LIMIT * 2u];
    unsigned char is_mask[FE_COLR_V1_BOUNDS_DEPTH_LIMIT];
    ColrV1Bounds result = colr_v1_empty_bounds();
    uint32_t depth = 0u;
    uint32_t value_count = 0u;
    uint32_t index;
    if ((layers == 0 && layer_count != 0u) || left == 0 || top == 0 || right == 0 || bottom == 0 ||
        unbounded == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    for (index = 0u; index < layer_count; ++index) {
        const ColrV1Layer *layer = &layers[index];
        ColrV1Bounds item;
        ColrV1Bounds *target = depth == 0u ? &result : &scopes[depth - 1u];
        switch (layer->operation) {
        case FE_COLR_V1_OPERATION_GLYPH:
            item = colr_v1_glyph_bounds(&layer->image);
            colr_v1_union_bounds(target, &item);
            break;
        case FE_COLR_V1_OPERATION_FILL:
            target->unbounded = 1u;
            break;
        case FE_COLR_V1_OPERATION_BEGIN_GROUP:
        case FE_COLR_V1_OPERATION_BEGIN_MASK:
            if (depth >= FE_COLR_V1_BOUNDS_DEPTH_LIMIT)
                return FONT_ENGINE_INVALID_FONT;
            scopes[depth] = colr_v1_empty_bounds();
            is_mask[depth] = layer->operation == FE_COLR_V1_OPERATION_BEGIN_MASK;
            masks[depth] = is_mask[depth] ? colr_v1_glyph_bounds(&layer->image) : colr_v1_empty_bounds();
            ++depth;
            break;
        case FE_COLR_V1_OPERATION_END_GROUP:
            if (depth == 0u || is_mask[depth - 1u] || value_count >= FE_COLR_V1_BOUNDS_DEPTH_LIMIT * 2u)
                return FONT_ENGINE_INVALID_FONT;
            values[value_count++] = scopes[--depth];
            break;
        case FE_COLR_V1_OPERATION_END_MASK:
            if (depth == 0u || !is_mask[depth - 1u])
                return FONT_ENGINE_INVALID_FONT;
            --depth;
            item = colr_v1_intersect_bounds(&scopes[depth], &masks[depth]);
            colr_v1_union_bounds(depth == 0u ? &result : &scopes[depth - 1u], &item);
            break;
        case FE_COLR_V1_OPERATION_COMPOSITE:
            if (value_count < 2u)
                return FONT_ENGINE_INVALID_FONT;
            --value_count;
            item = colr_v1_composite_bounds(layer->composite_mode, &values[value_count],
                                            &values[value_count - 1u]);
            --value_count;
            colr_v1_union_bounds(target, &item);
            break;
        default:
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    if (depth != 0u || value_count != 0u)
        return FONT_ENGINE_INVALID_FONT;
    *left = result.has_bounds ? result.left : 0;
    *top = result.has_bounds ? result.top : 0;
    *right = result.has_bounds ? result.right : 0;
    *bottom = result.has_bounds ? result.bottom : 0;
    *unbounded = result.unbounded;
    return FONT_ENGINE_OK;
}
