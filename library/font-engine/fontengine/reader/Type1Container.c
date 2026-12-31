#include "fontengine/reader/Type1Container.h"

#include <stdlib.h>
#include <string.h>

#define TYPE1_MAX_BYTES (64u * 1024u * 1024u)

typedef struct Type1Buffer {
    unsigned char *data;
    uint32_t length;
    uint32_t capacity;
} Type1Buffer;

static uint32_t read_le32(const unsigned char *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

static int buffer_append(Type1Buffer *buffer, const unsigned char *bytes, uint32_t length)
{
    unsigned char *replacement;
    uint32_t capacity;

    if (length > TYPE1_MAX_BYTES - buffer->length)
        return 0;
    if (buffer->length + length > buffer->capacity) {
        capacity = buffer->capacity == 0u ? 256u : buffer->capacity;
        while (capacity < buffer->length + length) {
            if (capacity > TYPE1_MAX_BYTES / 2u) {
                capacity = TYPE1_MAX_BYTES;
                break;
            }
            capacity *= 2u;
        }
        replacement = (unsigned char *)realloc(buffer->data, capacity);
        if (replacement == 0)
            return 0;
        buffer->data = replacement;
        buffer->capacity = capacity;
    }
    if (length != 0u)
        memcpy(buffer->data + buffer->length, bytes, length);
    buffer->length += length;
    return 1;
}

static int is_space(unsigned char value)
{
    return value == 0u || value == 9u || value == 10u || value == 12u || value == 13u || value == 32u;
}

static int has_pfa_header(const unsigned char *bytes, uint32_t length)
{
    return (length >= 5u && memcmp(bytes, "%!PS-", 5u) == 0) ||
           (length >= 12u && memcmp(bytes, "%!FontType1-", 12u) == 0);
}

static int find_eexec(const unsigned char *bytes, uint32_t length, uint32_t *out_end)
{
    uint32_t index;

    for (index = 0u; index + 5u <= length; ++index) {
        uint32_t start;
        if (memcmp(bytes + index, "eexec", 5u) != 0)
            continue;
        start = index;
        while (start != 0u && is_space(bytes[start - 1u]))
            --start;
        if (index == start || start < 11u || memcmp(bytes + start - 11u, "currentfile", 11u) != 0)
            continue;
        if (index + 5u < length && !is_space(bytes[index + 5u]))
            continue;
        *out_end = index + 5u;
        return 1;
    }
    return 0;
}

static int hex_value(unsigned char value)
{
    if (value >= '0' && value <= '9')
        return (int)(value - '0');
    if (value >= 'a' && value <= 'f')
        return (int)(value - 'a') + 10;
    if (value >= 'A' && value <= 'F')
        return (int)(value - 'A') + 10;
    return -1;
}

static int extract_pfa(const unsigned char *bytes, uint32_t length, Type1Buffer *clear,
                       Type1Buffer *encrypted)
{
    uint32_t marker_end;
    uint32_t trailer;
    uint32_t index;
    int high_nibble;

    if (!has_pfa_header(bytes, length) || !find_eexec(bytes, length, &marker_end))
        return 0;
    trailer = marker_end;
    while (trailer + 11u <= length && memcmp(bytes + trailer, "cleartomark", 11u) != 0)
        ++trailer;
    if (trailer + 11u > length || trailer <= marker_end)
        return 0;
    if (!buffer_append(clear, bytes, marker_end))
        return 0;
    high_nibble = -1;
    for (index = marker_end; index < trailer; ++index) {
        int nibble;
        if (is_space(bytes[index]) || bytes[index] == 11u)
            continue;
        nibble = hex_value(bytes[index]);
        if (nibble < 0)
            return 0;
        if (high_nibble < 0)
            high_nibble = nibble;
        else {
            unsigned char value = (unsigned char)((high_nibble << 4) | nibble);
            if (!buffer_append(encrypted, &value, 1u))
                return 0;
            high_nibble = -1;
        }
    }
    if (high_nibble >= 0) {
        unsigned char value = (unsigned char)(high_nibble << 4);
        if (!buffer_append(encrypted, &value, 1u))
            return 0;
    }
    return encrypted->length != 0u;
}

static int extract_pfb(const unsigned char *bytes, uint32_t length, Type1Buffer *clear,
                       Type1Buffer *encrypted)
{
    uint32_t position;
    uint32_t marker_end;
    int eexec_seen;
    int trailer_seen;
    int end_seen;

    position = 0u;
    eexec_seen = 0;
    trailer_seen = 0;
    end_seen = 0;
    while (position < length) {
        unsigned char type;
        uint32_t segment_length;
        if (length - position < 2u || bytes[position] != 0x80u)
            return 0;
        type = bytes[position + 1u];
        position += 2u;
        if (type == 3u) {
            end_seen = 1;
            break;
        }
        if ((type != 1u && type != 2u) || length - position < 4u)
            return 0;
        segment_length = read_le32(bytes + position);
        position += 4u;
        if (segment_length > length - position)
            return 0;
        if (!eexec_seen) {
            if (type != 1u || !buffer_append(clear, bytes + position, segment_length))
                return 0;
            eexec_seen = find_eexec(clear->data, clear->length, &marker_end);
        } else if (type == 2u) {
            if (trailer_seen || !buffer_append(encrypted, bytes + position, segment_length))
                return 0;
        } else {
            trailer_seen = 1;
        }
        position += segment_length;
    }
    return end_seen && position == length && eexec_seen && encrypted->length != 0u &&
           has_pfa_header(clear->data, clear->length);
}

static int decrypt_eexec(const Type1Buffer *encrypted, Type1Buffer *private_text)
{
    uint32_t index;
    uint32_t state;

    if (encrypted->length < 5u)
        return 0;
    if (!buffer_append(private_text, encrypted->data, encrypted->length))
        return 0;
    state = 55665u;
    for (index = 0u; index < private_text->length; ++index) {
        unsigned char cipher = private_text->data[index];
        private_text->data[index] = (unsigned char)(cipher ^ (state >> 8));
        state = ((uint32_t)cipher + state) * 52845u + 22719u;
        state &= 0xffffu;
    }
    memmove(private_text->data, private_text->data + 4u, private_text->length - 4u);
    private_text->length -= 4u;
    return 1;
}

void fe_type1_release_program(Type1Program *program)
{
    if (program == 0)
        return;
    free(program->clear_text);
    free(program->private_text);
    memset(program, 0, sizeof(*program));
}

int fe_type1_extract_program(const unsigned char *bytes, uint32_t byte_count, Type1Program *out_program)
{
    Type1Buffer clear;
    Type1Buffer encrypted;
    Type1Buffer private_text;
    int extracted;

    if (out_program == 0)
        return 0;
    memset(out_program, 0, sizeof(*out_program));
    memset(&clear, 0, sizeof(clear));
    memset(&encrypted, 0, sizeof(encrypted));
    memset(&private_text, 0, sizeof(private_text));
    if (bytes == 0 || byte_count < 16u || byte_count > TYPE1_MAX_BYTES)
        return 0;
    if (byte_count >= 18u && bytes[0] == 1u && bytes[1] == 0u &&
        has_pfa_header(bytes + 2u, byte_count - 2u)) {
        bytes += 2u;
        byte_count -= 2u;
    }
    if (byte_count >= 8u && bytes[0] == 0x80u && bytes[1] == 1u)
        extracted = extract_pfb(bytes, byte_count, &clear, &encrypted);
    else
        extracted = extract_pfa(bytes, byte_count, &clear, &encrypted);
    if (!extracted || !decrypt_eexec(&encrypted, &private_text)) {
        free(clear.data);
        free(encrypted.data);
        free(private_text.data);
        return 0;
    }
    free(encrypted.data);
    out_program->clear_text = clear.data;
    out_program->clear_length = clear.length;
    out_program->private_text = private_text.data;
    out_program->private_length = private_text.length;
    return 1;
}
