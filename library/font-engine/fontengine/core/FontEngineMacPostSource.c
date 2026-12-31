#include "fontengine/core/FontEngineInternal.h"

#include <stdlib.h>
#include <string.h>

#define MAC_POST_MAX_BYTES (64u * 1024u * 1024u)

typedef struct MacPostEntry {
    int32_t resource_id;
    uint32_t payload_offset;
    uint32_t payload_size;
} MacPostEntry;

typedef struct MacPostBuffer {
    unsigned char *bytes;
    uint32_t length;
    uint32_t capacity;
} MacPostBuffer;

static int compare_post_entry(const void *left, const void *right)
{
    const MacPostEntry *a = (const MacPostEntry *)left;
    const MacPostEntry *b = (const MacPostEntry *)right;
    if (a->resource_id < b->resource_id)
        return -1;
    if (a->resource_id > b->resource_id)
        return 1;
    return 0;
}

static int append_bytes(MacPostBuffer *buffer, const unsigned char *bytes, uint32_t length)
{
    uint32_t required;
    uint32_t capacity;
    unsigned char *grown;
    if (length > MAC_POST_MAX_BYTES - buffer->length)
        return 0;
    required = buffer->length + length;
    if (required > buffer->capacity) {
        capacity = buffer->capacity == 0u ? 256u : buffer->capacity;
        while (capacity < required) {
            if (capacity > MAC_POST_MAX_BYTES / 2u) {
                capacity = MAC_POST_MAX_BYTES;
                break;
            }
            capacity *= 2u;
        }
        grown = (unsigned char *)realloc(buffer->bytes, capacity);
        if (grown == 0)
            return -1;
        buffer->bytes = grown;
        buffer->capacity = capacity;
    }
    if (length != 0u)
        memcpy(buffer->bytes + buffer->length, bytes, length);
    buffer->length = required;
    return 1;
}

static int append_pfb_segment(MacPostBuffer *buffer, unsigned char type, const unsigned char *bytes,
                              uint32_t length)
{
    unsigned char header[6];
    int result;
    header[0] = 0x80u;
    header[1] = type;
    header[2] = (unsigned char)(length & 0xffu);
    header[3] = (unsigned char)((length >> 8) & 0xffu);
    header[4] = (unsigned char)((length >> 16) & 0xffu);
    header[5] = (unsigned char)((length >> 24) & 0xffu);
    result = append_bytes(buffer, header, (uint32_t)sizeof(header));
    if (result <= 0)
        return result;
    return append_bytes(buffer, bytes, length);
}

