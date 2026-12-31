#include "fontengine/reader/AmigaAnimReader.h"
#include "fontengine/reader/AmigaAnimReaderInternal.h"
#include "fontengine/reader/AmigaAnimBody.h"
#include "fontengine/reader/AmigaAnimXor.h"
#include "fontengine/reader/AmigaAnimIffReader.h"
#include "fontengine/reader/AmigaAnimDelta23.h"
#include "fontengine/reader/AmigaAnimDelta4.h"
#include "fontengine/reader/AmigaAnimDelta7.h"
#include "fontengine/reader/AmigaAnimDelta8.h"

#include <stdlib.h>
#include <string.h>
#define AMIGA_ANIM_MAX_BYTES (64u * 1024u * 1024u)
#define AMIGA_ANIM_MAX_PIXELS (16u * 1024u * 1024u)

static uint16_t read_be16(const unsigned char *bytes, uint32_t offset)
{
    return (uint16_t)(((uint16_t)bytes[offset] << 8) | bytes[offset + 1u]);
}
static uint32_t read_be32(const unsigned char *bytes, uint32_t offset)
{
    return ((uint32_t)bytes[offset] << 24) | ((uint32_t)bytes[offset + 1u] << 16) |
           ((uint32_t)bytes[offset + 2u] << 8) | bytes[offset + 3u];
}
static int range_fits(uint32_t offset, uint64_t length, uint32_t limit)
{
    return (uint64_t)offset + length <= limit;
}
static int apply_op5(const unsigned char *bytes, const AmigaAnimChunks *chunks, uint32_t row_bytes,
                     uint32_t height, uint32_t planes, uint32_t xor_mode, unsigned char *planar)
{
    const unsigned char *delta = bytes + chunks->delta_offset;
    uint32_t plane;
    if (chunks->delta_length < 64u)
        return 0;
    for (plane = 0u; plane < planes; ++plane) {
        uint32_t offset = read_be32(delta, plane * 4u), column, position;
        if (offset == 0u)
            continue;
        if (offset < 64u || offset >= chunks->delta_length)
            return 0;
        position = offset;
        for (column = 0u; column < row_bytes; ++column) {
            uint32_t op_count, row = 0u, operation;
            uint32_t base = plane * row_bytes * height;
            if (position >= chunks->delta_length)
                return 0;
            op_count = delta[position++];
            for (operation = 0u; operation < op_count; ++operation) {
                uint32_t code, count, step;
                if (position >= chunks->delta_length)
                    return 0;
                code = delta[position++];
                if (code & 0x80u) {
                    count = code & 0x7fu;
                    if (count == 0u || count > height - row || count > chunks->delta_length - position)
                        return 0;
                    for (step = 0u; step < count; ++step, ++row) {
                        uint32_t target = base + row * row_bytes + column;
                        unsigned char value = delta[position++];
                        planar[target] = xor_mode ? (unsigned char)(planar[target] ^ value) : value;
                    }
                } else if (code != 0u) {
                    if (code > height - row)
                        return 0;
                    row += code;
                } else {
                    if (chunks->delta_length - position < 2u)
                        return 0;
                    count = delta[position++];
                    {
                        unsigned char value = delta[position++];
                        if (count == 0u || count > height - row)
                            return 0;
                        for (step = 0u; step < count; ++step, ++row) {
                            uint32_t target = base + row * row_bytes + column;
                            planar[target] = xor_mode ? (unsigned char)(planar[target] ^ value) : value;
                        }
                    }
                }
            }
        }
    }
    return 1;
}

static int set_palette(const unsigned char *bytes, const AmigaAnimChunks *chunks, uint32_t depth,
                       uint32_t halfbrite, AmigaAnimFrame *frame)
{
    uint32_t index;
    if (chunks->cmap_length == 0u)
        return 1;
    if (chunks->cmap_length % 3u != 0u || chunks->cmap_length / 3u > (1u << depth))
        return 0;
    frame->palette_count = chunks->cmap_length / 3u;
    for (index = 0u; index < frame->palette_count; ++index) {
        uint32_t offset = chunks->cmap_offset + index * 3u;
        frame->palette[index] =
            ((uint32_t)bytes[offset] << 16) | ((uint32_t)bytes[offset + 1u] << 8) | bytes[offset + 2u];
    }
    if (halfbrite) {
        if (frame->palette_count < 32u)
            return 0;
        for (index = 0u; index < 32u; ++index)
            frame->palette[index + 32u] = (frame->palette[index] & 0xfefefeu) >> 1;
        frame->palette_count = 64u;
    }
    return 1;
}

