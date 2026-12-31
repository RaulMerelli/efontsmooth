#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineShpRasterPath.h"
#include "fontengine/core/FontEngineShpDash.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define FE_SHP_RASTER_SEGMENT_LIMIT 524288u
static void include_point(ShpRasterPath *path, double x, double y)
{
    if (!path->has_point) {
        path->left = path->right = x;
        path->top = path->bottom = y;
        path->has_point = 1;
        return;
    }
    if (x < path->left)
        path->left = x;
    if (x > path->right)
        path->right = x;
    if (y > path->top)
        path->top = y;
    if (y < path->bottom)
        path->bottom = y;
}

static void include_center_point(ShpRasterPath *path, double x, double y)
{
    if (!path->has_center_point) {
        path->center_left = path->center_right = x;
        path->center_top = path->center_bottom = y;
        path->has_center_point = 1;
        return;
    }
    if (x < path->center_left)
        path->center_left = x;
    if (x > path->center_right)
        path->center_right = x;
    if (y > path->center_top)
        path->center_top = y;
    if (y < path->center_bottom)
        path->center_bottom = y;
}

FontEngineStatus fe_shp_raster_append_segment(ShpRasterPath *path, double x1, double y1, double x2,
                                                  double y2, int joins_previous)
{
    ShpRasterSegment *replacement;
    uint32_t next;
    if (path->count >= FE_SHP_RASTER_SEGMENT_LIMIT)
        return FONT_ENGINE_INVALID_FONT;
    if (path->count == path->capacity) {
        next = path->capacity == 0u ? 32u : path->capacity * 2u;
        if (next < path->capacity || next > FE_SHP_RASTER_SEGMENT_LIMIT)
            next = FE_SHP_RASTER_SEGMENT_LIMIT;
        replacement = (ShpRasterSegment *)realloc(path->segments, (size_t)next * sizeof(*replacement));
        if (replacement == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        path->segments = replacement;
        path->capacity = next;
    }
    memset(&path->segments[path->count], 0, sizeof(*path->segments));
    path->segments[path->count].x1 = x1;
    path->segments[path->count].y1 = y1;
    path->segments[path->count].x2 = x2;
    path->segments[path->count].y2 = y2;
    path->segments[path->count].joins_previous = joins_previous;
    ++path->count;
    include_point(path, x1, y1);
    include_point(path, x2, y2);
    include_center_point(path, x1, y1);
    include_center_point(path, x2, y2);
    return FONT_ENGINE_OK;
}

static FontEngineStatus read_vector(FontEngine *engine, const FontEngineFont *font,
                                       uint64_t face_identity, uint32_t glyph_id, int vertical,
                                       FontEngineVectorCommand **out_commands, uint32_t *out_count)
{
    FontEngineStatus status;
    uint32_t count = 0u;
    FontEngineVectorCommand *commands;
    *out_commands = 0;
    *out_count = 0u;
    if (vertical)
        return font_engine_shp_vertical_vector(font, glyph_id, out_commands, out_count);
    status = font_engine_glyph_vector(engine, font, face_identity, glyph_id, 0, 0u, &count);
    if (status == FONT_ENGINE_OK) {
        return FONT_ENGINE_OK;
    }
    if (status != FONT_ENGINE_BUFFER_TOO_SMALL || count == 0u)
        return status;
    if (count > (uint32_t)(((size_t)-1) / sizeof(*commands)))
        return FONT_ENGINE_OUT_OF_MEMORY;
    commands = (FontEngineVectorCommand *)malloc((size_t)count * sizeof(*commands));
    if (commands == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    status = font_engine_glyph_vector(engine, font, face_identity, glyph_id, commands, count, &count);
    if (status != FONT_ENGINE_OK) {
        free(commands);
        return status;
    }
    *out_commands = commands;
    *out_count = count;
    return FONT_ENGINE_OK;
}

FontEngineStatus fe_shp_raster_build_path(const FontEngineVectorCommand *commands, uint32_t count,
                                              double device_scale, double subpixel_x, double subpixel_y,
                                              double flatness, ShpRasterPath *path)
{
    double x = 0.0, y = 0.0, start_x = 0.0, start_y = 0.0;
    uint32_t index;
    FontEngineStatus status;
    memset(path, 0, sizeof(*path));
    for (index = 0u; index < count; ++index) {
        const FontEngineVectorCommand *command = &commands[index];
        double x1, y1, x2, y2, x3, y3;
        switch (command->opcode) {
        case FONT_ENGINE_VECTOR_MOVE:
            x = command->x1 * device_scale + subpixel_x;
            y = command->y1 * device_scale + subpixel_y;
            start_x = x;
            start_y = y;
            include_point(path, x, y);
            include_center_point(path, x, y);
            path->continuous = 0;
            break;
        case FONT_ENGINE_VECTOR_LINE:
            x1 = command->x1 * device_scale + subpixel_x;
            y1 = command->y1 * device_scale + subpixel_y;
            status = fe_shp_raster_append_segment(path, x, y, x1, y1, path->continuous);
            if (status != FONT_ENGINE_OK)
                return status;
            x = x1;
            y = y1;
            path->continuous = 1;
            break;
        case FONT_ENGINE_VECTOR_CUBIC:
            x1 = command->x1 * device_scale + subpixel_x;
            y1 = command->y1 * device_scale + subpixel_y;
            x2 = command->x2 * device_scale + subpixel_x;
            y2 = command->y2 * device_scale + subpixel_y;
            x3 = command->x3 * device_scale + subpixel_x;
            y3 = command->y3 * device_scale + subpixel_y;
            include_point(path, x1, y1);
            include_point(path, x2, y2);
            include_center_point(path, x1, y1);
            include_center_point(path, x2, y2);
            status = fe_shp_raster_cubic(path, x, y, x1, y1, x2, y2, x3, y3, flatness, 0u);
            if (status != FONT_ENGINE_OK)
                return status;
            x = x3;
            y = y3;
            break;
        case FONT_ENGINE_VECTOR_CLOSE:
            status = fe_shp_raster_append_segment(path, x, y, start_x, start_y, path->continuous);
            if (status != FONT_ENGINE_OK)
                return status;
            path->segments[path->count - 1u].closes_subpath = 1;
            x = start_x;
            y = start_y;
            path->continuous = 1;
            break;
        case FONT_ENGINE_VECTOR_STROKE:
            path->stroke_width = command->stroke_width * device_scale;
            break;
        case FONT_ENGINE_VECTOR_FILL:
            break;
        default:
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    path->image_left = path->left - 1.0;
    path->image_top = path->top + 1.0;
    path->image_right = path->right + 1.0;
    path->image_bottom = path->bottom - 1.0;
    return fe_shp_raster_build_joins(path);
}

static FontEngineStatus set_peare_image_bounds(FontEngine *engine, const FontEngineFont *font,
                                                  uint64_t face_identity, uint32_t glyph_id, int vertical,
                                                  ShpRasterPath *path)
{
    FontEngineGlyphMetrics metrics;
    FontEngineStatus status;
    double scale;
    double ascent;
    double layout_right;
    double advance;
    if (engine == 0 || font == 0 || path == 0 || font->face_info.units_per_em <= 0.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (vertical) {
        const FontEngineReaderAbi *reader =
            font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
        uint32_t count;
        if (reader == 0 || reader->shp_glyph_vector_vertical == 0)
            return FONT_ENGINE_UNSUPPORTED;
        status = reader->shp_glyph_vector_vertical(font->shp_view, glyph_id, 0, 0u, &count, &advance);
        if (status != FONT_ENGINE_OK && status != FONT_ENGINE_BUFFER_TOO_SMALL)
            return status;
        scale = font->em_size / font->face_info.units_per_em;
        advance *= scale;
        path->image_left = fmin(path->left - path->stroke_width * 0.5, 0.0);
        path->image_right = fmax(path->right + path->stroke_width * 0.5, 0.0);
        path->image_top = fmax(path->top + path->stroke_width * 0.5, 0.0);
        path->image_bottom = fmin(path->bottom - path->stroke_width * 0.5, -advance);
        return FONT_ENGINE_OK;
    }
    memset(&metrics, 0, sizeof(metrics));
    metrics.struct_size = (uint32_t)sizeof(metrics);
    metrics.version = FONT_ENGINE_ABI_VERSION;
    status = font_engine_glyph_metrics(engine, font, face_identity, glyph_id, &metrics);
    if (status != FONT_ENGINE_OK)
        return status;
    scale = font->em_size / font->face_info.units_per_em;
    ascent = font->face_info.ascent * scale;
    advance = metrics.advance_x;
    if (!(advance > 0.0))
        advance = fmax(ascent * 0.35, path->right + scale);
    layout_right = fmax(advance, ascent);
    path->image_left = fmin(path->center_left, 0.0);
    path->image_top = fmax(path->center_top, ascent);
    path->image_right = fmax(path->center_right, layout_right);
    path->image_bottom = fmin(path->center_bottom, font->face_info.descent * scale);
    if (!(path->image_left == path->image_left && path->image_top == path->image_top &&
          path->image_right == path->image_right && path->image_bottom == path->image_bottom) ||
        path->image_left < -1.0e9 || path->image_top > 1.0e9 || path->image_right > 1.0e9 ||
        path->image_bottom < -1.0e9)
        return FONT_ENGINE_INVALID_FONT;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shp_glyph_bounds(FontEngine *engine, const FontEngineFont *font,
                                                     uint64_t face_identity, uint32_t glyph_id, double *left,
                                                     double *top, double *right, double *bottom)
{
    FontEngineVectorCommand *commands;
    ShpRasterPath path;
    FontEngineStatus status;
    uint32_t count;
    double padding;
    if (left == 0 || top == 0 || right == 0 || bottom == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = read_vector(engine, font, face_identity, glyph_id, 0, &commands, &count);
    if (status != FONT_ENGINE_OK)
        return status;
    status = fe_shp_raster_build_path(commands, count, 1.0, 0.0, 0.0, 0.05, &path);
    free(commands);
    free(path.segments);
    free(path.joins);
    if (status != FONT_ENGINE_OK)
        return status;
    if (!path.has_point) {
        *left = *top = *right = *bottom = 0.0;
        return FONT_ENGINE_OK;
    }
    /* A zero-width Type 1 stroke is a device hairline. */
    padding =
        (font->source_kind == FONT_ENGINE_SOURCE_TYPE1 && path.stroke_width == 0.0 ? 1.0
                                                                                       : path.stroke_width) *
        0.5;
    *left = path.left - padding;
    *top = path.top + padding;
    *right = path.right + padding;
    *bottom = path.bottom - padding;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shp_image_bounds(FontEngine *engine, const FontEngineFont *font,
                                                     uint64_t face_identity, uint32_t glyph_id, int vertical,
                                                     double *left, double *top, double *right, double *bottom)
{
    FontEngineVectorCommand *commands;
    ShpRasterPath path;
    FontEngineStatus status;
    uint32_t count;
    if (left == 0 || top == 0 || right == 0 || bottom == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = read_vector(engine, font, face_identity, glyph_id, vertical, &commands, &count);
    if (status != FONT_ENGINE_OK)
        return status;
    status = fe_shp_raster_build_path(commands, count, 1.0, 0.0, 0.0, 0.05, &path);
    free(commands);
    free(path.segments);
    free(path.joins);
    if (status != FONT_ENGINE_OK)
        return status;
    if (!path.has_point) {
        *left = *top = *right = *bottom = 0.0;
        return FONT_ENGINE_OK;
    }
    status = set_peare_image_bounds(engine, font, face_identity, glyph_id, vertical, &path);
    if (status != FONT_ENGINE_OK)
        return status;
    *left = path.image_left;
    *top = path.image_top;
    *right = path.image_right;
    *bottom = path.image_bottom;
    return FONT_ENGINE_OK;
}

static FontEngineStatus shp_rasterize(FontEngine *engine, const FontEngineFont *font,
                                         uint64_t face_identity, uint32_t glyph_id, double device_scale,
                                         double subpixel_x, double subpixel_y,
                                         const FontEngineGlyphRenderOptions *options,
                                         unsigned char *coverage, int width, int height, int stride,
                                         int *out_origin_x, int *out_origin_y, int image_crop)
{
    FontEngineVectorCommand *commands;
    ShpRasterPath path;
    FontEngineStatus status;
    double origin_x, origin_y;
    uint32_t count;
    int row, option_flags = 0;
    if (width < 0 || height < 0 || stride < width || out_origin_x == 0 || out_origin_y == 0 ||
        (width != 0 && height != 0 && coverage == 0) || device_scale <= 0.0 || device_scale > 1000000.0 ||
        subpixel_x < -1000000.0 || subpixel_x > 1000000.0 || subpixel_y < -1000000.0 ||
        subpixel_y > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (options != 0) {
        if (options->struct_size < FONT_ENGINE_GLYPH_RENDER_OPTIONS_BASE_SIZE ||
            options->version != FONT_ENGINE_ABI_VERSION ||
            (options->flags & ~(FONT_ENGINE_RENDER_HINTED | FONT_ENGINE_RENDER_MONOCHROME |
                                FONT_ENGINE_RENDER_NO_ANTIALIAS | FONT_ENGINE_RENDER_GRAYSCALE |
                                FONT_ENGINE_RENDER_NO_HINTING | FONT_ENGINE_RENDER_SHP_VERTICAL)) !=
                0u)
            return FONT_ENGINE_INVALID_ARGUMENT;
        option_flags = (int)options->flags;
    }
    if ((option_flags & FONT_ENGINE_RENDER_HINTED) != 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = read_vector(engine, font, face_identity, glyph_id,
                         (option_flags & FONT_ENGINE_RENDER_SHP_VERTICAL) != 0, &commands, &count);
    if (status != FONT_ENGINE_OK)
        return status;
    status = fe_shp_raster_build_path(commands, count, device_scale, subpixel_x, subpixel_y, 0.05, &path);
    free(commands);
    if (status != FONT_ENGINE_OK) {
        free(path.segments);
        free(path.joins);
        return status;
    }
    if (!path.has_point) {
        *out_origin_x = 0;
        *out_origin_y = 0;
        free(path.segments);
        free(path.joins);
        return FONT_ENGINE_OK;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_TYPE1 && path.stroke_width == 0.0)
        path.stroke_width = 1.0;
    if (image_crop) {
        status = set_peare_image_bounds(engine, font, face_identity, glyph_id,
                                        (option_flags & FONT_ENGINE_RENDER_SHP_VERTICAL) != 0, &path);
        if (status != FONT_ENGINE_OK) {
            free(path.segments);
            free(path.joins);
            return status;
        }
    }
    path.left -= path.stroke_width * 0.5;
    path.right += path.stroke_width * 0.5;
    path.top += path.stroke_width * 0.5;
    path.bottom -= path.stroke_width * 0.5;
    origin_x = floor(image_crop ? path.image_left : path.left);
    origin_y = floor(-(image_crop ? path.image_top : path.top));
    if (origin_x < -2147483648.0 || origin_x > 2147483647.0 || origin_y < -2147483648.0 ||
        origin_y > 2147483647.0) {
        free(path.segments);
        free(path.joins);
        return FONT_ENGINE_INVALID_ARGUMENT;
    }
    *out_origin_x = (int)origin_x;
    *out_origin_y = (int)origin_y;
    if (width != 0 && height != 0)
        for (row = 0; row < height; ++row)
            memset(coverage + (size_t)row * (size_t)stride, 0, (size_t)width);
    if (path.stroke_width <= 0.0 || width == 0 || height == 0) {
        free(path.segments);
        free(path.joins);
        return FONT_ENGINE_OK;
    }
    status = font_engine_shp_rasterize_stroke_coverage(
        path.segments, path.count, path.joins, path.join_count, path.stroke_width, *out_origin_x,
        *out_origin_y, coverage, width, height, stride,
        (uint32_t)option_flags & ~FONT_ENGINE_RENDER_SHP_VERTICAL);
    free(path.segments);
    free(path.joins);
    return status;
}

FontEngineStatus font_engine_shp_rasterize(FontEngine *engine, const FontEngineFont *font,
                                                  uint64_t face_identity, uint32_t glyph_id,
                                                  double device_scale, double subpixel_x, double subpixel_y,
                                                  const FontEngineGlyphRenderOptions *options,
                                                  unsigned char *coverage, int width, int height, int stride,
                                                  int *out_origin_x, int *out_origin_y)
{
    return shp_rasterize(engine, font, face_identity, glyph_id, device_scale, subpixel_x, subpixel_y, options,
                         coverage, width, height, stride, out_origin_x, out_origin_y, 0);
}

FontEngineStatus font_engine_shp_rasterize_image(FontEngine *engine, const FontEngineFont *font,
                                                        uint64_t face_identity, uint32_t glyph_id,
                                                        const FontEngineGlyphRenderOptions *options,
                                                        unsigned char *coverage, int width, int height,
                                                        int stride, int *out_origin_x, int *out_origin_y)
{
    return shp_rasterize(engine, font, face_identity, glyph_id, 1.0, 0.0, 0.0, options, coverage, width,
                         height, stride, out_origin_x, out_origin_y, 1);
}
