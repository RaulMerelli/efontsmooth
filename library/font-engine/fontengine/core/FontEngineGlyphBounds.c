#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineSfntSvgBuild.h"
#include "fontengine/core/FontEngineAmigaAnimFont.h"
#include "fontengine/core/FontEngineFallback.h"
#include "fontengine/core/FontEngineBitmapGlyphMetrics.h"
#include "fontengine/core/FontEngineSfntMacBitmap.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include "fontengine/reader/SfntCompositeMetrics.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct FontEngineBoundsAccumulator {
    double left;
    double top;
    double right;
    double bottom;
    int has_point;
} FontEngineBoundsAccumulator;

static void include_point(FontEngineBoundsAccumulator *bounds, double x, double y)
{
    if (!bounds->has_point) {
        bounds->left = bounds->right = x;
        bounds->top = bounds->bottom = y;
        bounds->has_point = 1;
        return;
    }
    if (x < bounds->left)
        bounds->left = x;
    if (x > bounds->right)
        bounds->right = x;
    if (y > bounds->top)
        bounds->top = y;
    if (y < bounds->bottom)
        bounds->bottom = y;
}

static double quadratic_value(double start, double control, double end, double t)
{
    double inverse = 1.0 - t;
    return inverse * inverse * start + 2.0 * inverse * t * control + t * t * end;
}

static void include_quadratic_extremum(FontEngineBoundsAccumulator *bounds, double x0, double y0,
                                       double x1, double y1, double x2, double y2, int x_axis)
{
    double start = x_axis ? x0 : y0;
    double control = x_axis ? x1 : y1;
    double end = x_axis ? x2 : y2;
    double denominator, numerator, t;
    /* A control point between the endpoints cannot create an extremum. */
    if ((control >= start && control <= end) || (control >= end && control <= start))
        return;
    denominator = start - 2.0 * control + end;
    numerator = start - control;
    if (denominator == 0.0)
        return;
    t = numerator / denominator;
    if (t <= 0.0 || t >= 1.0)
        return;
    include_point(bounds, quadratic_value(x0, x1, x2, t), quadratic_value(y0, y1, y2, t));
}

static void include_cubic_extrema_for_axis(FontEngineBoundsAccumulator *bounds, double x0, double y0,
                                           double x1, double y1, double x2, double y2, double x3, double y3,
                                           int x_axis)
{
    double p0 = x_axis ? x0 : y0;
    double p1 = x_axis ? x1 : y1;
    double p2 = x_axis ? x2 : y2;
    double p3 = x_axis ? x3 : y3;
    double a = -p0 + 3.0 * p1 - 3.0 * p2 + p3;
    double b = 2.0 * (p0 - 2.0 * p1 + p2);
    double c = p1 - p0;
    double roots[2];
    uint32_t root_count = 0u;
    uint32_t index;
    if (a == 0.0) {
        if (b != 0.0)
            roots[root_count++] = -c / b;
    } else {
        double discriminant = b * b - 4.0 * a * c;
        if (discriminant >= 0.0) {
            double square_root = sqrt(discriminant);
            roots[root_count++] = (-b - square_root) / (2.0 * a);
            if (square_root != 0.0)
                roots[root_count++] = (-b + square_root) / (2.0 * a);
        }
    }
    for (index = 0u; index < root_count; ++index) {
        double t = roots[index];
        double inverse;
        double x, y;
        if (t <= 0.0 || t >= 1.0)
            continue;
        inverse = 1.0 - t;
        x = inverse * inverse * inverse * x0 + 3.0 * inverse * inverse * t * x1 + 3.0 * inverse * t * t * x2 +
            t * t * t * x3;
        y = inverse * inverse * inverse * y0 + 3.0 * inverse * inverse * t * y1 + 3.0 * inverse * t * t * y2 +
            t * t * t * y3;
        include_point(bounds, x, y);
    }
}