static int append_frame(FontEngineAmigaAnimView *view, uint32_t frame_index,
                        const AmigaAnimChunks *chunks, const unsigned char *planar, uint32_t row_bytes,
                        uint32_t transparent)
{
    AmigaAnimFrame *frame = &view->frames[frame_index];
    unsigned char *pixels = view->palette_indices + frame_index * view->pixel_count;
    unsigned char *coverage = view->coverage + frame_index * view->pixel_count;
    uint32_t x, y;
    if (!set_palette(view->bytes, chunks, view->depth, view->halfbrite, frame) || frame->palette_count == 0u)
        return 0;
    for (y = 0u; y < view->height; ++y) {
        for (x = 0u; x < view->width; ++x) {
            uint32_t plane, color = 0u;
            uint32_t pixel = y * view->width + x;
            for (plane = 0u; plane < view->depth; ++plane) {
                uint32_t offset = (plane * view->height + y) * row_bytes + x / 8u;
                if ((planar[offset] & (0x80u >> (x & 7u))) != 0u)
                    color |= 1u << plane;
            }
            pixels[pixel] = (unsigned char)color;
            if ((!view->ham && color >= frame->palette_count) ||
                (view->ham && (color >> (view->depth - 2u)) == 0u && color >= frame->palette_count)) {
                coverage[pixel] = 0u;
                continue;
            }
            if (view->masking == 1u) {
                uint32_t offset = (view->depth * view->height + y) * row_bytes + x / 8u;
                coverage[pixel] = (planar[offset] & (0x80u >> (x & 7u))) ? 255u : 0u;
            } else if (view->masking == 2u) {
                coverage[pixel] = color == transparent ? 0u : 255u;
            } else {
                coverage[pixel] = 255u;
            }
        }
    }
    return 1;
}

