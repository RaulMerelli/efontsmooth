#include "fontengine/reader/Woff2Transform.h"

#include "fontengine/reader/Woff2GlyfInternal.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define WOFF2_MAX_BYTES (64u * 1024u * 1024u)
#define WOFF2_GLYF_STREAMS 7u
#define WOFF2_GLYF_HEADER 36u
#define WOFF2_OVERLAP_BITMAP 0x0001u
#define WOFF2_GLYF_END 0x0000u
#define WOFF2_GLYF_COMPOSITE 0xffffu
#define WOFF2_COMPOSITE_INSTRUCTIONS 0x0100u
#define WOFF2_GLYF_HEADER_BYTES 10u
#define WOFF2_DEFAULT_GLYPH_BYTES 5120u

static uint32_t round2(uint32_t value)
{
    return (value + 1u) & ~1u;
}

static int copy_cursor_bytes(Woff2Cursor *cursor, unsigned char *destination, uint32_t count)
{
    if (!cursor || (!destination && count) || cursor->position > cursor->size ||
        count > cursor->size - cursor->position)
        return 0;
    if (count)
        memcpy(destination, cursor->bytes + cursor->position, count);
    cursor->position += count;
    return 1;
}

static int cursor_at_end(const Woff2Cursor *cursor)
{
    return cursor && cursor->position == cursor->size;
}

static int ensure_glyph_capacity(unsigned char **buffer, uint32_t *capacity, uint32_t required,
                                 uint32_t maximum)
{
    uint32_t next;
    unsigned char *grown;

    if (required <= *capacity)
        return 1;
    if (required > maximum)
        return 0;
    next = *capacity ? *capacity : WOFF2_DEFAULT_GLYPH_BYTES;
    while (next < required) {
        if (next > maximum / 2u) {
            next = maximum;
            break;
        }
        next *= 2u;
    }
    grown = (unsigned char *)realloc(*buffer, next ? next : 1u);
    if (!grown)
        return 0;
    *buffer = grown;
    *capacity = next;
    return 1;
}

static int read_glyph_bbox(Woff2Cursor *bbox, unsigned char *glyph, uint32_t capacity)
{
    return capacity >= WOFF2_GLYF_HEADER_BYTES && copy_cursor_bytes(bbox, glyph + 2u, 8u);
}

static int build_composite_glyph(Woff2Cursor *composite, Woff2Cursor *glyph_stream,
                                 Woff2Cursor *bbox, Woff2Cursor *instructions, unsigned char **glyph,
                                 uint32_t *capacity, uint32_t maximum, uint32_t *out_size)
{
    uint32_t composite_size;
    uint32_t instruction_size;
    uint32_t required;
    uint32_t position;
    uint32_t composite_start;
    int has_instructions;

    composite_start = composite->position;
    if (!fe_woff2_size_composite(composite, &composite_size, &has_instructions) ||
        !read_glyph_bbox(bbox, *glyph, *capacity))
        return 0;
    composite->position = composite_start;
    instruction_size = 0u;
    if (has_instructions && !fe_woff2_read_255ushort(glyph_stream, &instruction_size))
        return 0;
    if (composite_size > UINT32_MAX - WOFF2_GLYF_HEADER_BYTES ||
        instruction_size > UINT32_MAX - WOFF2_GLYF_HEADER_BYTES - composite_size)
        return 0;
    required = WOFF2_GLYF_HEADER_BYTES + composite_size + instruction_size;
    if (has_instructions) {
        if (required > UINT32_MAX - 2u)
            return 0;
        required += 2u;
    }
    if (!ensure_glyph_capacity(glyph, capacity, required, maximum) ||
        !copy_cursor_bytes(composite, *glyph + WOFF2_GLYF_HEADER_BYTES, composite_size))
        return 0;
    position = WOFF2_GLYF_HEADER_BYTES + composite_size;
    if (has_instructions) {
        fe_woff2_write_be16(*glyph + position, (uint16_t)instruction_size);
        position += 2u;
        if (!copy_cursor_bytes(instructions, *glyph + position, instruction_size))
            return 0;
        position += instruction_size;
    }
    *out_size = position;
    return 1;
}

