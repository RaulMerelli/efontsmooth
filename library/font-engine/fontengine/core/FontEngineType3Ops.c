#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineType3Color.h"
#include "fontengine/core/FontEngineType3Partition.h"
#include "fontengine/abi/FontEngineType3Paint.h"
#include "fontengine/core/FontEngineRasterize.h"

#include <stdlib.h>
#include <math.h>
#include <string.h>

static const FontEngineType3MapEntry *find_type3_glyph(const FontEngineFont *font, uint32_t codepoint)
{
    uint32_t low = 0u;
    uint32_t high = font->type3_map_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (font->type3_map[middle].codepoint < codepoint)
            low = middle + 1u;
        else if (font->type3_map[middle].codepoint > codepoint)
            high = middle;
        else
            return &font->type3_map[middle];
    }
    return 0;
}

FontEngineStatus font_engine_type3_supports_character(const FontEngineFont *font,
                                                             uint32_t codepoint, int *out_supported)
{
    if (font == 0 || out_supported == 0 || font->type3_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_supported = find_type3_glyph(font, codepoint) != 0;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_type3_shape(const FontEngineFont *font, const uint32_t *text,
                                                uint32_t text_length, FontEngineTextDirection direction,
                                                FontEngineGlyphRun *run)
{
    uint32_t index;
    double scale;
    int vertical = direction == FONT_ENGINE_DIRECTION_TTB || direction == FONT_ENGINE_DIRECTION_BTT;
    if (font == 0 || run == 0 || font->type3_view == 0 || font->face_info.units_per_em <= 0.0 ||
        font->em_size <= 0.0 || (text_length != 0u && text == 0) ||
        (direction != FONT_ENGINE_DIRECTION_LTR && direction != FONT_ENGINE_DIRECTION_RTL &&
         !vertical))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (run->glyph_capacity < text_length) {
        run->glyph_count = text_length;
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    }
    scale = font->em_size / font->face_info.units_per_em;
    run->advance_x = 0.0;
    run->advance_y = 0.0;
    for (index = 0u; index < text_length; ++index) {
        uint32_t input_index =
            direction == FONT_ENGINE_DIRECTION_RTL || direction == FONT_ENGINE_DIRECTION_BTT
                ? text_length - index - 1u
                : index;
        const FontEngineType3MapEntry *entry = find_type3_glyph(font, text[input_index]);
        double advance = entry == 0 ? font->type3_notdef_advance : entry->advance;
        double spacing = (index + 1u < text_length ? font->letter_spacing : 0.0) +
                         (text[input_index] == 0x20u ? font->word_spacing : 0.0);
        run->glyphs[index].glyph_id = entry == 0 ? font->type3_notdef_index : entry->glyph_index;
        run->glyphs[index].face_identity = font->face_identity;
        run->glyphs[index].cluster_start = input_index;
        run->glyphs[index].cluster_length = 1u;
        if (vertical) {
            double sign = direction == FONT_ENGINE_DIRECTION_TTB ? 1.0 : -1.0;
            run->glyphs[index].advance_x =
                sign * scale *
                (entry == 0 ? font->type3_notdef_secondary_advance_x : entry->secondary_advance_x);
            run->glyphs[index].advance_y =
                sign *
                (-scale * (entry == 0 ? font->type3_notdef_secondary_advance_y : entry->secondary_advance_y) +
                 spacing);
            run->glyphs[index].offset_x =
                -scale * (entry == 0 ? font->type3_notdef_secondary_origin_x : entry->secondary_origin_x);
            run->glyphs[index].offset_y =
                -scale * (entry == 0 ? font->type3_notdef_secondary_origin_y : entry->secondary_origin_y);
        } else {
            run->glyphs[index].advance_x = advance * scale + spacing;
            run->glyphs[index].advance_y =
                -(entry == 0 ? font->type3_notdef_advance_y : entry->advance_y) * scale;
            run->glyphs[index].offset_x = 0.0;
            run->glyphs[index].offset_y = 0.0;
        }
        run->advance_x += run->glyphs[index].advance_x;
        run->advance_y += run->glyphs[index].advance_y;
    }
    run->glyph_count = text_length;
    return FONT_ENGINE_OK;
}

static FontEngineStatus type3_outline_count(const FontEngineType3View *view,
                                               const FontEngineReaderAbi *reader, uint32_t glyph_id,
                                               uint32_t *out_count)
{
    FontEngineType3GlyphInfo glyph;
    FontEngineVectorCommand command;
    FontEngineStatus status;
    uint32_t index;
    int path_open = 0;
    if (reader->type3.glyph == 0 || reader->type3.command == 0 || out_count == 0)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&glyph, 0, sizeof(glyph));
    glyph.struct_size = (uint32_t)sizeof(glyph);
    glyph.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->type3.glyph(view, glyph_id, &glyph);
    if (status != FONT_ENGINE_OK)
        return status;
    /* A path alone cannot represent PostScript show operations. */
    if (glyph.text_run_count != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    *out_count = 0u;
    for (index = 0u; index < glyph.command_count; ++index) {
        memset(&command, 0, sizeof(command));
        status = reader->type3.command(view, glyph_id, index, &command);
        if (status != FONT_ENGINE_OK)
            return status;
        if (command.opcode == FONT_ENGINE_VECTOR_COLOR)
            return FONT_ENGINE_UNSUPPORTED;
        switch (command.opcode) {
        case FONT_ENGINE_VECTOR_MOVE:
        case FONT_ENGINE_VECTOR_LINE:
        case FONT_ENGINE_VECTOR_CUBIC:
            ++*out_count;
            path_open = 1;
            break;
        case FONT_ENGINE_VECTOR_CLOSE:
            ++*out_count;
            path_open = 0;
            break;
        case FONT_ENGINE_VECTOR_FILL:
        case FONT_ENGINE_VECTOR_EOFILL:
            if (path_open) {
                ++*out_count;
                path_open = 0;
            }
            break;
        case FONT_ENGINE_VECTOR_STROKE:
        default:
            return FONT_ENGINE_UNSUPPORTED;
        }
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_type3_glyph_outline(const FontEngineFont *font,
                                                        const FontEngineReaderAbi *reader,
                                                        uint32_t glyph_id,
                                                        FontEngineOutlineCommand *commands,
                                                        uint32_t capacity, uint32_t *out_count)
{
    FontEngineType3GlyphInfo glyph;
    FontEngineVectorCommand vector;
    FontEngineOutlineCommand *destination;
    FontEngineStatus status;
    uint32_t required = 0u, index, output = 0u;
    double scale;
    int path_open = 0;
    if (font == 0 || font->type3_view == 0 || reader == 0 || out_count == 0 ||
        (commands == 0 && capacity != 0u) || font->face_info.units_per_em <= 0.0 || font->em_size <= 0.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    status = type3_outline_count(font->type3_view, reader, glyph_id, &required);
    if (status != FONT_ENGINE_OK)
        return status;
    *out_count = required;
    if (commands == 0 && capacity == 0u)
        return required == 0u ? FONT_ENGINE_OK : FONT_ENGINE_BUFFER_TOO_SMALL;
    if (capacity < required)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    memset(&glyph, 0, sizeof(glyph));
    glyph.struct_size = (uint32_t)sizeof(glyph);
    glyph.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->type3.glyph(font->type3_view, glyph_id, &glyph);
    if (status != FONT_ENGINE_OK)
        return status;
    destination = commands;
    scale = font->em_size / font->face_info.units_per_em;
    for (index = 0u; index < glyph.command_count; ++index) {
        memset(&vector, 0, sizeof(vector));
        status = reader->type3.command(font->type3_view, glyph_id, index, &vector);
        if (status != FONT_ENGINE_OK)
            return status;
        if ((vector.opcode == FONT_ENGINE_VECTOR_FILL ||
             vector.opcode == FONT_ENGINE_VECTOR_EOFILL) &&
            !path_open)
            continue;
        memset(&destination[output], 0, sizeof(destination[output]));
        if (vector.opcode == FONT_ENGINE_VECTOR_MOVE) {
            destination[output].opcode = FONT_ENGINE_OUTLINE_MOVE;
            destination[output].x1 = vector.x1 * scale;
            destination[output].y1 = vector.y1 * scale;
            ++output;
            path_open = 1;
        } else if (vector.opcode == FONT_ENGINE_VECTOR_LINE) {
            destination[output].opcode = FONT_ENGINE_OUTLINE_LINE;
            destination[output].x1 = vector.x1 * scale;
            destination[output].y1 = vector.y1 * scale;
            ++output;
            path_open = 1;
        } else if (vector.opcode == FONT_ENGINE_VECTOR_CUBIC) {
            destination[output].opcode = FONT_ENGINE_OUTLINE_CUBIC;
            destination[output].x1 = vector.x1 * scale;
            destination[output].y1 = vector.y1 * scale;
            destination[output].x2 = vector.x2 * scale;
            destination[output].y2 = vector.y2 * scale;
            destination[output].x3 = vector.x3 * scale;
            destination[output].y3 = vector.y3 * scale;
            ++output;
            path_open = 1;
        } else if (vector.opcode == FONT_ENGINE_VECTOR_CLOSE ||
                   ((vector.opcode == FONT_ENGINE_VECTOR_FILL ||
                     vector.opcode == FONT_ENGINE_VECTOR_EOFILL) &&
                    path_open)) {
            destination[output].opcode = FONT_ENGINE_OUTLINE_CLOSE;
            ++output;
            path_open = 0;
        }
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_type3_glyph_vector(const FontEngineFont *font,
                                                       const FontEngineReaderAbi *reader,
                                                       uint32_t glyph_id,
                                                       FontEngineVectorCommand *commands,
                                                       uint32_t capacity, uint32_t *out_count)
{
    FontEngineType3GlyphInfo glyph;
    FontEngineVectorCommand command;
    FontEngineStatus status;
    uint32_t index;
    double scale;
    if (font == 0 || font->type3_view == 0 || reader == 0 || out_count == 0 ||
        (commands == 0 && capacity != 0u) || font->face_info.units_per_em <= 0.0 || font->em_size <= 0.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    if (reader->type3.glyph == 0 || reader->type3.command == 0)
        return FONT_ENGINE_UNSUPPORTED;
    memset(&glyph, 0, sizeof(glyph));
    glyph.struct_size = (uint32_t)sizeof(glyph);
    glyph.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->type3.glyph(font->type3_view, glyph_id, &glyph);
    if (status != FONT_ENGINE_OK)
        return status;
    if (glyph.text_run_count != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    *out_count = glyph.command_count;
    if (commands == 0 && capacity == 0u)
        return glyph.command_count == 0u ? FONT_ENGINE_OK : FONT_ENGINE_BUFFER_TOO_SMALL;
    if (capacity < glyph.command_count)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    scale = font->em_size / font->face_info.units_per_em;
    for (index = 0u; index < glyph.command_count; ++index) {
        memset(&command, 0, sizeof(command));
        status = reader->type3.command(font->type3_view, glyph_id, index, &command);
        if (status != FONT_ENGINE_OK)
            return status;
        if (command.opcode == FONT_ENGINE_VECTOR_COLOR) {
            commands[index] = command;
            continue;
        }
        if (command.opcode != FONT_ENGINE_VECTOR_STROKE) {
            command.x1 *= scale;
            command.y1 *= scale;
            command.x2 *= scale;
            command.y2 *= scale;
        }
        command.x3 *= scale;
        command.y3 *= scale;
        command.stroke_width *= scale;
        commands[index] = command;
    }
    return FONT_ENGINE_OK;
}

/* Type 3 paints each path separately, with its own winding rule. */
FontEngineStatus font_engine_type3_render(FontEngine *engine, const FontEngineFont *font,
                                                 uint64_t face_identity, uint32_t glyph_id,
                                                 double device_scale, double subpixel_x, double subpixel_y,
                                                 int origin_x, int origin_y, unsigned char *coverage,
                                                 int width, int height, int stride, uint32_t flags,
                                                 unsigned char *rgba, uint32_t foreground)
{
    FontEngineVectorCommand *vectors = 0;
    FontEngineOutlineCommand *outline = 0;
    unsigned char *layer = 0, *clip = 0;
    Type3Partition partition = {0};
    double partition_marker = 0.0;
    FontEngineStatus status;
    uint32_t count = 0u, index, used = 0u;
    uint32_t ends[65], rules[65], groups = 0u, path_start = 0u;
    int x, y;
    unsigned int red = foreground >> 24, green = (foreground >> 16) & 255u;
    unsigned int blue = (foreground >> 8) & 255u, alpha = foreground & 255u;
    size_t pixels;
    status = font_engine_glyph_vector(engine, font, face_identity, glyph_id, 0, 0u, &count);
    if (status == FONT_ENGINE_OK && count == 0u)
        return FONT_ENGINE_OK;
    if (status != FONT_ENGINE_BUFFER_TOO_SMALL || count == 0u)
        return status;
    if (count > (size_t)-1 / sizeof(*vectors) || count > (size_t)-1 / sizeof(*outline) || width < 0 ||
        height < 0 || stride < width || (height != 0 && (size_t)width > (size_t)-1 / (size_t)height))
        return FONT_ENGINE_INVALID_ARGUMENT;
    pixels = (size_t)width * (size_t)height;
    if (pixels == 0u)
        return FONT_ENGINE_OK;
    vectors = (FontEngineVectorCommand *)malloc((size_t)count * sizeof(*vectors));
    outline = (FontEngineOutlineCommand *)malloc((size_t)count * sizeof(*outline));
    layer = (unsigned char *)malloc(pixels);
    if (vectors == 0 || outline == 0 || layer == 0) {
        status = FONT_ENGINE_OUT_OF_MEMORY;
        goto cleanup;
    }
    status = font_engine_glyph_vector(engine, font, face_identity, glyph_id, vectors, count, &count);
    if (status != FONT_ENGINE_OK)
        goto cleanup;
    for (index = 0u; index < count; ++index) {
        const FontEngineVectorCommand *v = &vectors[index];
        FontEngineOutlineCommand *o;
        if (v->opcode == FONT_ENGINE_VECTOR_COLOR) {
            if (rgba != 0) {
                partition_marker = v->stroke_width;
                if (partition_marker == FE_TYPE3_PAINT_PARTITION_BEGIN) {
                    fe_type3_partition_finish(&partition, rgba, width, height, stride);
                    (void)fe_type3_partition_begin(&partition, pixels);
                }
            }
            if (v->x1 < 0.0) {
                red = foreground >> 24;
                green = (foreground >> 16) & 255u;
                blue = (foreground >> 8) & 255u;
                alpha = foreground & 255u;
            } else {
                red = (unsigned int)(v->x1 * 255.0 + 0.5);
                green = (unsigned int)(v->y1 * 255.0 + 0.5);
                blue = (unsigned int)(v->x2 * 255.0 + 0.5);
                alpha = 255u;
            }
            continue;
        }
        if (v->opcode == FONT_ENGINE_VECTOR_CLIP || v->opcode == FONT_ENGINE_VECTOR_EOCLIP) {
            if (groups >= 64u) {
                status = FONT_ENGINE_INVALID_FONT;
                goto cleanup;
            }
            ends[groups] = used;
            rules[groups++] = v->opcode == FONT_ENGINE_VECTOR_EOCLIP;
            path_start = used;
            continue;
        }
        if (v->opcode == FONT_ENGINE_VECTOR_FILL || v->opcode == FONT_ENGINE_VECTOR_EOFILL ||
            v->opcode == FONT_ENGINE_VECTOR_STROKE) {
            uint32_t paint_flags = flags;
            if (rgba != 0 && partition_marker != FE_TYPE3_PAINT_PARTITION_BEGIN &&
                partition_marker != FE_TYPE3_PAINT_PARTITION_NEXT)
                fe_type3_partition_finish(&partition, rgba, width, height, stride);
            if (used == path_start)
                goto reset_path;
            memset(layer, 0, pixels);
            if (v->opcode == FONT_ENGINE_VECTOR_EOFILL)
                paint_flags |= FONT_ENGINE_INTERNAL_FILL_EVEN_ODD;
            if (v->opcode == FONT_ENGINE_VECTOR_STROKE) {
                status = font_engine_vector_stroke(
                    vectors + index - (used - path_start), used - path_start, v->stroke_width, v->line_cap,
                    (uint32_t)v->x2, v->y2, device_scale, subpixel_x, subpixel_y, origin_x, origin_y, layer,
                    width, height, width, paint_flags);
                if (status == FONT_ENGINE_OK && groups != 0u) {
                    size_t p;
                    clip = (unsigned char *)malloc(pixels);
                    if (clip == 0) {
                        status = FONT_ENGINE_OUT_OF_MEMORY;
                        goto cleanup;
                    }
                    status = font_engine_rasterize_clipped_commands(
                        outline, ends, rules, groups, device_scale, origin_x, origin_y, subpixel_x,
                        subpixel_y, clip, width, height, width, paint_flags);
                    if (status == FONT_ENGINE_OK)
                        for (p = 0u; p < pixels; ++p)
                            layer[p] = (unsigned char)((layer[p] * (unsigned int)clip[p] + 127u) / 255u);
                    free(clip);
                    clip = 0;
                }
            } else if (groups != 0u) {
                ends[groups] = used;
                rules[groups] = v->opcode == FONT_ENGINE_VECTOR_EOFILL;
                status = font_engine_rasterize_clipped_commands(
                    outline, ends, rules, groups + 1u, device_scale, origin_x, origin_y, subpixel_x,
                    subpixel_y, layer, width, height, width, paint_flags);
            } else
                status = font_engine_rasterize_outline_commands_phase(
                    outline, used, device_scale, origin_x, origin_y, subpixel_x, subpixel_y, layer, width,
                    height, width, paint_flags | FONT_ENGINE_INTERNAL_EXACT_FILL);
            if (status != FONT_ENGINE_OK)
                goto cleanup;
            if (rgba != 0 && partition.pixels != 0) {
                fe_type3_partition_add(&partition, layer, red, green, blue);
                goto reset_path;
            }
            for (y = 0; y < height; ++y)
                for (x = 0; x < width; ++x) {
                    unsigned int src = layer[(size_t)y * (size_t)width + x];
                    if (rgba != 0) {
                        unsigned char *dst = rgba + (size_t)y * (size_t)stride + (size_t)x * 4u;
                        unsigned int a = (src * alpha + 127u) / 255u;
                        unsigned int old = (dst[3] * (255u - a) + 127u) / 255u;
                        unsigned int combined = a + old;
                        if (combined != 0u) {
                            dst[0] = (unsigned char)((red * a + dst[0] * old + combined / 2u) / combined);
                            dst[1] = (unsigned char)((green * a + dst[1] * old + combined / 2u) / combined);
                            dst[2] = (unsigned char)((blue * a + dst[2] * old + combined / 2u) / combined);
                        }
                        dst[3] = (unsigned char)combined;
                    } else {
                        unsigned char *dst = coverage + (size_t)y * (size_t)stride + x;
                        *dst = (unsigned char)(src + (*dst * (255u - src) + 127u) / 255u);
                    }
                }
        reset_path:
            partition_marker = 0.0;
            used = path_start = groups = 0u;
            continue;
        }
        o = &outline[used++];
        memset(o, 0, sizeof(*o));
        switch (v->opcode) {
        case FONT_ENGINE_VECTOR_MOVE:
            o->opcode = FONT_ENGINE_OUTLINE_MOVE;
            break;
        case FONT_ENGINE_VECTOR_LINE:
            o->opcode = FONT_ENGINE_OUTLINE_LINE;
            break;
        case FONT_ENGINE_VECTOR_CUBIC:
            o->opcode = FONT_ENGINE_OUTLINE_CUBIC;
            break;
        case FONT_ENGINE_VECTOR_CLOSE:
            o->opcode = FONT_ENGINE_OUTLINE_CLOSE;
            break;
        default:
            status = FONT_ENGINE_UNSUPPORTED;
            goto cleanup;
        }
        o->x1 = v->x1;
        o->y1 = v->y1;
        o->x2 = v->x2;
        o->y2 = v->y2;
        o->x3 = v->x3;
        o->y3 = v->y3;
    }
    if (used != 0u)
        status = FONT_ENGINE_INVALID_FONT;
    if (rgba != 0 && status == FONT_ENGINE_OK)
        fe_type3_partition_finish(&partition, rgba, width, height, stride);
cleanup:
    fe_type3_partition_discard(&partition);
    free(clip);
    free(layer);
    free(outline);
    free(vectors);
    return status;
}

FontEngineStatus font_engine_type3_rasterize(FontEngine *engine, const FontEngineFont *font,
                                                    uint64_t face_identity, uint32_t glyph_id,
                                                    double device_scale, double subpixel_x, double subpixel_y,
                                                    int origin_x, int origin_y, unsigned char *coverage,
                                                    int width, int height, int stride, uint32_t flags)
{
    return font_engine_type3_render(engine, font, face_identity, glyph_id, device_scale, subpixel_x,
                                        subpixel_y, origin_x, origin_y, coverage, width, height, stride,
                                        flags, 0, 0u);
}
