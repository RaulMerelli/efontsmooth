#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineGlyphImageTransform.h"
#include "fontengine/core/FontEngineRasterize.h"
#include "fontengine/core/FontEngineRasterArea.h"
#include "fontengine/core/FontEngineHintedOutline.h"
#include "fontengine/reader/SfntOutline.h"
#include "fontengine/reader/SfntTrueTypeHintInfo.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define FE_OUTLINE_IMAGE_MAX_BYTES 268435456u
#define FE_OUTLINE_IMAGE_MAX_EXTENT 32767
#define FE_RELEASE_COMMANDS()                                                                               \
    do {                                                                                                     \
        if (commands != local_commands)                                                                      \
            free(commands);                                                                                  \
    } while (0)

FontEngineStatus font_engine_outline_glyph_image_transform(
    FontEngine *engine, const FontEngineFont *font, uint64_t face_identity, uint32_t glyph_id,
    const FontEngineGlyphRenderOptions *options, const double transform[6],
    FontEngineGlyphImageInfo *in_out_info, unsigned char *rgba, uint32_t capacity)
{
    FontEngineStatus status;
    FontEngineOutlineCommand *commands = 0;
    FontEngineOutlineCommand local_commands[64];
    uint32_t command_count = 0u;
    double left, top, right, bottom, subpixel_x, subpixel_y;
    double origin_x_value, origin_y_value, width_value, height_value;
    double left_side_bearing_delta = 0.0;
    int origin_x, origin_y, width, height, bearing_x;
    int special_rasterizer, commands_prepared = 0, coverage_in_output, gasp_gridfit = 0;
    int explicit_hinting =
        options != 0 &&
        (options->flags & (FONT_ENGINE_RENDER_HINTED | FONT_ENGINE_RENDER_CLEARTYPE)) != 0u &&
        (options->flags & FONT_ENGINE_RENDER_NO_HINTING) == 0u;
    int coverage_a8, lcd_smoothing_mode;
    uint32_t render_flags = options == 0 ? 0u : options->flags;
    int lcd, lcd_bgr, lcd_vertical, lcd_horizontal_filter, cleartype, raster_width, raster_height,
        raster_origin_x, raster_origin_y;
    uint64_t pixel_count, coverage_count;
    uint32_t output_bytes;
    uint32_t foreground = options == 0 ? 0x000000ffu : options->foreground_rgba;
    uint16_t scan_control = 0u, scan_type = 0u;
    unsigned char local_coverage[1024], *coverage;
    uint32_t index;
    if (engine == 0 || font == 0 || in_out_info == 0 || face_identity == 0u ||
        face_identity != font->face_identity || (rgba == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = font_engine_validate_outline_options(font, options);
    if (status != FONT_ENGINE_OK)
        return status;
    if ((render_flags & (FONT_ENGINE_RENDER_HINTED | FONT_ENGINE_RENDER_NO_HINTING)) ==
        (FONT_ENGINE_RENDER_HINTED | FONT_ENGINE_RENDER_NO_HINTING))
        return FONT_ENGINE_INVALID_ARGUMENT;
    lcd = options != 0 && (options->flags & FONT_ENGINE_RENDER_LCD) != 0u;
    coverage_a8 = font->source_kind == FONT_ENGINE_SOURCE_SFNT && options != 0 &&
                  (options->flags & FONT_ENGINE_RENDER_COVERAGE_A8) != 0u && !lcd;
    lcd_bgr = options != 0 && (options->flags & FONT_ENGINE_RENDER_LCD_BGR) != 0u;
    lcd_vertical = options != 0 && (options->flags & FONT_ENGINE_RENDER_LCD_VERTICAL) != 0u;
    cleartype = (render_flags & FONT_ENGINE_RENDER_CLEARTYPE) != 0u;
    if ((render_flags & FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING) != 0u &&
        (!lcd || lcd_vertical || cleartype || (render_flags & FONT_ENGINE_RENDER_NO_HINTING) != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if ((render_flags & FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING) != 0u)
        render_flags |= FONT_ENGINE_RENDER_HINTED;
    lcd_horizontal_filter = lcd && !lcd_vertical && !cleartype;
    if (cleartype) {
        if (!lcd || lcd_vertical)
            return FONT_ENGINE_INVALID_ARGUMENT;
        if ((render_flags & FONT_ENGINE_RENDER_NO_HINTING) == 0u)
            render_flags |= FONT_ENGINE_RENDER_HINTED;
    }
    if ((lcd_bgr || lcd_vertical) && !lcd)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if ((render_flags & FONT_ENGINE_RENDER_GRAYSCALE) != 0u &&
        (render_flags & (FONT_ENGINE_RENDER_MONOCHROME | FONT_ENGINE_RENDER_NO_ANTIALIAS)) != 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (lcd && options != 0 &&
        (options->flags & (FONT_ENGINE_RENDER_MONOCHROME | FONT_ENGINE_RENDER_NO_ANTIALIAS |
                           FONT_ENGINE_RENDER_GRAYSCALE)) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (font->source_kind == FONT_ENGINE_SOURCE_SFNT && font->has_sfnt_gasp_behavior && !lcd &&
        (render_flags & FONT_ENGINE_RENDER_NO_HINTING) == 0u &&
        (render_flags & FONT_ENGINE_RENDER_HINTED) == 0u) {
        if ((font->sfnt_gasp_behavior & FE_SFNT_GASP_GRIDFIT) != 0u) {
            render_flags |= FONT_ENGINE_RENDER_HINTED;
            gasp_gridfit = 1;
        }
        if ((render_flags & FONT_ENGINE_RENDER_NO_ANTIALIAS) == 0u &&
            (render_flags & FONT_ENGINE_RENDER_MONOCHROME) == 0u &&
            (font->sfnt_gasp_behavior & FE_SFNT_GASP_DOGRAY) == 0u &&
            (render_flags & FONT_ENGINE_RENDER_GRAYSCALE) == 0u)
            render_flags |= FONT_ENGINE_RENDER_MONOCHROME;
    }
    lcd_smoothing_mode = font_engine_lcd_smoothing_mode(font, render_flags);
    render_flags = font_engine_gasp_lcd_flags(font, render_flags);
    if (lcd_smoothing_mode == 2)
        render_flags |= FE_TT_HINT_LCD_SYMMETRIC;
    subpixel_x = FONT_ENGINE_RENDER_SUBPIXEL_X(options);
    subpixel_y = FONT_ENGINE_RENDER_SUBPIXEL_Y(options);
    if (!(subpixel_x == subpixel_x) || !(subpixel_y == subpixel_y) || subpixel_x < 0.0 || subpixel_x >= 1.0 ||
        subpixel_y < 0.0 || subpixel_y >= 1.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (gasp_gridfit)
        subpixel_x = subpixel_y = 0.0;
    if ((render_flags & FONT_ENGINE_RENDER_HINTED) != 0u &&
        font->source_kind != FONT_ENGINE_SOURCE_SFNT && font->source_kind != FONT_ENGINE_SOURCE_TYPE1)
        return FONT_ENGINE_UNSUPPORTED;
    if ((render_flags & FONT_ENGINE_RENDER_HINTED) != 0u && transform != 0)
        return FONT_ENGINE_UNSUPPORTED;
    special_rasterizer = font->source_kind == FONT_ENGINE_SOURCE_TYPE3 ||
                         font->source_kind == FONT_ENGINE_SOURCE_SHP ||
                         (font->source_kind == FONT_ENGINE_SOURCE_TYPE1 && font->type1_paint_type == 2u);
    if (lcd && (special_rasterizer || transform != 0))
        return FONT_ENGINE_UNSUPPORTED;
    if (transform != 0 && (!font_engine_glyph_image_transform_valid(transform) || special_rasterizer))
        return FONT_ENGINE_UNSUPPORTED;
    if (transform == 0)
        commands_prepared =
            font_engine_pending_outline_take((FontEngineFont *)font, glyph_id, options, &commands,
                                                 &command_count, &scan_control, &scan_type);
    if (commands_prepared) {
        status = font_engine_measure_outline(commands, command_count, &left, &top, &right, &bottom);
    } else if (font->source_kind == FONT_ENGINE_SOURCE_TYPE3) {
        status =
            font_engine_type3_bounds(engine, font, face_identity, glyph_id, &left, &top, &right, &bottom);
    } else if (font->source_kind == FONT_ENGINE_SOURCE_SHP) {
        status = font_engine_shp_image_bounds(engine, font, face_identity, glyph_id,
                                                  (render_flags & FONT_ENGINE_RENDER_SHP_VERTICAL) != 0u,
                                                  &left, &top, &right, &bottom);
    } else if (special_rasterizer) {
        status =
            font_engine_glyph_bounds(engine, font, face_identity, glyph_id, &left, &top, &right, &bottom);
    } else {
        uint32_t command_capacity = (uint32_t)(sizeof(local_commands) / sizeof(local_commands[0]));
        commands = rgba ? local_commands
                        : (FontEngineOutlineCommand *)malloc((size_t)command_capacity * sizeof(*commands));
        if (commands == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        if ((render_flags & FONT_ENGINE_RENDER_HINTED) != 0u) {
            status = font_engine_hinted_outline(
                font, glyph_id, font->em_size * font->device_pixels_per_unit, render_flags, commands,
                command_capacity, &command_count, &scan_control, &scan_type);
            if (!explicit_hinting &&
                (status == FONT_ENGINE_INVALID_FONT || status == FONT_ENGINE_UNSUPPORTED)) {
                render_flags &=
                    ~(FONT_ENGINE_RENDER_HINTED | FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING);
                scan_control = scan_type = 0u;
                status = font_engine_glyph_outline(engine, font, face_identity, glyph_id, commands,
                                                       command_capacity, &command_count);
            }
        } else
            status = font_engine_glyph_outline(engine, font, face_identity, glyph_id, commands,
                                                   command_capacity, &command_count);
        if (status == FONT_ENGINE_OK && command_count == 0u) {
            status = font_engine_measure_outline(0, 0u, &left, &top, &right, &bottom);
        } else if (status == FONT_ENGINE_BUFFER_TOO_SMALL) {
            FE_RELEASE_COMMANDS();
            commands = 0;
            if (command_count > (uint32_t)(((size_t)-1) / sizeof(*commands)))
                return FONT_ENGINE_OUT_OF_MEMORY;
            commands = (FontEngineOutlineCommand *)malloc((size_t)command_count * sizeof(*commands));
            if (commands == 0)
                return FONT_ENGINE_OUT_OF_MEMORY;
            if ((render_flags & FONT_ENGINE_RENDER_HINTED) != 0u) {
                uint32_t command_capacity = command_count;
                status = font_engine_hinted_outline(
                    font, glyph_id, font->em_size * font->device_pixels_per_unit, render_flags, commands,
                    command_count, &command_count, &scan_control, &scan_type);
                if (status == FONT_ENGINE_BUFFER_TOO_SMALL && command_count > command_capacity) {
                    FontEngineOutlineCommand *resized;
                    if (command_count > (uint32_t)(((size_t)-1) / sizeof(*commands))) {
                        FE_RELEASE_COMMANDS();
                        return FONT_ENGINE_OUT_OF_MEMORY;
                    }
                    resized = (FontEngineOutlineCommand *)realloc(commands, (size_t)command_count *
                                                                                   sizeof(*commands));
                    if (resized == 0) {
                        FE_RELEASE_COMMANDS();
                        return FONT_ENGINE_OUT_OF_MEMORY;
                    }
                    commands = resized;
                    command_capacity = command_count;
                    status = font_engine_hinted_outline(
                        font, glyph_id, font->em_size * font->device_pixels_per_unit, render_flags, commands,
                        command_capacity, &command_count, &scan_control, &scan_type);
                }
                if (!explicit_hinting &&
                    (status == FONT_ENGINE_INVALID_FONT || status == FONT_ENGINE_UNSUPPORTED)) {
                    FE_RELEASE_COMMANDS();
                    commands = 0;
                    render_flags &=
                        ~(FONT_ENGINE_RENDER_HINTED | FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING);
                    scan_control = scan_type = 0u;
                    status = font_engine_glyph_outline(engine, font, face_identity, glyph_id, 0, 0u,
                                                           &command_count);
                    if (status == FONT_ENGINE_BUFFER_TOO_SMALL) {
                        if ((size_t)command_count > (size_t)-1 / sizeof(*commands))
                            return FONT_ENGINE_OUT_OF_MEMORY;
                        commands =
                            (FontEngineOutlineCommand *)malloc((size_t)command_count * sizeof(*commands));
                        if (commands == 0)
                            return FONT_ENGINE_OUT_OF_MEMORY;
                        status = font_engine_glyph_outline(engine, font, face_identity, glyph_id,
                                                               commands, command_count, &command_count);
                    }
                }
            } else
                status = font_engine_glyph_outline(engine, font, face_identity, glyph_id, commands,
                                                       command_count, &command_count);
        }
        /* A hinted outline can fit in the initial buffer. Measure and scale
         * that result as well as outlines obtained after resizing. */
        if (status == FONT_ENGINE_OK && command_count != 0u && commands != 0) {
            if ((render_flags & FONT_ENGINE_RENDER_HINTED) != 0u) {
                double scale = font->em_size / font->face_info.units_per_em;
                if (!(scale > 0.0) || scale > 1000000.0)
                    status = FONT_ENGINE_INVALID_ARGUMENT;
                else
                    for (index = 0u; index < command_count; ++index)
                        font_engine_glyph_image_scale_command(&commands[index], scale);
            }
            if (status == FONT_ENGINE_OK && transform != 0) {
                for (index = 0u; index < command_count; ++index) {
                    FontEngineOutlineCommand *command = &commands[index];
                    if (command->opcode == FONT_ENGINE_OUTLINE_MOVE ||
                        command->opcode == FONT_ENGINE_OUTLINE_LINE ||
                        command->opcode == FONT_ENGINE_OUTLINE_QUADRATIC ||
                        command->opcode == FONT_ENGINE_OUTLINE_CUBIC)
                        font_engine_glyph_image_transform_point(transform, &command->x1, &command->y1);
                    if (command->opcode == FONT_ENGINE_OUTLINE_QUADRATIC ||
                        command->opcode == FONT_ENGINE_OUTLINE_CUBIC)
                        font_engine_glyph_image_transform_point(transform, &command->x2, &command->y2);
                    if (command->opcode == FONT_ENGINE_OUTLINE_CUBIC)
                        font_engine_glyph_image_transform_point(transform, &command->x3, &command->y3);
                }
            }
            if (status == FONT_ENGINE_OK)
                status =
                    font_engine_measure_outline(commands, command_count, &left, &top, &right, &bottom);
        }
    }
    if (status != FONT_ENGINE_OK) {
        FE_RELEASE_COMMANDS();
        return status;
    }
    /* TrueType outlines already include the gvar phantom-origin adjustment. */
    if (font->source_kind == FONT_ENGINE_SOURCE_SFNT && font->sfnt_view != 0 &&
        !font->sfnt_view->info.has_glyf) {
        status = font_engine_sfnt_view_lsb_delta(font->sfnt_view, glyph_id, &left_side_bearing_delta);
        if (status != FONT_ENGINE_OK) {
            FE_RELEASE_COMMANDS();
            return status;
        }
    }
    if (!(left == left && top == top && right == right && bottom == bottom) || left > right || bottom > top ||
        fabs(left) > 1.0e9 || fabs(top) > 1.0e9 || fabs(right) > 1.0e9 || fabs(bottom) > 1.0e9) {
        FE_RELEASE_COMMANDS();
        return FONT_ENGINE_INVALID_FONT;
    }
    origin_x_value = floor(left + subpixel_x);
    origin_y_value = floor(-top + subpixel_y);
    width_value = ceil(right + subpixel_x) - origin_x_value;
    height_value = ceil(-bottom + subpixel_y) - origin_y_value;
    if ((lcd_horizontal_filter || cleartype) && width_value > 0.0 && height_value > 0.0) {
        origin_x_value -= 1.0;
        width_value += 2.0;
    }
    if (width_value < 0.0 || height_value < 0.0 || width_value > FE_OUTLINE_IMAGE_MAX_EXTENT ||
        height_value > FE_OUTLINE_IMAGE_MAX_EXTENT) {
        FE_RELEASE_COMMANDS();
        return FONT_ENGINE_INVALID_FONT;
    }
    origin_x = (int)origin_x_value;
    origin_y = (int)origin_y_value;
    width = (int)width_value;
    height = (int)height_value;
    bearing_x = origin_x;
    if (left_side_bearing_delta != 0.0 && font->face_info.units_per_em > 0.0) {
        const double varied_bearing =
            floor(left + subpixel_x +
                  left_side_bearing_delta * font->em_size / font->face_info.units_per_em) -
            ((lcd_horizontal_filter || cleartype) && width > 0 && height > 0 ? 1.0 : 0.0);
        if (varied_bearing < -2147483648.0 || varied_bearing > 2147483647.0) {
            FE_RELEASE_COMMANDS();
            return FONT_ENGINE_INVALID_FONT;
        }
        bearing_x = (int)varied_bearing;
    }
    pixel_count = (uint64_t)(uint32_t)width * (uint32_t)height;
    coverage_count = pixel_count;
    if (lcd) {
        int64_t scaled_origin;
        if (lcd_vertical) {
            raster_width = width;
            raster_height = height * 3;
        } else if (cleartype) {
            if (width > 10922) {
                FE_RELEASE_COMMANDS();
                return FONT_ENGINE_INVALID_FONT;
            }
            raster_width = width * 3;
            raster_height = height;
        } else {
            if (width > 8193) {
                FE_RELEASE_COMMANDS();
                return FONT_ENGINE_INVALID_FONT;
            }
            raster_width = width <= 2 ? 0 : width * 4 - 8;
            raster_height = height;
        }
        if (raster_width > 32767 || raster_height > 32767) {
            FE_RELEASE_COMMANDS();
            return FONT_ENGINE_INVALID_FONT;
        }
        scaled_origin = lcd_vertical ? (int64_t)origin_y * 3
                        : cleartype  ? (int64_t)origin_x * 3
                                     : (int64_t)(origin_x + 1) * 4;
        if (scaled_origin < (-2147483647L - 1L) || scaled_origin > 2147483647L) {
            FE_RELEASE_COMMANDS();
            return FONT_ENGINE_INVALID_FONT;
        }
        raster_origin_x = lcd_vertical ? origin_x : (int)scaled_origin;
        raster_origin_y = lcd_vertical ? (int)scaled_origin : origin_y;
        output_bytes = (uint32_t)(pixel_count * 3u);
        coverage_count = (uint64_t)(uint32_t)raster_width * (uint32_t)raster_height;
        in_out_info->pixel_format = FONT_ENGINE_PIXEL_LCD_COVERAGE_RGB8;
    } else {
        raster_width = width;
        raster_height = height;
        raster_origin_x = origin_x;
        raster_origin_y = origin_y;
        output_bytes = (uint32_t)(pixel_count * (coverage_a8 ? 1u : 4u));
        in_out_info->pixel_format =
            coverage_a8 ? FONT_ENGINE_PIXEL_COVERAGE_A8 : FONT_ENGINE_PIXEL_RGBA8;
    }
    if (pixel_count * (lcd           ? 3u
                       : coverage_a8 ? 1u
                                     : 4u) >
            FE_OUTLINE_IMAGE_MAX_BYTES ||
        output_bytes > UINT32_MAX) {
        FE_RELEASE_COMMANDS();
        return FONT_ENGINE_INVALID_FONT;
    }
    in_out_info->width = width;
    in_out_info->height = height;
    in_out_info->stride = lcd ? width * 3 : coverage_a8 ? width : width * 4;
    in_out_info->required_bytes = output_bytes;
    in_out_info->bearing_x = bearing_x;
    in_out_info->bearing_y = -origin_y;
    if (rgba == 0 && capacity == 0u) {
        if (transform == 0)
            font_engine_pending_outline_store((FontEngineFont *)font, glyph_id, options, &commands,
                                                  command_count, scan_control, scan_type);
        FE_RELEASE_COMMANDS();
        return FONT_ENGINE_OK;
    }
    if (capacity < output_bytes) {
        /* Construction already committed. Keep its bounded, owned representation
         * for a matching retry; a stack command buffer must never escape. */
        if (transform == 0 && commands != 0) {
            if (commands == local_commands) {
                commands = (FontEngineOutlineCommand *)malloc((size_t)command_count * sizeof(*commands));
                if (commands == 0)
                    return FONT_ENGINE_OUT_OF_MEMORY;
                memcpy(commands, local_commands, (size_t)command_count * sizeof(*commands));
            }
            font_engine_pending_outline_store((FontEngineFont *)font, glyph_id, options, &commands,
                                                  command_count, scan_control, scan_type);
        }
        FE_RELEASE_COMMANDS();
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    if (output_bytes == 0u) {
        FE_RELEASE_COMMANDS();
        return FONT_ENGINE_OK;
    }
    coverage_in_output = (!lcd && !special_rasterizer) || lcd_smoothing_mode != 0;
    if (coverage_in_output)
        coverage = rgba;
    else {
        if (coverage_count > (uint64_t)((size_t)-1)) {
            FE_RELEASE_COMMANDS();
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        coverage = coverage_count <= sizeof(local_coverage) ? local_coverage
                                                            : (unsigned char *)malloc((size_t)coverage_count);
        if (coverage == 0) {
            FE_RELEASE_COMMANDS();
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
    }
    {
        if (special_rasterizer) {
            int raster_origin_x, raster_origin_y;
            if (font->source_kind == FONT_ENGINE_SOURCE_SHP)
                status = font_engine_shp_rasterize_image(engine, font, face_identity, glyph_id, options,
                                                             coverage, width, height, width, &raster_origin_x,
                                                             &raster_origin_y);
            else
                status = font_engine_rasterize_glyph(engine, font, face_identity, glyph_id, 1.0, 0.0, 0.0,
                                                         options, coverage, width, height, width,
                                                         &raster_origin_x, &raster_origin_y);
            if (status == FONT_ENGINE_OK && (raster_origin_x != origin_x || raster_origin_y != origin_y))
                status = FONT_ENGINE_INVALID_FONT;
        } else {
            uint32_t raster_flags =
                render_flags & (FONT_ENGINE_RENDER_MONOCHROME | FONT_ENGINE_RENDER_NO_ANTIALIAS);
            raster_flags |= font_engine_glyph_image_fill_flags(font, glyph_id);
            if (lcd_smoothing_mode != 0) {
                raster_flags |= FONT_ENGINE_INTERNAL_LCD;
                if (lcd_smoothing_mode == 2)
                    raster_flags |= FONT_ENGINE_INTERNAL_LCD_SYMMETRIC;
                if (lcd_bgr)
                    raster_flags |= FONT_ENGINE_INTERNAL_LCD_BGR;
                status = font_engine_rasterize_outline_commands_phase(
                    commands, command_count, 1.0, origin_x, origin_y, subpixel_x, subpixel_y, coverage, width,
                    height, width * 3, raster_flags);
            } else if (lcd) {
                for (index = 0u; index < command_count; ++index)
                    font_engine_glyph_image_scale_lcd_command(&commands[index], lcd_vertical,
                                                                  lcd_vertical || cleartype ? 3 : 4,
                                                                  lcd_vertical ? subpixel_y : subpixel_x);
                status = font_engine_rasterize_outline_commands_phase(
                    commands, command_count, 1.0, raster_origin_x, raster_origin_y,
                    lcd_vertical ? subpixel_x : 0.0, lcd_vertical ? 0.0 : subpixel_y, coverage, raster_width,
                    raster_height, raster_width,
                    cleartype                 ? FONT_ENGINE_INTERNAL_SCANLINE
                    : lcd_smoothing_mode == 1 ? FONT_ENGINE_INTERNAL_SCANLINE_CENTER
                                              : (raster_flags & FONT_ENGINE_INTERNAL_EXACT_FILL));
            } else if ((render_flags & FONT_ENGINE_RENDER_HINTED) != 0u)
                status = font_engine_rasterize_outline_commands_with_tt_scan(
                    commands, command_count, origin_x, origin_y, subpixel_x, subpixel_y, coverage, width,
                    height, width, raster_flags, scan_control, scan_type,
                    font->em_size * font->device_pixels_per_unit);
            else
                status = font_engine_rasterize_outline_commands_phase(
                    commands, command_count, 1.0, origin_x, origin_y, subpixel_x, subpixel_y, coverage, width,
                    height, width, raster_flags);
        }
    }
    FE_RELEASE_COMMANDS();
    if (status != FONT_ENGINE_OK) {
        if (!coverage_in_output)
            if (coverage != local_coverage)
                free(coverage);
        return status;
    }
    if (lcd && lcd_smoothing_mode == 0)
        font_engine_glyph_image_finish_lcd(coverage, raster_width, width, height, lcd_vertical, lcd_bgr,
                                               lcd_horizontal_filter, cleartype, rgba);
    else if (!lcd && !coverage_a8)
        for (index = (uint32_t)pixel_count; index > 0u;) {
            unsigned char *pixel;
            uint32_t alpha;
            --index;
            pixel = rgba + (size_t)index * 4u;
            alpha = ((uint32_t)coverage[index] * (foreground & 0xffu) + 127u) / 255u;
            pixel[0] = (unsigned char)(foreground >> 24);
            pixel[1] = (unsigned char)(foreground >> 16);
            pixel[2] = (unsigned char)(foreground >> 8);
            pixel[3] = (unsigned char)alpha;
        }
    if (!coverage_in_output)
        if (coverage != local_coverage)
            free(coverage);
    return FONT_ENGINE_OK;
}