FontEngineStatus font_engine_measure_outline(const FontEngineOutlineCommand *commands,
                                                    uint32_t command_count, double *left, double *top,
                                                    double *right, double *bottom)
{
    FontEngineBoundsAccumulator bounds;
    uint32_t index;
    double current_x = 0.0, current_y = 0.0, start_x = 0.0, start_y = 0.0;
    if (left == 0 || top == 0 || right == 0 || bottom == 0 || (command_count != 0u && commands == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    bounds.left = bounds.top = bounds.right = bounds.bottom = 0.0;
    bounds.has_point = 0;
    for (index = 0u; index < command_count; ++index) {
        const FontEngineOutlineCommand *command = &commands[index];
        if (command->opcode == FONT_ENGINE_OUTLINE_MOVE) {
            current_x = start_x = command->x1;
            current_y = start_y = command->y1;
            include_point(&bounds, current_x, current_y);
        } else if (command->opcode == FONT_ENGINE_OUTLINE_LINE) {
            current_x = command->x1;
            current_y = command->y1;
            include_point(&bounds, current_x, current_y);
        } else if (command->opcode == FONT_ENGINE_OUTLINE_QUADRATIC) {
            include_point(&bounds, command->x2, command->y2);
            include_quadratic_extremum(&bounds, current_x, current_y, command->x1, command->y1, command->x2,
                                       command->y2, 0);
            include_quadratic_extremum(&bounds, current_x, current_y, command->x1, command->y1, command->x2,
                                       command->y2, 1);
            current_x = command->x2;
            current_y = command->y2;
        } else if (command->opcode == FONT_ENGINE_OUTLINE_CUBIC) {
            include_point(&bounds, command->x3, command->y3);
            include_cubic_extrema_for_axis(&bounds, current_x, current_y, command->x1, command->y1,
                                           command->x2, command->y2, command->x3, command->y3, 0);
            include_cubic_extrema_for_axis(&bounds, current_x, current_y, command->x1, command->y1,
                                           command->x2, command->y2, command->x3, command->y3, 1);
            current_x = command->x3;
            current_y = command->y3;
        } else if (command->opcode == FONT_ENGINE_OUTLINE_CLOSE) {
            current_x = start_x;
            current_y = start_y;
            include_point(&bounds, current_x, current_y);
        } else {
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    if (!bounds.has_point) {
        *left = *top = *right = *bottom = 0.0;
    } else {
        *left = bounds.left;
        *top = bounds.top;
        *right = bounds.right;
        *bottom = bounds.bottom;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_glyph_bounds(FontEngine *engine, const FontEngineFont *font,
                                                 uint64_t face_identity, uint32_t glyph_id, double *left,
                                                 double *top, double *right, double *bottom)
{
    FontEngineOutlineCommand *commands = 0;
    FontEngineStatus status;
    uint32_t command_count = 0u;
    if (left == 0 || top == 0 || right == 0 || bottom == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (engine != 0 && font != 0 && font->source_kind == FONT_ENGINE_SOURCE_SNF) {
        const FontEngineFont *face_font = font_engine_font_for_face(font, face_identity);
        const FontEngineReaderAbi *reader =
            font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
        FontEngineSnfGlyphInfo info;
        if (face_font == 0 || face_font->snf_view == 0 || reader == 0 || reader->snf_glyph == 0)
            return FONT_ENGINE_NOT_FOUND;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->snf_glyph(face_font->snf_view, glyph_id, &info);
        if (status != FONT_ENGINE_OK)
            return status;
        {
            double scale = face_font->em_size / face_font->face_info.units_per_em;
            *left = (double)info.left_bearing * scale;
            *top = (double)info.ascent * scale;
            *right = (double)info.right_bearing * scale;
            *bottom = -(double)info.descent * scale;
        }
        return FONT_ENGINE_OK;
    }
    if (engine != 0 && font != 0 && font->source_kind == FONT_ENGINE_SOURCE_AMIGA_ANIM) {
        const FontEngineFont *face_font = font_engine_font_for_face(font, face_identity);
        double scale;
        if (face_font == 0 || glyph_id >= face_font->amiga_anim_info.frame_count)
            return FONT_ENGINE_NOT_FOUND;
        scale = face_font->em_size / face_font->face_info.units_per_em;
        *left = 0.0;
        *top = (double)face_font->amiga_anim_info.height * scale;
        *right = (double)face_font->amiga_anim_info.width * scale;
        *bottom = 0.0;
        return FONT_ENGINE_OK;
    }
    if (engine != 0 && font != 0 && font->source_kind == FONT_ENGINE_SOURCE_AMIGA_ANIMFONT) {
        const FontEngineFont *face_font = font_engine_font_for_face(font, face_identity);
        FontEngineGlyphMetrics metrics;
        FontEngineStatus metric_status;
        if (face_font == 0)
            return FONT_ENGINE_NOT_FOUND;
        memset(&metrics, 0, sizeof(metrics));
        metrics.struct_size = (uint32_t)sizeof(metrics);
        metrics.version = FONT_ENGINE_ABI_VERSION;
        metric_status = font_engine_amiga_animfont_glyph_metrics(engine, face_font, glyph_id, &metrics);
        if (metric_status != FONT_ENGINE_OK)
            return metric_status;
        *left = metrics.bounds_left;
        *top = metrics.bounds_top;
        *right = metrics.bounds_right;
        *bottom = metrics.bounds_bottom;
        return FONT_ENGINE_OK;
    }
    if (engine != 0 && font != 0 && font->source_kind == FONT_ENGINE_SOURCE_MAC_BITMAP_SFNT) {
        const FontEngineFont *face_font = font_engine_font_for_face(font, face_identity);
        FontEngineMacBitmapSfntView view;
        FontEngineMacBitmapGlyph glyph;
        FontEngineStatus bitmap_status;
        double scale;
        if (face_font == 0)
            return FONT_ENGINE_NOT_FOUND;
        bitmap_status = font_engine_mac_bitmap_sfnt_open(face_font->source_bytes,
                                                             face_font->source_byte_count, &view);
        if (bitmap_status == FONT_ENGINE_OK)
            bitmap_status =
                font_engine_mac_bitmap_sfnt_view_glyph(&view, glyph_id, face_font->em_size, &glyph);
        if (bitmap_status != FONT_ENGINE_OK)
            return bitmap_status;
        if (glyph.ppem == 0u)
            return FONT_ENGINE_INVALID_FONT;
        scale = face_font->em_size / (double)glyph.ppem;
        if (!(scale > 0.0) || !isfinite(scale) || scale > 1000000.0)
            return FONT_ENGINE_INVALID_FONT;
        *left = (double)glyph.bearing_x * scale;
        *top = (double)glyph.bearing_y * scale;
        *right = *left + (double)glyph.width * scale;
        *bottom = *top - (double)glyph.height * scale;
        return FONT_ENGINE_OK;
    }
    if (engine != 0 && font != 0) {
        const FontEngineFont *face_font = font_engine_font_for_face(font, face_identity);
        if (face_font != 0 && face_font->source_kind == FONT_ENGINE_SOURCE_BDF) {
            const FontEngineReaderAbi *reader =
                font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
            FontEngineGlyphMetrics metrics;
            if (face_font->face_info.units_per_em <= 0.0)
                return FONT_ENGINE_INVALID_FONT;
            memset(&metrics, 0, sizeof(metrics));
            status = font_engine_bitmap_glyph_metrics(
                face_font, reader, glyph_id, face_font->em_size / face_font->face_info.units_per_em,
                &metrics);
            if (status != FONT_ENGINE_OK)
                return status;
            *left = metrics.bounds_left;
            *top = metrics.bounds_top;
            *right = metrics.bounds_right;
            *bottom = metrics.bounds_bottom;
            return FONT_ENGINE_OK;
        }
    }
    if (font != 0 && font->source_kind == FONT_ENGINE_SOURCE_AFM) {
        const FontEngineFont *face_font = font_engine_font_for_face(font, face_identity);
        FontEngineGlyphMetrics metrics;
        if (face_font == 0)
            return FONT_ENGINE_NOT_FOUND;
        memset(&metrics, 0, sizeof(metrics));
        status = font_engine_afm_glyph_metrics(face_font, glyph_id, &metrics);
        if (status != FONT_ENGINE_OK)
            return status;
        if ((metrics.flags & FONT_ENGINE_GLYPH_METRICS_BOUNDS) == 0u)
            return FONT_ENGINE_UNSUPPORTED;
        *left = metrics.bounds_left;
        *top = metrics.bounds_top;
        *right = metrics.bounds_right;
        *bottom = metrics.bounds_bottom;
        return FONT_ENGINE_OK;
    }
    if (engine && font && font->source_kind == FONT_ENGINE_SOURCE_SVG_FONT) {
        FontEngineFont *face = (FontEngineFont *)font_engine_font_for_face(font, face_identity);
        if (!face)
            return FONT_ENGINE_NOT_FOUND;
        status = font_engine_svg_glyph_bounds(face, glyph_id, left, top, right, bottom);
        if (status != FONT_ENGINE_NOT_FOUND)
            return status;
    }
    if (font != 0 && font->source_kind == FONT_ENGINE_SOURCE_TYPE3)
        return font_engine_type3_bounds(engine, font, face_identity, glyph_id, left, top, right, bottom);
    if (font != 0 && font->source_kind == FONT_ENGINE_SOURCE_SHP)
        return font_engine_shp_glyph_bounds(engine, font, face_identity, glyph_id, left, top, right,
                                                bottom);
    if (font != 0 && font->source_kind == FONT_ENGINE_SOURCE_TYPE1 && font->type1_paint_type == 2u)
        return font_engine_shp_glyph_bounds(engine, font, face_identity, glyph_id, left, top, right,
                                                bottom);
    status = font_engine_glyph_outline(engine, font, face_identity, glyph_id, 0, 0u, &command_count);
    if (status == FONT_ENGINE_OK && command_count == 0u)
        return font_engine_measure_outline(0, 0u, left, top, right, bottom);
    if (status != FONT_ENGINE_BUFFER_TOO_SMALL)
        return status;
    if (command_count > (uint32_t)(((size_t)-1) / sizeof(*commands)))
        return FONT_ENGINE_OUT_OF_MEMORY;
    commands = (FontEngineOutlineCommand *)malloc((size_t)command_count * sizeof(*commands));
    if (commands == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    status = font_engine_glyph_outline(engine, font, face_identity, glyph_id, commands, command_count,
                                           &command_count);
    if (status == FONT_ENGINE_OK)
        status = font_engine_measure_outline(commands, command_count, left, top, right, bottom);
    free(commands);
    return status;
}

FontEngineStatus font_engine_glyph_raster_bounds(FontEngine *engine, const FontEngineFont *font,
                                                        uint64_t face_identity, uint32_t glyph_id,
                                                        double *left, double *top, double *right,
                                                        double *bottom)
{
    const FontEngineFont *face;
    double scale;
    if (!engine || !font || !face_identity || !left || !top || !right || !bottom)
        return FONT_ENGINE_INVALID_ARGUMENT;
    face = font_engine_font_for_face(font, face_identity);
    if (!face)
        return FONT_ENGINE_NOT_FOUND;
    if (face->source_kind == FONT_ENGINE_SOURCE_SFNT && face->sfnt_view &&
        face->sfnt_view->normalized_axis_count == 0u && !face->synthetic_bold &&
        face->synthetic_slant == 0.0 && face->face_info.units_per_em > 0.0 &&
        fe_sfnt_simple_control_bounds(&face->sfnt_view->directory, &face->sfnt_view->info, glyph_id, left,
                                       top, right, bottom)) {
        scale = face->em_size / face->face_info.units_per_em;
        *left *= scale;
        *top *= scale;
        *right *= scale;
        *bottom *= scale;
        return FONT_ENGINE_OK;
    }
    return font_engine_glyph_bounds(engine, font, face_identity, glyph_id, left, top, right, bottom);
}
