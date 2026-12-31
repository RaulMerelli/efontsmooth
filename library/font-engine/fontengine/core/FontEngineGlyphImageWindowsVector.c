#include "fontengine/core/FontEngineInternal.h"

#include <math.h>
#include <stdlib.h>

#define FE_WINDOWS_VECTOR_MAX_BYTES 268435456u
#define FE_WINDOWS_VECTOR_MAX_EXTENT 32767

typedef struct WindowsVectorSegment {
    double x1, y1, x2, y2;
} WindowsVectorSegment;

static int windows_vector_contains(const WindowsVectorSegment *segments, uint32_t count, double x,
                                   double y, double radius)
{
    uint32_t index;
    for (index = 0u; index < count; ++index) {
        const WindowsVectorSegment *segment = &segments[index];
        const double dx = segment->x2 - segment->x1;
        const double dy = segment->y2 - segment->y1;
        const double length_squared = dx * dx + dy * dy;
        double projection =
            length_squared == 0.0 ? 0.0 : ((x - segment->x1) * dx + (y - segment->y1) * dy) / length_squared;
        double nearest_x, nearest_y;
        if (projection < 0.0)
            projection = 0.0;
        else if (projection > 1.0)
            projection = 1.0;
        nearest_x = segment->x1 + projection * dx;
        nearest_y = segment->y1 + projection * dy;
        if ((x - nearest_x) * (x - nearest_x) + (y - nearest_y) * (y - nearest_y) <= radius * radius)
            return 1;
    }
    return 0;
}

