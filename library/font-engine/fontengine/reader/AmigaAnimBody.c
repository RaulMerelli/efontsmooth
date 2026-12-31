#include "fontengine/reader/AmigaAnimBody.h"

#include <string.h>

static int unpack_byterun1(const unsigned char *source, uint32_t source_length, uint32_t *position,
                           unsigned char *output, uint32_t length)
{
    uint32_t produced = 0u;
    while (produced < length) {
        int8_t control;
        uint32_t count = 0u;
        if (*position >= source_length)
            return 0;
        control = (int8_t)source[(*position)++];
        if (control >= 0) {
            count = (uint32_t)control + 1u;
            if (count > length - produced || count > source_length - *position)
                return 0;
            if (output != 0)
                memcpy(output + produced, source + *position, count);
            else {
                uint32_t i;
                for (i = 0u; i < count; ++i)
                    if (source[*position + i] != 0u)
                        return 0;
            }
            *position += count;
        } else if (control != -128) {
            count = 1u + (uint32_t)(-control);
            if (count > length - produced || *position >= source_length)
                return 0;
            if (output != 0)
                memset(output + produced, source[(*position)++], count);
            else if (source[(*position)++] != 0u)
                return 0;
        }
        produced += count;
    }
    return 1;
}

int fe_amiga_anim_decode_body(const unsigned char *bytes, const AmigaAnimChunks *chunks,
                               uint32_t row_bytes, uint32_t height, uint32_t planes, uint32_t compressed,
                               unsigned char *planar, uint32_t planar_size, uint32_t anim7_padding)
{
    uint32_t cursor = 0u, y, plane;
    uint64_t expected = (uint64_t)row_bytes * height * planes;
    if (chunks->body_length == 0u || expected != planar_size)
        return 0;
    memset(planar, 0, planar_size);
    for (y = 0u; y < height; ++y) {
        for (plane = 0u; plane < planes; ++plane) {
            uint32_t destination = (plane * height + y) * row_bytes;
            if (compressed) {
                if (!unpack_byterun1(bytes + chunks->body_offset, chunks->body_length, &cursor,
                                     planar + destination, row_bytes))
                    return 0;
            } else {
                if (row_bytes > chunks->body_length - cursor)
                    return 0;
                memcpy(planar + destination, bytes + chunks->body_offset + cursor, row_bytes);
                cursor += row_bytes;
            }
        }
    }
    /* Some ANIM7 encoders append one zero-filled scanline per plane to
       the initial ByteRun1 BODY. The declared bitmap dimensions still apply. */
    if (anim7_padding && compressed && cursor < chunks->body_length) {
        for (plane = 0u; plane < planes; ++plane) {
            if (!unpack_byterun1(bytes + chunks->body_offset, chunks->body_length, &cursor, 0, row_bytes))
                return 0;
        }
    }
    while (cursor < chunks->body_length) {
        if (bytes[chunks->body_offset + cursor++] != 0x80u)
            return 0;
    }
    return 1;
}
