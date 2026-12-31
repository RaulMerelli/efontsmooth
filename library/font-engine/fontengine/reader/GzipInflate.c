#include "fontengine/reader/ZlibInflate.h"
#include "fontengine/reader/DeflateInflate.h"

#include <stdlib.h>
#include <string.h>

static uint32_t gzip_crc32(const unsigned char *bytes, uint32_t length)
{
    uint32_t crc, index;
    unsigned int bit;

    crc = 0xffffffffu;
    for (index = 0u; index < length; ++index) {
        crc ^= bytes[index];
        for (bit = 0u; bit < 8u; ++bit)
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
    }
    return crc ^ 0xffffffffu;
}

static uint16_t gzip_read_le16(const unsigned char *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

static uint32_t gzip_read_le32(const unsigned char *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

int fe_gzip_inflate(const unsigned char *input, uint32_t input_size, unsigned char **out_output,
                     uint32_t *out_output_size, uint32_t maximum_output_size)
{
    uint32_t position, header_start, deflate_size, member_size, trailer, expected_crc, expected_size;
    uint32_t total_size, remaining_capacity, actual_deflate_size, actual_member_size;
    unsigned char *output;
    unsigned char *member_output;
    unsigned int flags;

    if (out_output == 0 || out_output_size == 0)
        return 0;
    *out_output = 0;
    *out_output_size = 0u;
    if (input == 0 || input_size < 18u)
        return 0;
    position = 0u;
    total_size = 0u;
    output = 0;
    while (position < input_size) {
        uint32_t extra_size;
        uint32_t header_crc_position;

        header_start = position;
        if (input_size - position < 18u || input[position] != 0x1fu || input[position + 1u] != 0x8bu ||
            input[position + 2u] != 8u)
            goto fail;
        flags = input[position + 3u];
        if ((flags & 0xe0u) != 0u)
            goto fail;
        position += 10u;
        if ((flags & 4u) != 0u) {
            if (input_size - position < 2u)
                goto fail;
            extra_size = gzip_read_le16(input + position);
            position += 2u;
            if (extra_size > input_size - position)
                goto fail;
            position += extra_size;
        }
        if ((flags & 8u) != 0u) {
            while (position < input_size && input[position] != 0u)
                ++position;
            if (position == input_size)
                goto fail;
            ++position;
        }
        if ((flags & 16u) != 0u) {
            while (position < input_size && input[position] != 0u)
                ++position;
            if (position == input_size)
                goto fail;
            ++position;
        }
        header_crc_position = position;
        if ((flags & 2u) != 0u) {
            if (input_size - position < 2u ||
                (uint16_t)gzip_crc32(input + header_start, header_crc_position - header_start) !=
                    gzip_read_le16(input + position))
                goto fail;
            position += 2u;
        }
        remaining_capacity = maximum_output_size - total_size;
        if (!fe_deflate_inflate(input + position, input_size - position, 0, remaining_capacity,
                                 &deflate_size, &member_size))
            goto fail;
        if (deflate_size > input_size - position || input_size - position - deflate_size < 8u)
            goto fail;
        trailer = position + deflate_size;
        expected_crc = gzip_read_le32(input + trailer);
        expected_size = gzip_read_le32(input + trailer + 4u);
        if (expected_size != member_size)
            goto fail;
        member_output = (unsigned char *)malloc(member_size == 0u ? 1u : member_size);
        if (member_output == 0)
            goto fail;
        if (!fe_deflate_inflate(input + position, deflate_size, member_output, member_size,
                                 &actual_deflate_size, &actual_member_size) ||
            actual_deflate_size != deflate_size || actual_member_size != member_size ||
            gzip_crc32(member_output, member_size) != expected_crc) {
            free(member_output);
            goto fail;
        }
        if (member_size != 0u) {
            unsigned char *grown;
            grown = (unsigned char *)realloc(output, total_size + member_size);
            if (grown == 0) {
                free(member_output);
                goto fail;
            }
            output = grown;
            memcpy(output + total_size, member_output, member_size);
            total_size += member_size;
        }
        free(member_output);
        position = trailer + 8u;
    }
    if (output == 0) {
        output = (unsigned char *)malloc(1u);
        if (output == 0)
            goto fail;
    }
    *out_output = output;
    *out_output_size = total_size;
    return 1;

fail:
    free(output);
    return 0;
}
