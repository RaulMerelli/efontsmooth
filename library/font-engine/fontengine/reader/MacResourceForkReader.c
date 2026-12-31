#include "fontengine/reader/MacResourceForkReader.h"

#include <stdlib.h>
#include <string.h>

#define MAC_RESOURCE_FORK_MIN_BYTES 128u
#define MAC_RESOURCE_FORK_MAX_BYTES (128u * 1024u * 1024u)
#define MAC_RESOURCE_FORK_MAX_TYPES 4096u
#define MAC_RESOURCE_FORK_MAX_ENTRIES 65536u

typedef struct MacResourceEntry {
    unsigned char type[4];
    int32_t resource_id;
    uint32_t payload_offset;
    uint32_t payload_size;
    uint32_t name_offset;
    uint32_t name_size;
} MacResourceEntry;

struct FontEngineMacResourceForkView {
    const unsigned char *bytes;
    uint32_t byte_count;
    uint32_t resource_count;
    MacResourceEntry *entries;
};

static uint16_t read_be16(const unsigned char *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t read_be24(const unsigned char *p)
{
    return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
}

static uint32_t read_be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static int range_fits(uint64_t offset, uint64_t length, uint64_t total)
{
    return offset <= total && length <= total - offset;
}

static FontEngineStatus parse_fork(const unsigned char *bytes, uint32_t byte_count,
                                      FontEngineMacResourceForkView *view)
{
    const uint32_t data_offset = read_be32(bytes);
    const uint32_t map_offset = read_be32(bytes + 4u);
    const uint32_t data_length = read_be32(bytes + 8u);
    const uint32_t map_length = read_be32(bytes + 12u);
    const unsigned char *map;
    uint32_t type_offset;
    uint32_t name_offset;
    uint32_t type_count;
    uint64_t references_start;
    uint64_t total_entries = 0u;
    uint32_t type_index;
    uint32_t output_index = 0u;

    if (byte_count < MAC_RESOURCE_FORK_MIN_BYTES || byte_count > MAC_RESOURCE_FORK_MAX_BYTES ||
        data_offset < 16u || map_offset < 16u || map_length < 30u ||
        !range_fits(data_offset, data_length, byte_count) ||
        !range_fits(map_offset, map_length, byte_count) ||
        ((uint64_t)data_offset < (uint64_t)map_offset + map_length &&
         (uint64_t)map_offset < (uint64_t)data_offset + data_length))
        return FONT_ENGINE_INVALID_FONT;
    map = bytes + map_offset;
    if ((memcmp(map, bytes, 16u) != 0 && memcmp(map, "\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0", 16u) != 0))
        return FONT_ENGINE_INVALID_FONT;
    type_offset = read_be16(map + 24u);
    name_offset = read_be16(map + 26u);
    if (type_offset < 28u || name_offset < type_offset || name_offset > map_length ||
        !range_fits(type_offset, 2u, map_length))
        return FONT_ENGINE_INVALID_FONT;
    if (read_be16(map + type_offset) == 0xffffu)
        return FONT_ENGINE_INVALID_FONT;
    type_count = (uint32_t)read_be16(map + type_offset) + 1u;
    references_start = (uint64_t)type_offset + 2u + (uint64_t)type_count * 8u;
    if (type_count > MAC_RESOURCE_FORK_MAX_TYPES || references_start > name_offset)
        return FONT_ENGINE_INVALID_FONT;

    for (type_index = 0u; type_index < type_count; ++type_index) {
        const unsigned char *entry = map + type_offset + 2u + type_index * 8u;
        const uint16_t count_minus_one = read_be16(entry + 4u);
        const uint32_t count = (uint32_t)count_minus_one + 1u;
        const uint32_t reference_offset = read_be16(entry + 6u);
        const uint64_t reference_end = (uint64_t)reference_offset + (uint64_t)count * 12u;
        if (count_minus_one == 0xffffu || reference_offset < 2u + type_count * 8u ||
            reference_end > (uint64_t)name_offset - type_offset)
            return FONT_ENGINE_INVALID_FONT;
        total_entries += count;
        if (total_entries > MAC_RESOURCE_FORK_MAX_ENTRIES)
            return FONT_ENGINE_INVALID_FONT;
    }
    view->entries = (MacResourceEntry *)calloc((size_t)total_entries, sizeof(*view->entries));
    if (view->entries == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->resource_count = (uint32_t)total_entries;
    for (type_index = 0u; type_index < type_count; ++type_index) {
        const unsigned char *type_entry = map + type_offset + 2u + type_index * 8u;
        const uint16_t count = (uint16_t)(read_be16(type_entry + 4u) + 1u);
        const uint32_t reference_offset = read_be16(type_entry + 6u);
        const unsigned char *references = map + type_offset + reference_offset;
        uint32_t item_index;
        for (item_index = 0u; item_index < count; ++item_index) {
            const unsigned char *reference = references + item_index * 12u;
            const uint16_t raw_id = read_be16(reference);
            const uint16_t raw_name_offset = read_be16(reference + 2u);
            const uint32_t resource_offset = read_be24(reference + 5u);
            const uint64_t record_offset = (uint64_t)data_offset + resource_offset;
            uint32_t payload_size;
            MacResourceEntry *resource = &view->entries[output_index];
            if (!range_fits(resource_offset, 4u, data_length))
                return FONT_ENGINE_INVALID_FONT;
            payload_size = read_be32(bytes + record_offset);
            if (!range_fits((uint64_t)resource_offset + 4u, payload_size, data_length))
                return FONT_ENGINE_INVALID_FONT;
            memcpy(resource->type, type_entry, 4u);
            resource->resource_id = raw_id >= 0x8000u ? (int32_t)raw_id - 65536 : raw_id;
            resource->payload_offset = (uint32_t)(record_offset + 4u);
            resource->payload_size = payload_size;
            resource->name_offset = 0xffffffffu;
            if (raw_name_offset != 0xffffu) {
                const uint64_t name_record = (uint64_t)name_offset + raw_name_offset;
                uint32_t name_size;
                if (!range_fits(name_record, 1u, map_length))
                    return FONT_ENGINE_INVALID_FONT;
                name_size = map[name_record];
                if (!range_fits(name_record + 1u, name_size, map_length))
                    return FONT_ENGINE_INVALID_FONT;
                resource->name_offset = map_offset + (uint32_t)name_record + 1u;
                resource->name_size = name_size;
            }
            ++output_index;
        }
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_open_mac_resource_fork(const unsigned char *bytes, uint32_t byte_count,
                                                           FontEngineMacResourceForkView **out_view)
{
    FontEngineMacResourceForkView *view;
    FontEngineStatus status;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count < 16u)
        return FONT_ENGINE_INVALID_FONT;
    view = (FontEngineMacResourceForkView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->bytes = bytes;
    view->byte_count = byte_count;
    status = parse_fork(bytes, byte_count, view);
    if (status != FONT_ENGINE_OK) {
        free(view->entries);
        free(view);
        return status;
    }
    *out_view = view;
    return FONT_ENGINE_OK;
}

void font_engine_close_mac_resource_fork(FontEngineMacResourceForkView *view)
{
    if (view != 0) {
        free(view->entries);
        free(view);
    }
}

FontEngineStatus font_engine_mac_resource_fork_info(const FontEngineMacResourceForkView *view,
                                                           FontEngineMacResourceForkInfo *out_info)
{
    FontEngineMacResourceForkInfo info;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.resource_count = view->resource_count;
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_mac_resource_fork_entry(const FontEngineMacResourceForkView *view,
                                                            uint32_t index,
                                                            FontEngineMacResourceInfo *out_info,
                                                            unsigned char *name, uint32_t name_capacity,
                                                            unsigned char *payload, uint32_t payload_capacity)
{
    FontEngineMacResourceInfo info;
    const MacResourceEntry *entry;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->resource_count)
        return FONT_ENGINE_NOT_FOUND;
    entry = &view->entries[index];
    if ((name != 0 && name_capacity < entry->name_size) ||
        (payload != 0 && payload_capacity < entry->payload_size))
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    memcpy(info.type, entry->type, sizeof(info.type));
    info.resource_id = entry->resource_id;
    info.payload_size = entry->payload_size;
    info.payload_offset = entry->payload_offset;
    info.name_size = entry->name_size;
    *out_info = info;
    if (name != 0 && entry->name_size != 0u)
        memcpy(name, view->bytes + entry->name_offset, entry->name_size);
    if (payload != 0 && entry->payload_size != 0u)
        memcpy(payload, view->bytes + entry->payload_offset, entry->payload_size);
    return FONT_ENGINE_OK;
}