static int build_simple_glyph(Woff2Cursor *points_stream, Woff2Cursor *flags_stream,
                              Woff2Cursor *triplets, Woff2Cursor *bbox, Woff2Cursor *glyph_stream,
                              Woff2Cursor *instructions, const unsigned char *bbox_bitmap,
                              const unsigned char *overlap_bitmap, uint32_t glyph_index, uint16_t contours,
                              unsigned char **glyph, uint32_t *capacity, Woff2Point **points,
                              uint32_t *points_capacity, uint32_t *contour_counts, uint32_t *out_size)
{
    uint32_t contour;
    uint32_t contour_points;
    uint32_t total_points;
    uint32_t required_points;
    uint32_t flag_size;
    uint32_t triplet_bytes;
    uint32_t instruction_size;
    uint32_t size_needed;
    uint32_t point_offset;
    int32_t end_point;
    Woff2Point *grown;

    total_points = 0u;
    for (contour = 0u; contour < contours; ++contour) {
        /* Each contour needs at least one point; endPtsOfContours is uint16. */
        if (!fe_woff2_read_255ushort(points_stream, &contour_points) || !contour_points ||
            contour_points > 65536u - total_points)
            return 0;
        contour_counts[contour] = contour_points;
        total_points += contour_points;
    }
    flag_size = total_points;
    if (flag_size > flags_stream->size - flags_stream->position)
        return 0;
    if (total_points > *points_capacity) {
        required_points = total_points;
        grown = (Woff2Point *)realloc(*points, (size_t)required_points * sizeof(**points));
        if (!grown && required_points)
            return 0;
        *points = grown;
        *points_capacity = required_points;
    }
    if (!fe_woff2_triplet_decode(flags_stream->bytes + flags_stream->position, flag_size,
                                  triplets->bytes + triplets->position, triplets->size - triplets->position,
                                  total_points, *points, &triplet_bytes))
        return 0;
    flags_stream->position += flag_size;
    triplets->position += triplet_bytes;
    if (!fe_woff2_read_255ushort(glyph_stream, &instruction_size))
        return 0;
    if (total_points > (UINT32_MAX - 12u - (uint32_t)contours * 2u - instruction_size) / 5u)
        return 0;
    size_needed = 12u + (uint32_t)contours * 2u + 5u * total_points + instruction_size;
    if (!ensure_glyph_capacity(glyph, capacity, size_needed, WOFF2_MAX_BYTES))
        return 0;
    fe_woff2_write_be16(*glyph, contours);
    if ((bbox_bitmap[glyph_index >> 3] & (0x80u >> (glyph_index & 7u))) != 0u) {
        if (!read_glyph_bbox(bbox, *glyph, *capacity))
            return 0;
    } else if (!fe_woff2_compute_bbox(*points, total_points, *glyph, *capacity)) {
        return 0;
    }
    point_offset = WOFF2_GLYF_HEADER_BYTES;
    end_point = -1;
    for (contour = 0u; contour < contours; ++contour) {
        end_point += (int32_t)contour_counts[contour];
        if (end_point >= 65536)
            return 0;
        fe_woff2_write_be16(*glyph + point_offset, (uint16_t)end_point);
        point_offset += 2u;
    }
    fe_woff2_write_be16(*glyph + point_offset, (uint16_t)instruction_size);
    point_offset += 2u;
    if (!copy_cursor_bytes(instructions, *glyph + point_offset, instruction_size))
        return 0;
    point_offset += instruction_size;
    if (total_points && !fe_woff2_store_points(*points, total_points, contours, instruction_size,
                                                overlap_bitmap && (overlap_bitmap[glyph_index >> 3] &
                                                                   (0x80u >> (glyph_index & 7u))) != 0u,
                                                *glyph, *capacity, &point_offset))
        return 0;
    *out_size = point_offset;
    (void)overlap_bitmap;
    return 1;
}