FontEngineStatus font_engine_windows_vector_glyph_image(FontEngine *engine,
                                                               const FontEngineFont *font,
                                                               uint64_t face_identity, uint32_t glyph_id,
                                                               const FontEngineGlyphRenderOptions *options,
                                                               FontEngineGlyphImageInfo *in_out_info,
                                                               unsigned char *rgba, uint32_t capacity)
{
    FontEngineOutlineCommand *commands = 0;
    WindowsVectorSegment *segments = 0;
    FontEngineStatus status;
    uint32_t command_count = 0u, segment_count = 0u, index, pixel_count, output_bytes;
    double left, top, right, bottom, origin_x_value, origin_y_value, radius, scale;
    int origin_x, origin_y, width, height, samples;
    double current_x = 0.0, current_y = 0.0, contour_x = 0.0, contour_y = 0.0;
    int active = 0;
    uint32_t foreground = options == 0 ? 0x000000ffu : options->foreground_rgba;

    if (engine == 0 || font == 0 || in_out_info == 0 || face_identity == 0u ||
        face_identity != font->face_identity || (rgba == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (options != 0 &&
        (options->struct_size < FONT_ENGINE_GLYPH_RENDER_OPTIONS_BASE_SIZE ||
         options->version != FONT_ENGINE_ABI_VERSION ||
         (options->flags & ~(FONT_ENGINE_RENDER_HINTED | FONT_ENGINE_RENDER_MONOCHROME |
                             FONT_ENGINE_RENDER_NO_ANTIALIAS |
                             FONT_ENGINE_RENDER_GRAYSCALE |
                             FONT_ENGINE_RENDER_NO_HINTING)) != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (options != 0 && (options->flags & FONT_ENGINE_RENDER_HINTED) != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    if (font->face_info.units_per_em <= 0.0 || font->em_size <= 0.0 || font->em_size > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    scale = font->em_size / font->face_info.units_per_em;
    if (!(scale > 0.0) || scale > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    radius = (scale > 1.0 ? scale : 1.0) * 0.5;
    status =
        font_engine_glyph_bounds(engine, font, face_identity, glyph_id, &left, &top, &right, &bottom);
    if (status != FONT_ENGINE_OK)
        return status;
    status = font_engine_glyph_outline(engine, font, face_identity, glyph_id, 0, 0u, &command_count);
    if (status == FONT_ENGINE_OK && command_count == 0u) {
        origin_x = 0;
        origin_y = 0;
        width = 0;
        height = 0;
    } else {
        if (status != FONT_ENGINE_BUFFER_TOO_SMALL ||
            command_count > (uint32_t)(((size_t)-1) / sizeof(*commands)))
            return status == FONT_ENGINE_BUFFER_TOO_SMALL ? FONT_ENGINE_OUT_OF_MEMORY : status;
        commands = (FontEngineOutlineCommand *)malloc((size_t)command_count * sizeof(*commands));
        segments = (WindowsVectorSegment *)malloc((size_t)command_count * sizeof(*segments));
        if (commands == 0 || segments == 0) {
            free(commands);
            free(segments);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        status = font_engine_glyph_outline(engine, font, face_identity, glyph_id, commands, command_count,
                                               &command_count);
        if (status != FONT_ENGINE_OK) {
            free(commands);
            free(segments);
            return status;
        }
        for (index = 0u; index < command_count; ++index) {
            const FontEngineOutlineCommand *command = &commands[index];
            if (command->opcode == FONT_ENGINE_OUTLINE_MOVE) {
                current_x = contour_x = command->x1;
                current_y = contour_y = command->y1;
                active = 1;
            } else if (command->opcode == FONT_ENGINE_OUTLINE_LINE && active) {
                WindowsVectorSegment *segment = &segments[segment_count++];
                segment->x1 = current_x;
                segment->y1 = current_y;
                segment->x2 = command->x1;
                segment->y2 = command->y1;
                current_x = command->x1;
                current_y = command->y1;
            } else if (command->opcode == FONT_ENGINE_OUTLINE_CLOSE && active) {
                WindowsVectorSegment *segment = &segments[segment_count++];
                segment->x1 = current_x;
                segment->y1 = current_y;
                segment->x2 = contour_x;
                segment->y2 = contour_y;
                current_x = contour_x;
                current_y = contour_y;
                active = 0;
            } else if (command->opcode != FONT_ENGINE_OUTLINE_MOVE) {
                free(commands);
                free(segments);
                return FONT_ENGINE_INVALID_FONT;
            }
        }
        free(commands);
        if (segment_count == 0u) {
            origin_x = 0;
            origin_y = 0;
            width = 0;
            height = 0;
        } else {
            if (!(left == left && top == top && right == right && bottom == bottom) || left > right ||
                bottom > top || fabs(left) > 1.0e9 || fabs(top) > 1.0e9 || fabs(right) > 1.0e9 ||
                fabs(bottom) > 1.0e9) {
                free(segments);
                return FONT_ENGINE_INVALID_FONT;
            }
            origin_x_value = floor(left - radius);
            origin_y_value = floor(-top - radius);
            if (ceil(right + radius) - origin_x_value > FE_WINDOWS_VECTOR_MAX_EXTENT ||
                ceil(-bottom + radius) - origin_y_value > FE_WINDOWS_VECTOR_MAX_EXTENT) {
                free(segments);
                return FONT_ENGINE_INVALID_FONT;
            }
            origin_x = (int)origin_x_value;
            origin_y = (int)origin_y_value;
            width = (int)(ceil(right + radius) - origin_x_value);
            height = (int)(ceil(-bottom + radius) - origin_y_value);
        }
    }
    pixel_count = (uint32_t)width * (uint32_t)height;
    if ((uint64_t)pixel_count * 4u > FE_WINDOWS_VECTOR_MAX_BYTES) {
        free(segments);
        return FONT_ENGINE_INVALID_FONT;
    }
    output_bytes = pixel_count * 4u;
    in_out_info->width = width;
    in_out_info->height = height;
    in_out_info->stride = width * 4;
    in_out_info->required_bytes = output_bytes;
    in_out_info->bearing_x = origin_x;
    in_out_info->bearing_y = -origin_y;
    in_out_info->pixel_format = FONT_ENGINE_PIXEL_RGBA8;
    if (rgba == 0 && capacity == 0u) {
        free(segments);
        return FONT_ENGINE_OK;
    }
    if (capacity < output_bytes) {
        free(segments);
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    samples = options != 0 && (options->flags & FONT_ENGINE_RENDER_NO_ANTIALIAS) != 0u ? 1 : 4;
    for (index = 0u; index < pixel_count; ++index) {
        const uint32_t x = (uint32_t)(index % (uint32_t)width);
        const uint32_t y = (uint32_t)(index / (uint32_t)width);
        uint32_t sample_x, sample_y, covered = 0u, coverage;
        unsigned char *pixel = rgba + (size_t)index * 4u;
        for (sample_y = 0u; sample_y < (uint32_t)samples; ++sample_y) {
            for (sample_x = 0u; sample_x < (uint32_t)samples; ++sample_x) {
                const double sample_position_x =
                    (double)origin_x + (double)x + ((double)sample_x + 0.5) / (double)samples;
                const double sample_position_y =
                    -((double)origin_y + (double)y + ((double)sample_y + 0.5) / (double)samples);
                if (windows_vector_contains(segments, segment_count, sample_position_x, sample_position_y,
                                            radius))
                    ++covered;
            }
        }
        coverage = (covered * 255u + (uint32_t)(samples * samples) / 2u) / (uint32_t)(samples * samples);
        if (options != 0 && (options->flags & FONT_ENGINE_RENDER_MONOCHROME) != 0u)
            coverage = coverage >= 128u ? 255u : 0u;
        pixel[0] = (unsigned char)(foreground >> 24);
        pixel[1] = (unsigned char)(foreground >> 16);
        pixel[2] = (unsigned char)(foreground >> 8);
        pixel[3] = (unsigned char)((coverage * (foreground & 0xffu) + 127u) / 255u);
    }
    free(segments);
    return FONT_ENGINE_OK;
}
