#include "fontengine/core/FontEngineMacContainer.h"

#include <stdlib.h>
#include <string.h>

#define BINHEX_LIMIT (128u * 1024u * 1024u)

static const char alphabet[] = "!\"#$%&'()*+,-012345689@ABCDEFGHIJKLMNPQRSTUVXYZ[`abcdefhijklmpqr";

static uint16_t binhex_crc(const unsigned char *p, uint32_t length)
{
    uint16_t crc = 0u;
    uint32_t i;
    unsigned int bit;
    for (i = 0u; i < length; ++i) {
        crc ^= (uint16_t)((uint16_t)p[i] << 8);
        for (bit = 0u; bit < 8u; ++bit)
            crc = (uint16_t)((crc & 0x8000u) ? ((uint32_t)crc << 1) ^ 0x1021u : (uint32_t)crc << 1);
    }
    return crc;
}

static uint32_t binhex_be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static uint16_t binhex_be16(const unsigned char *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static int binhex_append(unsigned char **data, uint32_t *length, uint32_t *capacity,
                         unsigned char value, uint32_t count)
{
    unsigned char *grown;
    uint32_t needed;
    if (count > BINHEX_LIMIT - *length)
        return 0;
    needed = *length + count;
    if (needed > *capacity) {
        uint32_t next = *capacity == 0u ? 4096u : *capacity;
        while (next < needed)
            next = next > BINHEX_LIMIT / 2u ? BINHEX_LIMIT : next * 2u;
        grown = (unsigned char *)realloc(*data, next);
        if (grown == 0)
            return -1;
        *data = grown;
        *capacity = next;
    }
    memset(*data + *length, value, count);
    *length = needed;
    return 1;
}

FontEngineStatus font_engine_mac_binhex_fork(const unsigned char *bytes, uint32_t size,
                                                   unsigned char **out_fork, uint32_t *out_size)
{
    static const char marker[] = "(This file must be converted with BinHex 4.0)";
    unsigned char *decoded = 0, *fork;
    uint32_t length = 0u, capacity = 0u, start, i, header, data_size, resource_size, resource;
    uint32_t bits = 0u, bit_count = 0u;
    int escaped = 0, found = 0, closed = 0;
    FontEngineStatus status = FONT_ENGINE_INVALID_FONT;
    if (out_fork == 0 || out_size == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_fork = 0;
    *out_size = 0u;
    if (bytes == 0 || size < sizeof(marker))
        return FONT_ENGINE_UNSUPPORTED;
    for (start = 0u; start < 4096u && start <= size - (uint32_t)sizeof(marker) + 1u; ++start) {
        if (bytes[start] == '(' && memcmp(bytes + start, marker, sizeof(marker) - 1u) == 0) {
            found = 1;
            break;
        }
    }
    if (!found)
        return FONT_ENGINE_UNSUPPORTED;
    start += (uint32_t)sizeof(marker) - 1u;
    while (start < size && (bytes[start] == ' ' || bytes[start] == '\t' ||
                             bytes[start] == '\r' || bytes[start] == '\n'))
        ++start;
    if (start == size || bytes[start++] != ':')
        return FONT_ENGINE_INVALID_FONT;
    for (i = start; i < size; ++i) {
        const char *entry;
        unsigned char value;
        int appended;
        if (bytes[i] == ':') {
            closed = 1;
            break;
        }
        if (bytes[i] == '\r' || bytes[i] == '\n' || bytes[i] == ' ' || bytes[i] == '\t')
            continue;
        if (bytes[i] == 0u)
            goto done;
        entry = strchr(alphabet, bytes[i]);
        if (entry == 0)
            goto done;
        bits = (bits << 6) | (uint32_t)(entry - alphabet);
        bit_count += 6u;
        if (bit_count < 8u)
            continue;
        bit_count -= 8u;
        value = (unsigned char)((bits >> bit_count) & 255u);
        bits &= (1u << bit_count) - 1u;
        if (escaped) {
            escaped = 0;
            if (value == 0u)
                appended = binhex_append(&decoded, &length, &capacity, 0x90u, 1u);
            else if (length != 0u)
                appended = binhex_append(&decoded, &length, &capacity, decoded[length - 1u], (uint32_t)value - 1u);
            else
                goto done;
        } else if (value == 0x90u) {
            escaped = 1;
            continue;
        } else
            appended = binhex_append(&decoded, &length, &capacity, value, 1u);
        if (appended <= 0) {
            if (appended < 0)
                status = FONT_ENGINE_OUT_OF_MEMORY;
            goto done;
        }
    }
    if (!closed || escaped || bit_count > 4u || bits != 0u || length < 22u ||
        decoded[0] == 0u || decoded[0] > 63u)
        goto done;
    header = (uint32_t)decoded[0] + 20u;
    if (header + 2u > length || decoded[decoded[0] + 1u] != 0u ||
        binhex_crc(decoded, header) != binhex_be16(decoded + header))
        goto done;
    data_size = binhex_be32(decoded + header - 8u);
    resource_size = binhex_be32(decoded + header - 4u);
    start = header + 2u;
    if (data_size > length - start || length - start - data_size < 4u ||
        binhex_crc(decoded + start, data_size) != binhex_be16(decoded + start + data_size))
        goto done;
    resource = start + data_size + 2u;
    if (resource_size != length - resource - 2u ||
        binhex_crc(decoded + resource, resource_size) != binhex_be16(decoded + resource + resource_size))
        goto done;
    if (resource_size == 0u) {
        status = FONT_ENGINE_UNSUPPORTED;
        goto done;
    }
    fork = (unsigned char *)malloc(resource_size);
    if (fork == 0) {
        status = FONT_ENGINE_OUT_OF_MEMORY;
        goto done;
    }
    memcpy(fork, decoded + resource, resource_size);
    *out_fork = fork;
    *out_size = resource_size;
    status = FONT_ENGINE_OK;
done:
    free(decoded);
    return status;
}