static void release_outputs(unsigned char *glyf, unsigned char *loca, unsigned char *glyph_buffer,
                            Woff2Point *points, uint32_t *contour_counts, int16_t *x_mins)
{
    free(glyf);
    free(loca);
    free(glyph_buffer);
    free(points);
    free(contour_counts);
    free(x_mins);
}

static int write_loca_value(unsigned char *loca, uint32_t size, uint32_t index, uint32_t index_format,
                            uint32_t value)
{
    uint32_t offset;

    if (index_format == 0u) {
        offset = index * 2u;
        if ((value & 1u) != 0u || value > 0x1fffeu || offset > size || size - offset < 2u)
            return 0;
        fe_woff2_write_be16(loca + offset, (uint16_t)(value >> 1));
    } else {
        offset = index * 4u;
        if (offset > size || size - offset < 4u)
            return 0;
        fe_woff2_write_be32(loca + offset, value);
    }
    return 1;
}

void fe_woff2_release_glyph_metrics(Woff2GlyphMetrics *metrics)
{
    if (!metrics)
        return;
    free(metrics->x_mins);
    metrics->x_mins = 0;
    metrics->glyph_count = 0u;
    metrics->index_format = 0u;
}

int fe_woff2_reconstruct_glyf(const unsigned char *input, uint32_t input_size, uint32_t loca_size,
                               unsigned char **out_glyf, unsigned char **out_loca,
                               uint32_t *out_glyf_size, Woff2GlyphMetrics *out_metrics)
{
    const unsigned char *substream_data[WOFF2_GLYF_STREAMS];
    const unsigned char *overlap_bitmap;
    const unsigned char *bbox_bitmap;
    uint32_t substream_sizes[WOFF2_GLYF_STREAMS];
    uint32_t offset;
    uint32_t stream_index;
    uint32_t overlap_length;
    uint32_t bitmap_length;
    uint32_t expected_loca;
    uint32_t glyph_index;
    uint32_t glyph_size;
    uint32_t padded_size;
    uint32_t padding;
    uint32_t glyph_offset;
    uint32_t current_offset;
    uint32_t contour_capacity;
    uint32_t points_capacity;
    uint16_t version;
    uint16_t flags;
    uint16_t glyph_count;
    uint16_t index_format;
    uint16_t contours;
    uint16_t raw_xmin;
    Woff2Cursor header;
    Woff2Cursor contour_stream;
    Woff2Cursor points_stream;
    Woff2Cursor flags_stream;
    Woff2Cursor triplets;
    Woff2Cursor composite_stream;
    Woff2Cursor bbox_stream;
    Woff2Cursor instructions;
    unsigned char *glyf;
    unsigned char *loca;
    unsigned char *glyph_buffer;
    uint32_t glyph_capacity;
    uint32_t glyf_capacity;
    uint32_t required_glyf;
    Woff2Point *points;
    uint32_t *contour_counts;
    int16_t *x_mins;

    if (!input || !input_size || !out_glyf || !out_loca || !out_glyf_size || !out_metrics ||
        loca_size > WOFF2_MAX_BYTES)
        return 0;
    *out_glyf = 0;
    *out_loca = 0;
    *out_glyf_size = 0u;
    out_metrics->glyph_count = 0u;
    out_metrics->index_format = 0u;
    out_metrics->x_mins = 0;
    header.bytes = input;
    header.size = input_size;
    header.position = 0u;
    if (!fe_woff2_cursor_u16(&header, &version) || !fe_woff2_cursor_u16(&header, &flags) ||
        !fe_woff2_cursor_u16(&header, &glyph_count) || !fe_woff2_cursor_u16(&header, &index_format) ||
        version != 0u || (flags & (uint16_t)~WOFF2_OVERLAP_BITMAP) != 0u || !glyph_count || index_format > 1u)
        return 0;
    expected_loca = (index_format ? 4u : 2u) * ((uint32_t)glyph_count + 1u);
    if (loca_size != expected_loca || input_size < WOFF2_GLYF_HEADER)
        return 0;
    offset = WOFF2_GLYF_HEADER;
    for (stream_index = 0u; stream_index < WOFF2_GLYF_STREAMS; ++stream_index) {
        substream_sizes[stream_index] = fe_woff2_read_be32(input + 8u + stream_index * 4u);
        if (substream_sizes[stream_index] > input_size - offset)
            return 0;
        substream_data[stream_index] = input + offset;
        offset += substream_sizes[stream_index];
    }
    overlap_length = (flags & WOFF2_OVERLAP_BITMAP) ? ((uint32_t)glyph_count + 7u) >> 3 : 0u;
    if (offset > input_size || input_size - offset != overlap_length)
        return 0;
    overlap_bitmap = overlap_length ? input + offset : 0;
    bitmap_length = (((uint32_t)glyph_count + 31u) >> 5) << 2;
    if (bitmap_length > substream_sizes[5])
        return 0;
    bbox_bitmap = substream_data[5];
    contour_stream.bytes = substream_data[0];
    contour_stream.size = substream_sizes[0];
    contour_stream.position = 0u;
    points_stream.bytes = substream_data[1];
    points_stream.size = substream_sizes[1];
    points_stream.position = 0u;
    flags_stream.bytes = substream_data[2];
    flags_stream.size = substream_sizes[2];
    flags_stream.position = 0u;
    triplets.bytes = substream_data[3];
    triplets.size = substream_sizes[3];
    triplets.position = 0u;
    composite_stream.bytes = substream_data[4];
    composite_stream.size = substream_sizes[4];
    composite_stream.position = 0u;
    bbox_stream.bytes = substream_data[5];
    bbox_stream.size = substream_sizes[5];
    bbox_stream.position = bitmap_length;
    instructions.bytes = substream_data[6];
    instructions.size = substream_sizes[6];
    instructions.position = 0u;

    glyf_capacity = WOFF2_DEFAULT_GLYPH_BYTES;
    glyf = (unsigned char *)malloc(glyf_capacity ? glyf_capacity : 1u);
    /* Reconstructed glyphs can require long offsets even when the input uses
       short loca. Keep full offsets until the final size is known. */
    loca = (unsigned char *)calloc(((size_t)glyph_count + 1u) * 4u, 1u);
    glyph_capacity = WOFF2_DEFAULT_GLYPH_BYTES;
    glyph_buffer = (unsigned char *)malloc(glyph_capacity ? glyph_capacity : 1u);
    contour_capacity = 65535u;
    contour_counts = (uint32_t *)malloc((size_t)contour_capacity * sizeof(*contour_counts));
    points_capacity = 0u;
    points = 0;
    x_mins = (int16_t *)calloc(glyph_count, sizeof(*x_mins));
    if (!glyf || !loca || !glyph_buffer || !contour_counts || !x_mins) {
        release_outputs(glyf, loca, glyph_buffer, points, contour_counts, x_mins);
        return 0;
    }
    current_offset = 0u;
    for (glyph_index = 0u; glyph_index < glyph_count; ++glyph_index) {
        int has_bbox;

        if (!fe_woff2_cursor_u16(&contour_stream, &contours)) {
            release_outputs(glyf, loca, glyph_buffer, points, contour_counts, x_mins);
            return 0;
        }
        has_bbox = (bbox_bitmap[glyph_index >> 3] & (0x80u >> (glyph_index & 7u))) != 0u;
        glyph_size = 0u;
        if (contours == WOFF2_GLYF_COMPOSITE) {
            if (!has_bbox ||
                !ensure_glyph_capacity(&glyph_buffer, &glyph_capacity, WOFF2_GLYF_HEADER_BYTES, WOFF2_MAX_BYTES)) {
                release_outputs(glyf, loca, glyph_buffer, points, contour_counts, x_mins);
                return 0;
            }
            fe_woff2_write_be16(glyph_buffer, WOFF2_GLYF_COMPOSITE);
            if (!build_composite_glyph(&composite_stream, &triplets, &bbox_stream, &instructions,
                                       &glyph_buffer, &glyph_capacity, WOFF2_MAX_BYTES, &glyph_size)) {
                release_outputs(glyf, loca, glyph_buffer, points, contour_counts, x_mins);
                return 0;
            }
        } else if ((contours & 0x8000u) != 0u) {
            /* WOFF2 defines only -1 as a composite contour count. */
            release_outputs(glyf, loca, glyph_buffer, points, contour_counts, x_mins);
            return 0;
        } else if (contours != WOFF2_GLYF_END) {
            if (!ensure_glyph_capacity(&glyph_buffer, &glyph_capacity, WOFF2_GLYF_HEADER_BYTES, WOFF2_MAX_BYTES) ||
                !build_simple_glyph(&points_stream, &flags_stream, &triplets, &bbox_stream, &triplets,
                                    &instructions, bbox_bitmap, overlap_bitmap, glyph_index, contours,
                                    &glyph_buffer, &glyph_capacity, &points, &points_capacity, contour_counts,
                                    &glyph_size)) {
                release_outputs(glyf, loca, glyph_buffer, points, contour_counts, x_mins);
                return 0;
            }
        } else if (has_bbox) {
            release_outputs(glyf, loca, glyph_buffer, points, contour_counts, x_mins);
            return 0;
        }
        if (!write_loca_value(loca, ((uint32_t)glyph_count + 1u) * 4u, glyph_index, 1u, current_offset) ||
            current_offset > WOFF2_MAX_BYTES - glyph_size) {
            release_outputs(glyf, loca, glyph_buffer, points, contour_counts, x_mins);
            return 0;
        }
        glyph_offset = current_offset;
        padded_size = round2(glyph_size);
        if (padded_size < glyph_size || current_offset > WOFF2_MAX_BYTES - padded_size) {
            release_outputs(glyf, loca, glyph_buffer, points, contour_counts, x_mins);
            return 0;
        }
        required_glyf = current_offset + padded_size;
        if (!ensure_glyph_capacity(&glyf, &glyf_capacity, required_glyf, WOFF2_MAX_BYTES)) {
            release_outputs(glyf, loca, glyph_buffer, points, contour_counts, x_mins);
            return 0;
        }
        if (glyph_size)
            memcpy(glyf + current_offset, glyph_buffer, glyph_size);
        current_offset += padded_size;
        for (padding = glyph_size; padding < padded_size; ++padding)
            glyf[glyph_offset + padding] = 0u;
        if (contours != WOFF2_GLYF_END) {
            raw_xmin = fe_woff2_read_be16(glyph_buffer + 2u);
            x_mins[glyph_index] =
                raw_xmin < 0x8000u ? (int16_t)raw_xmin : (int16_t)((int32_t)raw_xmin - 65536);
        }
    }
    if (!write_loca_value(loca, ((uint32_t)glyph_count + 1u) * 4u, glyph_count, 1u, current_offset) ||
        !cursor_at_end(&contour_stream) || !cursor_at_end(&points_stream) ||
        !cursor_at_end(&flags_stream) || !cursor_at_end(&triplets) || !cursor_at_end(&composite_stream) ||
        !cursor_at_end(&bbox_stream) || !cursor_at_end(&instructions)) {
        release_outputs(glyf, loca, glyph_buffer, points, contour_counts, x_mins);
        return 0;
    }
    /* A short loca must represent every reconstructed offset. Changing the
       format would contradict the transformed table's declared indexFormat. */
    if (index_format == 0u && current_offset > 0x1fffeu) {
        release_outputs(glyf, loca, glyph_buffer, points, contour_counts, x_mins);
        return 0;
    }
    if (index_format == 0u) {
        for (glyph_index = 0u; glyph_index <= glyph_count; ++glyph_index) {
            uint32_t value = fe_woff2_read_be32(loca + glyph_index * 4u);
            fe_woff2_write_be16(loca + glyph_index * 2u, (uint16_t)(value >> 1));
        }
    }
    free(glyph_buffer);
    free(points);
    free(contour_counts);
    out_metrics->glyph_count = glyph_count;
    out_metrics->index_format = index_format;
    out_metrics->x_mins = x_mins;
    *out_glyf = glyf;
    *out_loca = loca;
    *out_glyf_size = current_offset;
    return 1;
}