FontEngineStatus font_engine_mac_post_resource_pfb(const unsigned char *bytes, uint32_t byte_count,
                                                          const FontEngineReaderAbi *reader,
                                                          unsigned char **out_bytes, uint32_t *out_byte_count)
{
    FontEngineMacResourceForkView *view = 0;
    FontEngineMacResourceForkInfo info;
    MacPostEntry *entries = 0;
    uint32_t entry_count = 0u;
    uint32_t resource_index;
    MacPostBuffer output;
    FontEngineStatus status;
    int ended = 0;
    if (out_bytes == 0 || out_byte_count == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_bytes = 0;
    *out_byte_count = 0u;
    memset(&output, 0, sizeof(output));
    if (bytes == 0 || reader == 0 || reader->mac.open_resource_fork == 0 ||
        reader->mac.close_resource_fork == 0 || reader->mac.resource_fork_info == 0 ||
        reader->mac.resource_fork_entry == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->mac.open_resource_fork(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->mac.resource_fork_info(view, &info);
    if (status != FONT_ENGINE_OK)
        goto done;
    if (info.resource_count != 0u) {
        entries = (MacPostEntry *)calloc(info.resource_count, sizeof(*entries));
        if (entries == 0) {
            status = FONT_ENGINE_OUT_OF_MEMORY;
            goto done;
        }
    }
    for (resource_index = 0u; resource_index < info.resource_count; ++resource_index) {
        FontEngineMacResourceInfo resource;
        memset(&resource, 0, sizeof(resource));
        resource.struct_size = (uint32_t)sizeof(resource);
        resource.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->mac.resource_fork_entry(view, resource_index, &resource, 0, 0u, 0, 0u);
        if (status != FONT_ENGINE_OK)
            goto done;
        if (memcmp(resource.type, "POST", 4u) == 0) {
            entries[entry_count].resource_id = resource.resource_id;
            entries[entry_count].payload_offset = resource.payload_offset;
            entries[entry_count].payload_size = resource.payload_size;
            ++entry_count;
        }
    }
    if (entry_count == 0u) {
        status = FONT_ENGINE_UNSUPPORTED;
        goto done;
    }
    qsort(entries, entry_count, sizeof(*entries), compare_post_entry);
    for (resource_index = 0u; resource_index < entry_count; ++resource_index) {
        const MacPostEntry *entry = &entries[resource_index];
        const unsigned char *record;
        unsigned char type;
        uint32_t segment_length;
        int append_status;
        if (entry->payload_offset > byte_count || entry->payload_size > byte_count - entry->payload_offset ||
            entry->payload_size < 2u) {
            status = FONT_ENGINE_INVALID_FONT;
            goto done;
        }
        record = bytes + entry->payload_offset;
        if (record[1] != 0u) {
            status = FONT_ENGINE_INVALID_FONT;
            goto done;
        }
        type = record[0];
        if (type == 0u)
            continue;
        if (ended) {
            status = FONT_ENGINE_INVALID_FONT;
            goto done;
        }
        segment_length = entry->payload_size - 2u;
        if (type == 1u || type == 2u) {
            append_status = append_pfb_segment(&output, type, record + 2u, segment_length);
            if (append_status <= 0) {
                status = append_status == 0 ? FONT_ENGINE_INVALID_FONT : FONT_ENGINE_OUT_OF_MEMORY;
                goto done;
            }
        } else if (type == 3u || type == 5u) {
            static const unsigned char end_marker[2] = {0x80u, 0x03u};
            if (segment_length != 0u) {
                status = FONT_ENGINE_INVALID_FONT;
                goto done;
            }
            append_status = append_bytes(&output, end_marker, (uint32_t)sizeof(end_marker));
            if (append_status <= 0) {
                status = append_status == 0 ? FONT_ENGINE_INVALID_FONT : FONT_ENGINE_OUT_OF_MEMORY;
                goto done;
            }
            ended = 1;
        } else {
            status = FONT_ENGINE_INVALID_FONT;
            goto done;
        }
    }
    if (!ended || output.length < 2u || output.bytes[0] != 0x80u || output.bytes[1] != 0x01u) {
        status = FONT_ENGINE_INVALID_FONT;
        goto done;
    }
    *out_bytes = output.bytes;
    *out_byte_count = output.length;
    output.bytes = 0;
    status = FONT_ENGINE_OK;
done:
    reader->mac.close_resource_fork(view);
    free(entries);
    free(output.bytes);
    return status;
}

FontEngineStatus font_engine_mac_post_source_faces(const unsigned char *bytes, uint32_t byte_count,
                                                          const FontEngineReaderAbi *reader,
                                                          uint32_t *out_count,
                                                          FontEngineCachedFace **out_faces)
{
    unsigned char *pfb = 0;
    uint32_t pfb_size = 0u;
    FontEngineStatus status;
    if (out_count == 0 || out_faces == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    *out_faces = 0;
    status = font_engine_mac_post_resource_pfb(bytes, byte_count, reader, &pfb, &pfb_size);
    if (status != FONT_ENGINE_OK)
        return status;
    status = font_engine_type1_source_faces(pfb, pfb_size, reader, out_count, out_faces);
    free(pfb);
    return status;
}