static int decode_animation(FontEngineAmigaAnimView *view)
{
    AmigaAnimChunks *chunks;
    unsigned char *buffers[2] = {0, 0};
    uint32_t cursor = 12u, frame_index, total_pixels;
    uint32_t row_bytes, planes, planar_size, transparent, history_count = 0u;
    uint64_t workspace_size;
    int visible = 0;
    chunks = (AmigaAnimChunks *)calloc(view->frame_count, sizeof(chunks[0]));
    if (chunks == 0)
        return -1;
    if (memcmp(view->bytes + 8u, "ILBM", 4u) == 0) {
        if (!fe_amiga_anim_parse_chunks(view->bytes, 8u, view->byte_count, &chunks[0])) {
            free(chunks);
            return 0;
        }
    } else {
        for (frame_index = 0u; frame_index < view->frame_count; ++frame_index) {
            uint32_t size = read_be32(view->bytes, cursor + 4u);
            if (!fe_amiga_anim_parse_chunks(view->bytes, cursor + 8u, cursor + 8u + size,
                                             &chunks[frame_index])) {
                free(chunks);
                return 0;
            }
            cursor += 8u + size + (size & 1u);
        }
    }
    for (frame_index = 0u; frame_index < view->frame_count; ++frame_index) {
        const AmigaAnimChunks *frame = &chunks[frame_index];
        uint32_t mode;
        if (frame->camg_offset == 0u)
            continue;
        if (frame->camg_length != 4u) {
            free(chunks);
            return 0;
        }
        mode = read_be32(view->bytes, frame->camg_offset);
        if (((mode & 0x800u) != 0u && (view->depth != 6u && view->depth != 8u)) ||
            ((mode & 0x80u) != 0u && (view->depth != 6u || (mode & 0x800u) != 0u)) ||
            (frame_index != 0u && (((mode & 0x80u) != 0u) != (view->halfbrite != 0u) ||
                                   ((mode & 0x800u) != 0u) != (view->ham != 0u)))) {
            free(chunks);
            return -2;
        }
        if (frame_index == 0u) {
            view->halfbrite = (mode & 0x80u) != 0u;
            view->ham = (mode & 0x800u) != 0u;
        }
    }
    if (chunks[0].bmhd_length != 20u || (chunks[0].body_length == 0u && chunks[0].delta_length == 0u) ||
        (!chunks[0].cmap_length) || chunks[0].cmap_length % 3u != 0u ||
        chunks[0].cmap_length / 3u > (1u << view->depth) ||
        (chunks[0].anhd_length != 0u && chunks[0].anhd_length != 40u) ||
        (chunks[0].body_length != 0u && chunks[0].anhd_length != 0u &&
         view->bytes[chunks[0].anhd_offset] != 0u) ||
        (chunks[0].body_length == 0u &&
         (chunks[0].anhd_length != 40u ||
          (view->bytes[chunks[0].anhd_offset] != 7u && view->bytes[chunks[0].anhd_offset] != 8u) ||
          view->bytes[chunks[0].anhd_offset + 18u] != 0u ||
          (read_be32(view->bytes, chunks[0].anhd_offset + 20u) & ~1u) != 0u))) {
        free(chunks);
        return 0;
    }
    row_bytes = ((view->width + 15u) / 16u) * 2u;
    planes = view->depth + (view->masking == 1u ? 1u : 0u);
    planar_size = row_bytes * view->height * planes;
    total_pixels = view->pixel_count * view->frame_count;
    view->palette_indices = (unsigned char *)malloc(total_pixels);
    view->coverage = (unsigned char *)malloc(total_pixels);
    /* Retain extra reference planes when a delta names an older frame. */
    for (frame_index = 1u; frame_index < view->frame_count; ++frame_index) {
        const AmigaAnimChunks *f = &chunks[frame_index];
        if (f->anhd_length == 40u &&
            (view->bytes[f->anhd_offset] == 1u || view->bytes[f->anhd_offset] == 2u ||
             view->bytes[f->anhd_offset] == 3u || view->bytes[f->anhd_offset] == 4u ||
             view->bytes[f->anhd_offset] == 6u)) {
            uint32_t back = view->bytes[f->anhd_offset + 18u];
            uint32_t minimum = view->bytes[f->anhd_offset] == 6u ? 4u : 2u;
            if (minimum == 4u && back != 4u) {
                free(chunks);
                return 0;
            }
            if (history_count < minimum)
                history_count = minimum;
            if (back > history_count)
                history_count = back;
        }
    }
    if (history_count > view->frame_count)
        history_count = view->frame_count;
    workspace_size = (uint64_t)planar_size * (1u + history_count);
    if (workspace_size > (uint64_t)((size_t)-1)) {
        free(chunks);
        return -1;
    }
    buffers[0] = (unsigned char *)malloc((size_t)workspace_size);
    buffers[1] = (unsigned char *)malloc(planar_size);
    if (view->palette_indices == 0 || view->coverage == 0 || buffers[0] == 0 || buffers[1] == 0) {
        free(chunks);
        free(buffers[0]);
        free(buffers[1]);
        return -1;
    }
    transparent = read_be16(view->bytes, chunks[0].bmhd_offset + 12u);
    if (chunks[0].body_length != 0u
            ? !fe_amiga_anim_decode_body(
                  view->bytes, &chunks[0], row_bytes, view->height, planes, view->compression, buffers[0],
                  planar_size,
                  view->frame_count > 1u && chunks[1].anhd_length == 40u &&
                      (view->bytes[chunks[1].anhd_offset] == 7u || view->bytes[chunks[1].anhd_offset] == 8u))
            : (memset(buffers[0], 0, planar_size),
               !(view->bytes[chunks[0].anhd_offset] == 7u ? fe_amiga_anim_apply_delta7
                                                          : fe_amiga_anim_apply_delta8)(
                   view->bytes, &chunks[0], row_bytes, view->height, planes > 8u ? 8u : planes,
                   read_be32(view->bytes, chunks[0].anhd_offset + 20u) & 1u, buffers[0]))) {
        goto invalid_frames;
    }
    memcpy(buffers[1], buffers[0], planar_size);
    if (history_count != 0u)
        memcpy(buffers[0] + planar_size, buffers[0], planar_size);
    if (!set_palette(view->bytes, &chunks[0], view->depth, view->halfbrite, &view->frames[0]) ||
        !append_frame(view, 0u, &chunks[0], buffers[0], row_bytes, transparent)) {
        free(chunks);
        free(buffers[0]);
        free(buffers[1]);
        return 0;
    }
    for (frame_index = 1u; frame_index < view->frame_count; ++frame_index) {
        const AmigaAnimChunks *frame = &chunks[frame_index];
        uint32_t operation, target = 1u - (uint32_t)visible;
        if (frame->bmhd_length != 0u ||
            (frame->cmap_length != 0u &&
             !set_palette(view->bytes, frame, view->depth, view->halfbrite, &view->frames[frame_index])) ||
            frame->anhd_length != 40u) {
            goto invalid_frames;
        }
        if (frame->cmap_length == 0u)
            view->frames[frame_index] = view->frames[frame_index - 1u];
        operation = view->bytes[frame->anhd_offset];
        if (history_count != 0u && operation != 0u) {
            uint32_t back = view->bytes[frame->anhd_offset + 18u];
            uint32_t ref;
            if (back == 0u)
                back = 2u;
            ref = frame_index > back ? frame_index - back : 0u;
            memcpy(buffers[target], buffers[0] + (size_t)planar_size * (1u + ref % history_count),
                   planar_size);
        }
        if (operation == 1u) {
            uint32_t back = view->bytes[frame->anhd_offset + 18u];
            int result;
            if (back == 1u)
                memcpy(buffers[target], buffers[visible], planar_size);
            result = fe_amiga_anim_apply_xor(view->bytes, frame, view->width, view->height,
                                             view->depth, view->masking, view->compression,
                                             buffers[target]);
            if (result != 1) {
                if (result < 0) {
                    free(chunks);
                    free(buffers[0]);
                    free(buffers[1]);
                    return result;
                }
                goto invalid_frames;
            }
        } else if (operation == 0u) {
            if (!fe_amiga_anim_decode_body(view->bytes, frame, row_bytes, view->height, planes,
                                            view->compression, buffers[target], planar_size, 0u)) {
                goto invalid_frames;
            }
        } else if (operation == 4u) {
            uint32_t bits = read_be32(view->bytes, frame->anhd_offset + 20u);
            int result;
            if (frame->delta_length == 0u)
                goto invalid_frames;
            result = fe_amiga_anim_apply_delta4(view->bytes, frame, row_bytes, view->height,
                                                   planes, bits, buffers[target]);
            if (result != 1) {
                if (result < 0) {
                    free(chunks);
                    free(buffers[0]);
                    free(buffers[1]);
                    return result;
                }
                goto invalid_frames;
            }
        } else if (operation == 5u || operation == 6u) {
            uint32_t interleave = view->bytes[frame->anhd_offset + 18u];
            uint32_t bits = read_be32(view->bytes, frame->anhd_offset + 20u);
            if ((operation == 6u ? interleave != 4u : interleave > 2u) || (bits & ~6u) != 0u ||
                ((planes > 8u && !view->ham) || frame->delta_length == 0u)) {
                goto invalid_frames;
            }
            if (interleave == 1u)
                memcpy(buffers[target], buffers[visible], planar_size);
            if (!apply_op5(view->bytes, frame, row_bytes, view->height, planes > 8u ? 8u : planes,
                           (bits & 6u) != 0u, buffers[target])) {
                goto invalid_frames;
            }
        } else if (operation == 2u || operation == 3u || operation == 7u || operation == 8u) {
            uint32_t interleave = view->bytes[frame->anhd_offset + 18u];
            uint32_t bits = read_be32(view->bytes, frame->anhd_offset + 20u);
            if ((operation >= 7u && (interleave > 2u || (bits & ~1u) != 0u)) ||
                frame->delta_length == 0u) {
                goto invalid_frames;
            }
            if (interleave == 1u)
                memcpy(buffers[target], buffers[visible], planar_size);
            if (!(operation < 4u    ? fe_amiga_anim_apply_delta23
                  : operation == 7u ? fe_amiga_anim_apply_delta7
                                    : fe_amiga_anim_apply_delta8)(
                    view->bytes, frame, row_bytes, view->height, planes > 8u ? 8u : planes,
                    operation < 4u ? operation == 2u : bits & 1u, buffers[target])) {
                goto invalid_frames;
            }
        } else {
            goto invalid_frames;
        }
        if (!append_frame(view, frame_index, frame, buffers[target], row_bytes, transparent))
            goto invalid_frames;
        if (history_count != 0u)
            memcpy(buffers[0] + (size_t)planar_size * (1u + frame_index % history_count), buffers[target],
                   planar_size);
        visible = (int)target;
    }
    fe_amiga_anim_record_stereo(view, chunks);
    free(chunks);
    free(buffers[0]);
    free(buffers[1]);
    return 1;
invalid_frames:
    free(chunks);
    free(buffers[0]);
    free(buffers[1]);
    return 0;
}
FontEngineStatus font_engine_open_amiga_anim(const unsigned char *bytes, uint32_t byte_count,
                                                    FontEngineAmigaAnimView **out_view)
{
    FontEngineAmigaAnimView *view;
    uint32_t frame_count;
    int result;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count < 12u || byte_count > AMIGA_ANIM_MAX_BYTES ||
        !fe_amiga_anim_count_frames(bytes, byte_count, &frame_count))
        return FONT_ENGINE_INVALID_FONT;
    view = (FontEngineAmigaAnimView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->bytes = bytes;
    view->byte_count = byte_count;
    view->frame_count = frame_count;
    {
        uint32_t first_frame = memcmp(bytes + 8u, "ILBM", 4u) == 0 ? 0u : 12u;
        uint32_t bmhd = first_frame + 8u;
        uint32_t form_length = read_be32(bytes, first_frame + 4u);
        AmigaAnimChunks first;
        memset(&first, 0, sizeof(first));
        if (!fe_amiga_anim_parse_chunks(bytes, bmhd, bmhd + form_length, &first) ||
            first.bmhd_length != 20u) {
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        view->width = read_be16(bytes, first.bmhd_offset);
        view->height = read_be16(bytes, first.bmhd_offset + 2u);
        view->depth = bytes[first.bmhd_offset + 8u];
        view->masking = bytes[first.bmhd_offset + 9u];
        view->compression = bytes[first.bmhd_offset + 10u];
        if (view->width == 0u || view->height == 0u || view->depth == 0u || view->depth > 8u ||
            (view->masking != 0u && view->masking != 1u && view->masking != 2u) || view->compression > 1u) {
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        if ((uint64_t)view->width * view->height * frame_count > AMIGA_ANIM_MAX_PIXELS ||
            (view->masking == 2u && read_be16(bytes, first.bmhd_offset + 12u) >= (1u << view->depth))) {
            free(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        view->pixel_count = view->width * view->height;
    }
    view->frames = (AmigaAnimFrame *)calloc(frame_count, sizeof(view->frames[0]));
    if (view->frames == 0) {
        free(view);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    result = decode_animation(view);
    if (result != 1) {
        free(view->frames);
        free(view->palette_indices);
        free(view->coverage);
        free(view);
        return result == -2 ? FONT_ENGINE_UNSUPPORTED
               : result < 0 ? FONT_ENGINE_OUT_OF_MEMORY
                            : FONT_ENGINE_INVALID_FONT;
    }
    *out_view = view;
    return FONT_ENGINE_OK;
}
void font_engine_close_amiga_anim(FontEngineAmigaAnimView *view)
{
    if (view != 0) {
        free(view->frames);
        free(view->palette_indices);
        free(view->coverage);
        free(view);
    }
}
FontEngineStatus font_engine_amiga_anim_info(const FontEngineAmigaAnimView *view,
                                                    FontEngineAmigaAnimInfo *out_info)
{
    FontEngineAmigaAnimInfo info;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.frame_count = view->frame_count;
    info.width = view->width;
    info.height = view->height;
    info.depth = view->depth;
    info.masking = view->masking;
    info.compression = view->compression;
    *out_info = info;
    return FONT_ENGINE_OK;
}
