#include "fontengine/core/FontEngineMacContainer.h"

#include <string.h>
#include <stdlib.h>

static uint16_t mac_be16(const unsigned char *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t mac_be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static uint16_t mac_binary_crc(const unsigned char *p)
{
    uint16_t crc = 0u;
    unsigned int i, bit;
    for (i = 0u; i < 124u; ++i) {
        crc ^= (uint16_t)((uint16_t)p[i] << 8);
        for (bit = 0u; bit < 8u; ++bit)
            crc = (uint16_t)((crc & 0x8000u) ? ((uint32_t)crc << 1) ^ 0x1021u : (uint32_t)crc << 1);
    }
    return crc;
}

static FontEngineStatus apple_file_fork(const unsigned char *bytes, uint32_t size, uint32_t *offset,
                                           uint32_t *length)
{
    uint32_t magic = mac_be32(bytes);
    uint32_t version, count, i;
    uint64_t header;
    int found = 0;
    if (magic != 0x00051600u && magic != 0x00051607u)
        return FONT_ENGINE_UNSUPPORTED;
    if (size < 26u)
        return FONT_ENGINE_INVALID_FONT;
    version = mac_be32(bytes + 4u);
    if (version != 0x00010000u && version != 0x00020000u)
        return FONT_ENGINE_UNSUPPORTED;
    count = mac_be16(bytes + 24u);
    header = 26u + (uint64_t)count * 12u;
    if (header > size)
        return FONT_ENGINE_INVALID_FONT;
    for (i = 0u; i < count; ++i) {
        const unsigned char *entry = bytes + 26u + i * 12u;
        uint32_t id = mac_be32(entry);
        uint32_t start = mac_be32(entry + 4u);
        uint32_t size_bytes = mac_be32(entry + 8u);
        if (id == 0u || (magic == 0x00051607u && id == 1u) || start < header || start > size ||
            size_bytes > size - start)
            return FONT_ENGINE_INVALID_FONT;
        if (id == 2u) {
            if (found)
                return FONT_ENGINE_INVALID_FONT;
            *offset = start;
            *length = size_bytes;
            found = 1;
        }
    }
    return found && *length != 0u ? FONT_ENGINE_OK : FONT_ENGINE_UNSUPPORTED;
}

static FontEngineStatus mac_binary_fork(const unsigned char *bytes, uint32_t size, uint32_t *offset,
                                           uint32_t *length)
{
    uint32_t data_length, resource_length, secondary = 0u;
    uint64_t start;
    int versioned, signature;
    unsigned int i;
    if (size < 128u || bytes[0] != 0u || bytes[1] == 0u || bytes[1] > 63u || bytes[74] != 0u ||
        bytes[82] != 0u)
        return FONT_ENGINE_UNSUPPORTED;
    signature = memcmp(bytes + 102u, "mBIN", 4u) == 0;
    versioned = bytes[122] >= 129u && bytes[122] <= 130u && bytes[123] >= 129u && bytes[123] <= 130u;
    if (signature || versioned) {
        if (!versioned || (signature != (bytes[122] == 130u)) ||
            mac_binary_crc(bytes) != mac_be16(bytes + 124u))
            return FONT_ENGINE_INVALID_FONT;
        secondary = mac_be16(bytes + 120u);
    } else {
        /* MacBinary I has no signature or CRC. Require its reserved header bytes. */
        for (i = 101u; i < 126u; ++i)
            if (bytes[i] != 0u)
                return FONT_ENGINE_UNSUPPORTED;
    }
    data_length = mac_be32(bytes + 83u);
    resource_length = mac_be32(bytes + 87u);
    if (resource_length == 0u)
        return FONT_ENGINE_UNSUPPORTED;
    start = 128u + (((uint64_t)secondary + 127u) & ~(uint64_t)127u) +
            (((uint64_t)data_length + 127u) & ~(uint64_t)127u);
    if (start > size || resource_length > (uint64_t)size - start)
        return FONT_ENGINE_INVALID_FONT;
    *offset = (uint32_t)start;
    *length = resource_length;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_mac_container_source_faces(const unsigned char *bytes,
                                                               uint32_t byte_count,
                                                               const FontEngineReaderAbi *reader,
                                                               uint32_t *out_count,
                                                               FontEngineCachedFace **out_faces)
{
    uint32_t offset = 0u, length = 0u, i;
    unsigned char *decoded = 0;
    FontEngineStatus status;
    if (out_count == 0 || out_faces == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    *out_faces = 0;
    if (bytes == 0 || byte_count < 4u)
        return FONT_ENGINE_UNSUPPORTED;
    status = font_engine_mac_binhex_fork(bytes, byte_count, &decoded, &length);
    if (status == FONT_ENGINE_OK) {
        status =
            font_engine_mac_resource_fork_source_faces(decoded, length, reader, out_count, out_faces);
        free(decoded);
        if (status == FONT_ENGINE_OK)
            for (i = 0u; i < *out_count; ++i)
                (*out_faces)[i].resource_container_kind = FONT_ENGINE_RESOURCE_CONTAINER_BINHEX;
        return status;
    }
    if (status != FONT_ENGINE_UNSUPPORTED)
        return status;
    length = 0u;
    status = apple_file_fork(bytes, byte_count, &offset, &length);
    if (status == FONT_ENGINE_UNSUPPORTED && mac_be32(bytes) != 0x00051600u &&
        mac_be32(bytes) != 0x00051607u)
        status = mac_binary_fork(bytes, byte_count, &offset, &length);
    if (status == FONT_ENGINE_UNSUPPORTED && offset == 0u)
        return font_engine_mac_resource_fork_source_faces(bytes, byte_count, reader, out_count,
                                                              out_faces);
    if (status != FONT_ENGINE_OK)
        return status;
    status =
        font_engine_mac_resource_fork_source_faces(bytes + offset, length, reader, out_count, out_faces);
    if (status != FONT_ENGINE_OK)
        return status;
    for (i = 0u; i < *out_count; ++i) {
        FontEngineCachedFace *face = &(*out_faces)[i];
        if (face->resource_payload_kind == FONT_ENGINE_RESOURCE_PAYLOAD_MAC_POST) {
            face->resource_payload_offset = offset;
            face->resource_payload_size = length;
        } else {
            face->resource_payload_offset += offset;
            if (face->resource_color_size != 0u)
                face->resource_color_offset += offset;
            if (face->resource_fond_size != 0u)
                face->resource_fond_offset += offset;
        }
    }
    return FONT_ENGINE_OK;
}
