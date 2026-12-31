#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineSfntSvgBuild.h"
#include "fontengine/core/FontEngineRasterize.h"
#include "fontengine/core/FontEngineFallback.h"
#include "fontengine/core/FontEngineRasterArea.h"
#include "fontengine/core/FontEngineGlyphImageTransform.h"
#include "fontengine/core/FontEngineHintedOutline.h"
#include "fontengine/reader/SfntOutline.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define FE_FONT_RASTER_MAX_EDGES 262144u
#define FE_FONT_RASTER_MAX_EXTENT 32767
#define FE_FONT_RASTER_FLATNESS 0.05
#define FE_FONT_RASTER_INLINE_EDGES 64u

typedef struct FontRasterPoint {
    double x;
    double y;
} FontRasterPoint;

typedef struct FontRasterPath {
    FontRasterEdge *edges;
    uint32_t count;
    uint32_t capacity;
    FontRasterEdge inline_edges[FE_FONT_RASTER_INLINE_EDGES];
} FontRasterPath;

static void raster_path_initialize(FontRasterPath *path)
{
    path->edges = path->inline_edges;
    path->count = 0u;
    path->capacity = FE_FONT_RASTER_INLINE_EDGES;
}
static void raster_path_release(FontRasterPath *path)
{
    if (path->edges != path->inline_edges)
        free(path->edges);
    path->edges = path->inline_edges;
    path->count = 0u;
    path->capacity = FE_FONT_RASTER_INLINE_EDGES;
}
static int raster_finite(double value)
{
    return value == value && value <= 1.0e12 && value >= -1.0e12;
}
static int point_within_flatness(FontRasterPoint start, FontRasterPoint end, FontRasterPoint point)
{
    double dx = end.x - start.x;
    double dy = end.y - start.y;
    double length = dx * dx + dy * dy;
    double px = point.x - start.x, py = point.y - start.y;
    double projection = px * dx + py * dy;
    const double flatness_squared = FE_FONT_RASTER_FLATNESS * FE_FONT_RASTER_FLATNESS;
    if (projection <= 0.0)
        return px * px + py * py <= flatness_squared;
    if (projection >= length) {
        px = point.x - end.x;
        py = point.y - end.y;
        return px * px + py * py <= flatness_squared;
    }
    dx = dx * py - px * dy;
    return dx * dx <= flatness_squared * length;
}
static int append_raster_edge(FontRasterPath *path, FontRasterPoint start, FontRasterPoint end)
{
    FontRasterEdge *edges;
    uint32_t capacity;
    if (!raster_finite(start.x) || !raster_finite(start.y) || !raster_finite(end.x) || !raster_finite(end.y))
        return 0;
    if (path->count >= FE_FONT_RASTER_MAX_EDGES)
        return 0;
    if (path->count == path->capacity) {
        capacity = path->capacity == 0u ? 64u : path->capacity * 2u;
        if (capacity < path->capacity || capacity > FE_FONT_RASTER_MAX_EDGES)
            capacity = FE_FONT_RASTER_MAX_EDGES;
        if ((size_t)capacity > ((size_t)-1) / sizeof(*edges))
            return 0;
        if (path->edges == path->inline_edges) {
            edges = (FontRasterEdge *)malloc((size_t)capacity * sizeof(*edges));
            if (edges != 0)
                memcpy(edges, path->inline_edges, (size_t)path->count * sizeof(*edges));
        } else
            edges = (FontRasterEdge *)realloc(path->edges, (size_t)capacity * sizeof(*edges));
        if (edges == 0)
            return 0;
        path->edges = edges;
        path->capacity = capacity;
    }
    path->edges[path->count].start_x = start.x;
    path->edges[path->count].start_y = start.y;
    path->edges[path->count].end_x = end.x;
    path->edges[path->count].end_y = end.y;
    path->edges[path->count].winding = end.y > start.y ? 1 : -1;
    ++path->count;
    return 1;
}
static int flatten_quadratic(FontRasterPath *path, FontRasterPoint start, FontRasterPoint control,
                             FontRasterPoint end, uint32_t depth)
{
    FontRasterPoint first, middle, last;
    if (depth >= 12u || point_within_flatness(start, end, control))
        return append_raster_edge(path, start, end);
    first.x = (start.x + control.x) * 0.5;
    first.y = (start.y + control.y) * 0.5;
    last.x = (control.x + end.x) * 0.5;
    last.y = (control.y + end.y) * 0.5;
    middle.x = (first.x + last.x) * 0.5;
    middle.y = (first.y + last.y) * 0.5;
    return flatten_quadratic(path, start, first, middle, depth + 1u) &&
           flatten_quadratic(path, middle, last, end, depth + 1u);
}
static int flatten_cubic(FontRasterPath *path, FontRasterPoint start, FontRasterPoint control_one,
                         FontRasterPoint control_two, FontRasterPoint end, uint32_t depth)
{
    FontRasterPoint first, second, third, fourth, fifth, middle;
    if (depth >= 12u ||
        (point_within_flatness(start, end, control_one) && point_within_flatness(start, end, control_two)))
        return append_raster_edge(path, start, end);
    first.x = (start.x + control_one.x) * 0.5;
    first.y = (start.y + control_one.y) * 0.5;
    second.x = (control_one.x + control_two.x) * 0.5;
    second.y = (control_one.y + control_two.y) * 0.5;
    third.x = (control_two.x + end.x) * 0.5;
    third.y = (control_two.y + end.y) * 0.5;
    fourth.x = (first.x + second.x) * 0.5;
    fourth.y = (first.y + second.y) * 0.5;
    fifth.x = (second.x + third.x) * 0.5;
    fifth.y = (second.y + third.y) * 0.5;
    middle.x = (fourth.x + fifth.x) * 0.5;
    middle.y = (fourth.y + fifth.y) * 0.5;
    return flatten_cubic(path, start, first, fourth, middle, depth + 1u) &&
           flatten_cubic(path, middle, fifth, third, end, depth + 1u);
}
static int add_outline_commands(FontRasterPath *path, const FontEngineOutlineCommand *commands,
                                uint32_t command_count, double device_scale, double subpixel_x,
                                double subpixel_y, int origin_x, int origin_y)
{
    FontRasterPoint current, contour_start;
    uint32_t index;
    int active = 0;
    memset(&current, 0, sizeof(current));
    memset(&contour_start, 0, sizeof(contour_start));
    for (index = 0u; index < command_count; ++index) {
        const FontEngineOutlineCommand *command = &commands[index];
        FontRasterPoint end, control_one, control_two;
        if (command->opcode == FONT_ENGINE_OUTLINE_MOVE) {
            if (active && !append_raster_edge(path, current, contour_start))
                return 0;
            current.x = command->x1 * device_scale + subpixel_x - origin_x;
            current.y = -command->y1 * device_scale + subpixel_y - origin_y;
            contour_start = current;
            active = 1;
        } else if (command->opcode == FONT_ENGINE_OUTLINE_CLOSE) {
            if (active && !append_raster_edge(path, current, contour_start))
                return 0;
            current = contour_start;
            active = 0;
        } else {
            if (!active)
                return 0;
            if (command->opcode == FONT_ENGINE_OUTLINE_LINE) {
                end.x = command->x1 * device_scale + subpixel_x - origin_x;
                end.y = -command->y1 * device_scale + subpixel_y - origin_y;
                if (!append_raster_edge(path, current, end))
                    return 0;
                current = end;
            } else if (command->opcode == FONT_ENGINE_OUTLINE_QUADRATIC) {
                control_one.x = command->x1 * device_scale + subpixel_x - origin_x;
                control_one.y = -command->y1 * device_scale + subpixel_y - origin_y;
                end.x = command->x2 * device_scale + subpixel_x - origin_x;
                end.y = -command->y2 * device_scale + subpixel_y - origin_y;
                if (!flatten_quadratic(path, current, control_one, end, 0u))
                    return 0;
                current = end;
            } else if (command->opcode == FONT_ENGINE_OUTLINE_CUBIC) {
                control_one.x = command->x1 * device_scale + subpixel_x - origin_x;
                control_one.y = -command->y1 * device_scale + subpixel_y - origin_y;
                control_two.x = command->x2 * device_scale + subpixel_x - origin_x;
                control_two.y = -command->y2 * device_scale + subpixel_y - origin_y;
                end.x = command->x3 * device_scale + subpixel_x - origin_x;
                end.y = -command->y3 * device_scale + subpixel_y - origin_y;
                if (!flatten_cubic(path, current, control_one, control_two, end, 0u))
                    return 0;
                current = end;
            } else
                return 0;
        }
    }
    if (active && !append_raster_edge(path, current, contour_start))
        return 0;
    return 1;
}
static FontEngineStatus
rasterize_outline_commands_internal(const FontEngineOutlineCommand *commands, uint32_t command_count,
                                    double device_scale, int origin_x, int origin_y, double subpixel_x,
                                    double subpixel_y, unsigned char *coverage, int width, int height,
                                    int stride, uint32_t option_flags, int use_tt_scan, uint16_t scan_control,
                                    uint16_t scan_type, double ppem)
{
    FontRasterPath path;
    FontEngineStatus status;
    int row;
    if ((command_count != 0u && commands == 0) || (width != 0 && height != 0 && coverage == 0) || width < 0 ||
        height < 0 || stride < width || width > FE_FONT_RASTER_MAX_EXTENT ||
        height > FE_FONT_RASTER_MAX_EXTENT || !raster_finite(device_scale) || device_scale <= 0.0 ||
        device_scale > 1000000.0 ||
        (option_flags & ~(FONT_ENGINE_RENDER_MONOCHROME | FONT_ENGINE_RENDER_NO_ANTIALIAS |
                          FONT_ENGINE_INTERNAL_FILL_EVEN_ODD | FONT_ENGINE_INTERNAL_SCANLINE |
                          FONT_ENGINE_INTERNAL_EXACT_FILL | FONT_ENGINE_INTERNAL_SCANLINE_CENTER |
                          FONT_ENGINE_INTERNAL_LCD_MASK)) != 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (width == 0 || height == 0 || command_count == 0u)
        return FONT_ENGINE_OK;
    raster_path_initialize(&path);
    if (!add_outline_commands(&path, commands, command_count, device_scale, subpixel_x, subpixel_y, origin_x,
                              origin_y)) {
        raster_path_release(&path);
        return FONT_ENGINE_INVALID_FONT;
    }
    if ((option_flags & FONT_ENGINE_INTERNAL_LCD) != 0u) {
        status =
            font_engine_rasterize_lcd_edges(path.edges, path.count, coverage, width, height, stride,
                                                (option_flags & FONT_ENGINE_INTERNAL_LCD_SYMMETRIC) != 0u,
                                                (option_flags & FONT_ENGINE_INTERNAL_LCD_BGR) != 0u);
        raster_path_release(&path);
        return status;
    }
    if (path.count == 0u) {
        for (row = 0; row < height; ++row)
            memset(coverage + (size_t)row * (size_t)stride, 0, (size_t)width);
        raster_path_release(&path);
        return FONT_ENGINE_OK;
    }
    if ((option_flags & (FONT_ENGINE_INTERNAL_SCANLINE | FONT_ENGINE_INTERNAL_SCANLINE_CENTER)) != 0u)
        status = font_engine_rasterize_scanline_edges(
            path.edges, path.count, coverage, width, height, stride,
            (option_flags & FONT_ENGINE_INTERNAL_SCANLINE_CENTER) != 0u ? 0.5 : 0.0);
    else if (!use_tt_scan && (option_flags & (FONT_ENGINE_INTERNAL_FILL_EVEN_ODD |
                                              FONT_ENGINE_INTERNAL_EXACT_FILL)) != 0u)
        status = font_engine_rasterize_exact_fill(path.edges, path.count, coverage, width, height, stride,
                                                      option_flags);
    else if (use_tt_scan)
        status = font_engine_rasterize_area_edges_with_tt_scan(path.edges, path.count, coverage, width,
                                                                   height, stride, option_flags, scan_control,
                                                                   scan_type, ppem);
    else
        status = font_engine_rasterize_area_edges(path.edges, path.count, coverage, width, height, stride,
                                                      option_flags);
    raster_path_release(&path);
    return status;
}
FontEngineStatus font_engine_rasterize_outline_commands(const FontEngineOutlineCommand *commands,
                                                               uint32_t command_count, double device_scale,
                                                               int origin_x, int origin_y,
                                                               unsigned char *coverage, int width, int height,
                                                               int stride, uint32_t option_flags)
{
    return rasterize_outline_commands_internal(commands, command_count, device_scale, origin_x, origin_y, 0.0,
                                               0.0, coverage, width, height, stride, option_flags, 0, 0u, 0u,
                                               0.0);
}

FontEngineStatus font_engine_rasterize_outline_commands_phase(
    const FontEngineOutlineCommand *commands, uint32_t command_count, double device_scale, int origin_x,
    int origin_y, double subpixel_x, double subpixel_y, unsigned char *coverage, int width, int height,
    int stride, uint32_t option_flags)
{
    if (!raster_finite(subpixel_x) || !raster_finite(subpixel_y) || fabs(subpixel_x) > 1.0 ||
        fabs(subpixel_y) > 1.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    return rasterize_outline_commands_internal(commands, command_count, device_scale, origin_x, origin_y,
                                               subpixel_x, subpixel_y, coverage, width, height, stride,
                                               option_flags, 0, 0u, 0u, 0.0);
}

/* Flatten each independent path before intersecting its filled area. */
FontEngineStatus font_engine_rasterize_clipped_commands(const FontEngineOutlineCommand *commands,
                                                               const uint32_t *ends, const uint32_t *rules,
                                                               uint32_t groups, double scale, int origin_x,
                                                               int origin_y, double phase_x, double phase_y,
                                                               unsigned char *coverage, int width, int height,
                                                               int stride, uint32_t flags)
{
    FontRasterPath path;
    uint32_t edge_ends[65], i, start = 0u;
    FontEngineStatus status;
    int y;
    if (commands == 0 || ends == 0 || rules == 0 || groups == 0u || groups > 65u || width < 0 || height < 0 ||
        stride < width || (width != 0 && height != 0 && coverage == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    for (y = 0; y < height; ++y)
        memset(coverage + (size_t)y * (size_t)stride, 0, (size_t)width);
    raster_path_initialize(&path);
    for (i = 0u; i < groups; ++i) {
        if (ends[i] < start || !add_outline_commands(&path, commands + start, ends[i] - start, scale, phase_x,
                                                     phase_y, origin_x, origin_y)) {
            raster_path_release(&path);
            return FONT_ENGINE_INVALID_FONT;
        }
        edge_ends[i] = path.count;
        start = ends[i];
    }
    status = font_engine_rasterize_exact_intersection(path.edges, path.count, edge_ends, rules, groups,
                                                          coverage, width, height, stride, flags);
    raster_path_release(&path);
    return status;
}

FontEngineStatus font_engine_rasterize_outline_commands_with_tt_scan(
    const FontEngineOutlineCommand *commands, uint32_t command_count, int origin_x, int origin_y,
    double subpixel_x, double subpixel_y, unsigned char *coverage, int width, int height, int stride,
    uint32_t option_flags, uint16_t scan_control, uint16_t scan_type, double ppem)
{
    return rasterize_outline_commands_internal(commands, command_count, 1.0, origin_x, origin_y, subpixel_x,
                                               subpixel_y, coverage, width, height, stride, option_flags, 1,
                                               scan_control, scan_type, ppem);
}

FontEngineStatus font_engine_rasterize_glyph(FontEngine *engine, const FontEngineFont *font,
                                                    uint64_t face_identity, uint32_t glyph_id,
                                                    double device_scale, double subpixel_x, double subpixel_y,
                                                    const FontEngineGlyphRenderOptions *options,
                                                    unsigned char *coverage, int width, int height,
                                                    int stride, int *out_origin_x, int *out_origin_y)
{
    FontEngineOutlineCommand *commands = 0;
    FontEngineStatus status;
    const FontEngineFont *selected_font;
    double left = 0.0, top = 0.0, right = 0.0, bottom = 0.0, origin_x, origin_y, ppem = 0.0;
    uint32_t command_count = 0u;
    int row, option_flags = 0, hinted = 0;
    uint16_t scan_control = 0u, scan_type = 0u;
    if (out_origin_x == 0 || out_origin_y == 0 || width < 0 || height < 0 || stride < width ||
        width > FE_FONT_RASTER_MAX_EXTENT || height > FE_FONT_RASTER_MAX_EXTENT ||
        (width != 0 && height != 0 && coverage == 0) || !raster_finite(device_scale) || device_scale <= 0.0 ||
        device_scale > 1000000.0 || !raster_finite(subpixel_x) || !raster_finite(subpixel_y) ||
        fabs(subpixel_x) > 1000000.0 || fabs(subpixel_y) > 1000000.0 ||
        (height != 0 && (size_t)stride > ((size_t)-1) / (size_t)height))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (options != 0) {
        if (options->struct_size < FONT_ENGINE_GLYPH_RENDER_OPTIONS_BASE_SIZE ||
            options->version != FONT_ENGINE_ABI_VERSION ||
            (options->flags & ~(FONT_ENGINE_RENDER_HINTED | FONT_ENGINE_RENDER_MONOCHROME |
                                FONT_ENGINE_RENDER_NO_ANTIALIAS | FONT_ENGINE_RENDER_GRAYSCALE |
                                FONT_ENGINE_RENDER_NO_HINTING | FONT_ENGINE_RENDER_SHP_VERTICAL)) !=
                0u ||
            (options->flags & (FONT_ENGINE_RENDER_HINTED | FONT_ENGINE_RENDER_NO_HINTING)) ==
                (FONT_ENGINE_RENDER_HINTED | FONT_ENGINE_RENDER_NO_HINTING) ||
            ((options->flags & FONT_ENGINE_RENDER_GRAYSCALE) != 0u &&
             (options->flags & (FONT_ENGINE_RENDER_MONOCHROME | FONT_ENGINE_RENDER_NO_ANTIALIAS)) !=
                 0u))
            return FONT_ENGINE_INVALID_ARGUMENT;
        hinted = (options->flags & FONT_ENGINE_RENDER_HINTED) != 0u;
        option_flags =
            (int)(options->flags & (FONT_ENGINE_RENDER_MONOCHROME | FONT_ENGINE_RENDER_NO_ANTIALIAS));
    }
    if (font != 0 && face_identity != font->face_identity) {
        selected_font = font_engine_font_for_face(font, face_identity);
        if (selected_font == 0)
            return FONT_ENGINE_INVALID_ARGUMENT;
        return font_engine_rasterize_glyph(engine, selected_font, face_identity, glyph_id, device_scale,
                                               subpixel_x, subpixel_y, options, coverage, width, height,
                                               stride, out_origin_x, out_origin_y);
    }
    if (options != 0 && (options->flags & FONT_ENGINE_RENDER_SHP_VERTICAL) != 0u &&
        (font == 0 || font->source_kind != FONT_ENGINE_SOURCE_SHP))
        return FONT_ENGINE_UNSUPPORTED;
    if (font && font->source_kind == FONT_ENGINE_SOURCE_SVG_FONT) {
        status = font_engine_svg_rasterize((FontEngineFont *)font, glyph_id, device_scale, subpixel_x,
                                               subpixel_y, options, coverage, width, height, stride,
                                               out_origin_x, out_origin_y);
        if (status != FONT_ENGINE_NOT_FOUND)
            return status;
    }
    if (hinted && (font == 0 || (font->source_kind != FONT_ENGINE_SOURCE_SFNT &&
                                 font->source_kind != FONT_ENGINE_SOURCE_TYPE1)))
        return FONT_ENGINE_UNSUPPORTED;
    if (font != 0 && font->source_kind == FONT_ENGINE_SOURCE_SHP)
        return font_engine_shp_rasterize(engine, font, face_identity, glyph_id, device_scale, subpixel_x,
                                             subpixel_y, options, coverage, width, height, stride,
                                             out_origin_x, out_origin_y);
    if (font != 0 && font->source_kind == FONT_ENGINE_SOURCE_TYPE1 && font->type1_paint_type == 2u)
        return font_engine_shp_rasterize(engine, font, face_identity, glyph_id, device_scale, subpixel_x,
                                             subpixel_y, options, coverage, width, height, stride,
                                             out_origin_x, out_origin_y);
    if (font != 0 && font->source_kind == FONT_ENGINE_SOURCE_TYPE3) {
        status =
            font_engine_type3_bounds(engine, font, face_identity, glyph_id, &left, &top, &right, &bottom);
        if (status != FONT_ENGINE_OK)
            return status;
        origin_x = floor(left * device_scale + subpixel_x);
        origin_y = floor(-top * device_scale + subpixel_y);
        if (!raster_finite(origin_x) || !raster_finite(origin_y) || origin_x < -2147483648.0 ||
            origin_x > 2147483647.0 || origin_y < -2147483648.0 || origin_y > 2147483647.0)
            return FONT_ENGINE_INVALID_ARGUMENT;
        *out_origin_x = (int)origin_x;
        *out_origin_y = (int)origin_y;
        if (width != 0 && height != 0)
            for (row = 0; row < height; ++row)
                memset(coverage + (size_t)row * (size_t)stride, 0, (size_t)width);
        return font_engine_type3_rasterize(engine, font, face_identity, glyph_id, device_scale,
                                               subpixel_x, subpixel_y, *out_origin_x, *out_origin_y, coverage,
                                               width, height, stride, (uint32_t)option_flags);
    }
    if (hinted) {
        uint32_t index;
        ppem = font->em_size * device_scale;
        status = font_engine_hinted_outline(font, glyph_id, ppem, options->flags, 0, 0u, &command_count,
                                                &scan_control, &scan_type);
        if (status == FONT_ENGINE_BUFFER_TOO_SMALL) {
            if ((size_t)command_count > (size_t)-1 / sizeof(*commands))
                return FONT_ENGINE_OUT_OF_MEMORY;
            commands = (FontEngineOutlineCommand *)malloc((size_t)command_count * sizeof(*commands));
            if (commands == 0)
                return FONT_ENGINE_OUT_OF_MEMORY;
            status = font_engine_hinted_outline(font, glyph_id, ppem, options->flags, commands,
                                                    command_count, &command_count, &scan_control, &scan_type);
        }
        if (status == FONT_ENGINE_OK) {
            double scale = ppem / font->face_info.units_per_em;
            if (!(scale > 0.0) || scale > 1000000.0)
                status = FONT_ENGINE_INVALID_ARGUMENT;
            else {
                for (index = 0u; index < command_count; ++index)
                    font_engine_glyph_image_scale_command(&commands[index], scale);
                status =
                    font_engine_measure_outline(commands, command_count, &left, &top, &right, &bottom);
            }
        }
        if (status != FONT_ENGINE_OK) {
            free(commands);
            return status;
        }
        /* Hinted commands are now in device pixels. */
        device_scale = 1.0;
    } else
        status = font_engine_glyph_outline(engine, font, face_identity, glyph_id, 0, 0u, &command_count);
    if (!hinted) {
        if (status == FONT_ENGINE_OK && command_count == 0u) {
            status = font_engine_measure_outline(0, 0u, &left, &top, &right, &bottom);
            if (status != FONT_ENGINE_OK)
                return status;
        } else {
            if (status != FONT_ENGINE_BUFFER_TOO_SMALL)
                return status;
            if (command_count > (uint32_t)(((size_t)-1) / sizeof(*commands)))
                return FONT_ENGINE_OUT_OF_MEMORY;
            commands = (FontEngineOutlineCommand *)malloc((size_t)command_count * sizeof(*commands));
            if (commands == 0)
                return FONT_ENGINE_OUT_OF_MEMORY;
            status = font_engine_glyph_outline(engine, font, face_identity, glyph_id, commands,
                                                   command_count, &command_count);
            if (status == FONT_ENGINE_OK)
                status =
                    font_engine_measure_outline(commands, command_count, &left, &top, &right, &bottom);
            if (status != FONT_ENGINE_OK) {
                free(commands);
                return status;
            }
        }
    }
    origin_x = floor(left * device_scale + subpixel_x);
    origin_y = floor(-top * device_scale + subpixel_y);
    if (!raster_finite(origin_x) || !raster_finite(origin_y) || origin_x < -2147483648.0 ||
        origin_x > 2147483647.0 || origin_y < -2147483648.0 || origin_y > 2147483647.0) {
        free(commands);
        return FONT_ENGINE_INVALID_ARGUMENT;
    }
    *out_origin_x = (int)origin_x;
    *out_origin_y = (int)origin_y;
    if (width == 0 || height == 0) {
        free(commands);
        return FONT_ENGINE_OK;
    }
    for (row = 0; row < height; ++row)
        memset(coverage + (size_t)row * (size_t)stride, 0, (size_t)width);
    if (command_count == 0u)
        return FONT_ENGINE_OK;
    if (hinted) {
        uint32_t flags = (uint32_t)option_flags | font_engine_glyph_image_fill_flags(font, glyph_id);
        status = font_engine_rasterize_outline_commands_with_tt_scan(
            commands, command_count, *out_origin_x, *out_origin_y, subpixel_x, subpixel_y, coverage, width,
            height, stride, flags, scan_control, scan_type, ppem);
        free(commands);
        return status;
    }
    if (font->source_kind == FONT_ENGINE_SOURCE_TYPE3) {
        free(commands);
        return font_engine_type3_rasterize(engine, font, face_identity, glyph_id, device_scale,
                                               subpixel_x, subpixel_y, *out_origin_x, *out_origin_y, coverage,
                                               width, height, stride, (uint32_t)option_flags);
    }
    option_flags |= (int)font_engine_glyph_image_fill_flags(font, glyph_id);
    status = rasterize_outline_commands_internal(commands, command_count, device_scale, *out_origin_x,
                                                 *out_origin_y, subpixel_x, subpixel_y, coverage, width,
                                                 height, stride, (uint32_t)option_flags, 0, 0u, 0u, 0.0);
    free(commands);
    return status;
}
