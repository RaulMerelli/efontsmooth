#include "fontengine/reader/AmigaAnimIffReader.h"

#include <stdint.h>
#include <string.h>

static uint32_t read_be32(const unsigned char *bytes, uint32_t offset)
{
    return ((uint32_t)bytes[offset] << 24) | ((uint32_t)bytes[offset + 1u] << 16) |
           ((uint32_t)bytes[offset + 2u] << 8) | bytes[offset + 3u];
}

static int range_fits(uint32_t offset, uint64_t length, uint32_t limit)
{
    return (uint64_t)offset + length <= limit;
}

static int chunk_id(const unsigned char *bytes, uint32_t offset, const char id[4])
{
    return memcmp(bytes + offset, id, 4u) == 0;
}

int fe_amiga_anim_parse_chunks(const unsigned char *bytes, uint32_t start, uint32_t end,
                                AmigaAnimChunks *chunks)
{
    uint32_t cursor;
    if (start > end || end - start < 4u || !chunk_id(bytes, start, "ILBM"))
        return 0;
    cursor = start + 4u;
    while (cursor < end) {
        uint32_t length, next;
        if (!range_fits(cursor, 8u, end))
            return 0;
        length = read_be32(bytes, cursor + 4u);
        if (length > UINT32_MAX - 8u - (length & 1u))
            return 0;
        next = cursor + 8u + length + (length & 1u);
        if (next < cursor || next > end)
            return 0;
        if (chunk_id(bytes, cursor, "BMHD")) {
            chunks->bmhd_offset = cursor + 8u;
            chunks->bmhd_length = length;
        } else if (chunk_id(bytes, cursor, "ANHD")) {
            chunks->anhd_offset = cursor + 8u;
            chunks->anhd_length = length;
        } else if (chunk_id(bytes, cursor, "CMAP")) {
            chunks->cmap_offset = cursor + 8u;
            chunks->cmap_length = length;
        } else if (chunk_id(bytes, cursor, "CAMG")) {
            chunks->camg_offset = cursor + 8u;
            chunks->camg_length = length;
        } else if (chunk_id(bytes, cursor, "BODY")) {
            chunks->body_offset = cursor + 8u;
            chunks->body_length = length;
        } else if (chunk_id(bytes, cursor, "DLTA")) {
            chunks->delta_offset = cursor + 8u;
            chunks->delta_length = length;
        }
        cursor = next;
    }
    return cursor == end;
}

int fe_amiga_anim_count_frames(const unsigned char *bytes, uint32_t size, uint32_t *out_count)
{
    uint32_t cursor = 12u, count = 0u;
    uint32_t form_size;
    if (size < 12u || !chunk_id(bytes, 0u, "FORM"))
        return 0;
    form_size = read_be32(bytes, 4u);
    if (chunk_id(bytes, 8u, "ILBM")) {
        if (form_size < 4u || (uint64_t)form_size + 8u != size)
            return 0;
        *out_count = 1u;
        return 1;
    }
    if (!chunk_id(bytes, 8u, "ANIM"))
        return 0;
    if (form_size < 4u || (uint64_t)form_size + 8u != size)
        return 0;
    while (cursor < size) {
        uint32_t frame_size, next;
        if (!range_fits(cursor, 8u, size) || !chunk_id(bytes, cursor, "FORM"))
            return 0;
        frame_size = read_be32(bytes, cursor + 4u);
        if (frame_size < 4u || frame_size > UINT32_MAX - 8u - (frame_size & 1u))
            return 0;
        next = cursor + 8u + frame_size + (frame_size & 1u);
        if (next < cursor || next > size || count == FE_AMIGA_ANIM_MAX_FRAMES)
            return 0;
        ++count;
        cursor = next;
    }
    *out_count = count;
    return count != 0u && cursor == size;
}
