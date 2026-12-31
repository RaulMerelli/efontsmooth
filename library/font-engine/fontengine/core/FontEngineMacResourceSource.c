#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineMacFondKern.h"
#include "fontengine/core/FontEngineSfntMacBitmap.h"

#include <stdlib.h>
#include <string.h>

#define MAC_SOURCE_MAX_FACES 4096u

typedef struct MacColorResource {
    int32_t resource_id;
    uint32_t payload_offset;
    uint32_t payload_size;
} MacColorResource;

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int range_fits(uint64_t offset, uint64_t length, uint64_t total)
{
    return offset <= total && length <= total - offset;
}

static int compare_color_resource(const void *left, const void *right)
{
    const MacColorResource *a = (const MacColorResource *)left;
    const MacColorResource *b = (const MacColorResource *)right;
    return a->resource_id < b->resource_id ? -1 : (a->resource_id > b->resource_id ? 1 : 0);
}

static const MacColorResource *find_color_resource(const MacColorResource *resources, uint32_t count,
                                                   int32_t resource_id)
{
    uint32_t low = 0u;
    uint32_t high = count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (resources[middle].resource_id < resource_id)
            low = middle + 1u;
        else
            high = middle;
    }
    if (low < count && resources[low].resource_id == resource_id)
        return &resources[low];
    return 0;
}

static int resource_fork_candidate(const unsigned char *bytes, uint32_t byte_count)
{
    uint32_t data_offset;
    uint32_t map_offset;
    uint32_t data_length;
    uint32_t map_length;
    const unsigned char *map;
    uint32_t type_offset;
    uint32_t name_offset;
    if (bytes == 0 || byte_count < 128u)
        return 0;
    data_offset = read_be32(bytes);
    map_offset = read_be32(bytes + 4u);
    data_length = read_be32(bytes + 8u);
    map_length = read_be32(bytes + 12u);
    if (data_offset < 16u || map_offset < 16u || map_length < 30u ||
        !range_fits(data_offset, data_length, byte_count) ||
        !range_fits(map_offset, map_length, byte_count) ||
        ((uint64_t)data_offset < (uint64_t)map_offset + map_length &&
         (uint64_t)map_offset < (uint64_t)data_offset + data_length))
        return 0;
    map = bytes + map_offset;
    if (memcmp(map, bytes, 16u) != 0 && memcmp(map, "\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0", 16u) != 0)
        return 0;
    type_offset = ((uint32_t)map[24] << 8) | map[25];
    name_offset = ((uint32_t)map[26] << 8) | map[27];
    return type_offset >= 28u && name_offset >= type_offset && name_offset <= map_length;
}

static int append_faces(FontEngineCachedFace **faces, uint32_t *count, uint32_t *capacity,
                        const FontEngineCachedFace *append, uint32_t append_count)
{
    FontEngineCachedFace *grown;
    uint32_t required;
    uint32_t next_capacity;
    if (append_count > MAC_SOURCE_MAX_FACES - *count)
        return 0;
    required = *count + append_count;
    if (required > *capacity) {
        next_capacity = *capacity == 0u ? 8u : *capacity;
        while (next_capacity < required) {
            if (next_capacity > MAC_SOURCE_MAX_FACES / 2u) {
                next_capacity = MAC_SOURCE_MAX_FACES;
                break;
            }
            next_capacity *= 2u;
        }
        grown = (FontEngineCachedFace *)realloc(*faces, (size_t)next_capacity * sizeof(**faces));
        if (grown == 0)
            return -1;
        *faces = grown;
        *capacity = next_capacity;
    }
    memcpy(*faces + *count, append, (size_t)append_count * sizeof(**faces));
    *count = required;
    return 1;
}

FontEngineStatus font_engine_mac_resource_fork_source_faces(const unsigned char *bytes,
                                                                   uint32_t byte_count,
                                                                   const FontEngineReaderAbi *reader,
                                                                   uint32_t *out_count,
                                                                   FontEngineCachedFace **out_faces)
{
    FontEngineMacResourceForkView *view = 0;
    FontEngineMacResourceForkInfo fork_info;
    FontEngineCachedFace *faces = 0;
    MacColorResource *color_resources = 0;
    uint32_t face_count = 0u;
    uint32_t face_capacity = 0u;
    uint32_t color_resource_count = 0u;
    uint32_t resource_index;
    FontEngineStatus status;
    if (out_count == 0 || out_faces == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    *out_faces = 0;
    if (!resource_fork_candidate(bytes, byte_count))
        return FONT_ENGINE_UNSUPPORTED;
    if (reader == 0 || reader->mac.open_resource_fork == 0 || reader->mac.close_resource_fork == 0 ||
        reader->mac.resource_fork_info == 0 || reader->mac.resource_fork_entry == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->mac.open_resource_fork(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&fork_info, 0, sizeof(fork_info));
    fork_info.struct_size = (uint32_t)sizeof(fork_info);
    fork_info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->mac.resource_fork_info(view, &fork_info);
    if (status != FONT_ENGINE_OK)
        goto done;
    if (fork_info.resource_count != 0u) {
        color_resources = (MacColorResource *)calloc(fork_info.resource_count, sizeof(*color_resources));
        if (color_resources == 0) {
            status = FONT_ENGINE_OUT_OF_MEMORY;
            goto done;
        }
    }
    for (resource_index = 0u; resource_index < fork_info.resource_count; ++resource_index) {
        FontEngineMacResourceInfo resource;
        FontEngineCachedFace *parsed_faces = 0;
        uint32_t parsed_count = 0u;
        uint32_t subface_index;
        int append_status;
        int is_sfnt;
        int is_nfnt;
        memset(&resource, 0, sizeof(resource));
        resource.struct_size = (uint32_t)sizeof(resource);
        resource.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->mac.resource_fork_entry(view, resource_index, &resource, 0, 0u, 0, 0u);
        if (status != FONT_ENGINE_OK)
            goto done;
        if (memcmp(resource.type, "fctb", 4u) == 0) {
            if (resource.payload_size == 0u ||
                !range_fits(resource.payload_offset, resource.payload_size, byte_count)) {
                status = FONT_ENGINE_INVALID_FONT;
                goto done;
            }
            color_resources[color_resource_count].resource_id = resource.resource_id;
            color_resources[color_resource_count].payload_offset = resource.payload_offset;
            color_resources[color_resource_count].payload_size = resource.payload_size;
            ++color_resource_count;
            continue;
        }
        is_sfnt = memcmp(resource.type, "sfnt", 4u) == 0;
        is_nfnt = memcmp(resource.type, "NFNT", 4u) == 0 || memcmp(resource.type, "FONT", 4u) == 0;
        if (!is_sfnt && !is_nfnt)
            continue;
        if (!range_fits(resource.payload_offset, resource.payload_size, byte_count)) {
            status = FONT_ENGINE_INVALID_FONT;
            goto done;
        }
        if (is_sfnt) {
            status = font_engine_count_sfnt_faces(bytes + resource.payload_offset, resource.payload_size,
                                                      &parsed_count, &parsed_faces);
            if (status == FONT_ENGINE_INVALID_FONT || status == FONT_ENGINE_UNSUPPORTED) {
                parsed_faces = (FontEngineCachedFace *)calloc(1u, sizeof(*parsed_faces));
                if (parsed_faces == 0) {
                    status = FONT_ENGINE_OUT_OF_MEMORY;
                    goto done;
                }
                status = font_engine_mac_bitmap_sfnt_source_info(bytes + resource.payload_offset,
                                                                     resource.payload_size, parsed_faces);
                if (status == FONT_ENGINE_OK)
                    parsed_count = 1u;
                else {
                    free(parsed_faces);
                    parsed_faces = 0;
                }
            }
        } else {
            parsed_faces = (FontEngineCachedFace *)calloc(1u, sizeof(*parsed_faces));
            if (parsed_faces == 0) {
                status = FONT_ENGINE_OUT_OF_MEMORY;
                goto done;
            }
            status = font_engine_bitmap_source_info(bytes + resource.payload_offset,
                                                        resource.payload_size, reader, parsed_faces);
            if (status == FONT_ENGINE_OK &&
                parsed_faces[0].source_kind == FONT_ENGINE_SOURCE_MAC_NFNT) {
                /* FONT resources cannot own an fctb. */
                if (memcmp(resource.type, "FONT", 4u) == 0)
                    parsed_faces[0].info.flags &= ~FONT_ENGINE_FACE_INFO_COLOR;
                parsed_count = 1u;
            }
            else {
                free(parsed_faces);
                parsed_faces = 0;
                parsed_count = 0u;
            }
        }
        if (status != FONT_ENGINE_OK && status != FONT_ENGINE_UNSUPPORTED &&
            status != FONT_ENGINE_INVALID_FONT) {
            free(parsed_faces);
            goto done;
        }
        if (parsed_count == 0u) {
            free(parsed_faces);
            continue;
        }
        for (subface_index = 0u; subface_index < parsed_count; ++subface_index) {
            parsed_faces[subface_index].resource_payload_offset = resource.payload_offset;
            parsed_faces[subface_index].resource_payload_size = resource.payload_size;
            parsed_faces[subface_index].resource_subface_index = subface_index;
            parsed_faces[subface_index].resource_payload_kind = FONT_ENGINE_RESOURCE_PAYLOAD_SPAN;
            parsed_faces[subface_index].resource_id = resource.resource_id;
        }
        append_status = append_faces(&faces, &face_count, &face_capacity, parsed_faces, parsed_count);
        free(parsed_faces);
        if (append_status <= 0) {
            status = append_status == 0 ? FONT_ENGINE_INVALID_FONT : FONT_ENGINE_OUT_OF_MEMORY;
            goto done;
        }
    }
    if (color_resource_count != 0u) {
        uint32_t face_index;
        qsort(color_resources, color_resource_count, sizeof(*color_resources), compare_color_resource);
        for (face_index = 1u; face_index < color_resource_count; ++face_index) {
            if (color_resources[face_index - 1u].resource_id == color_resources[face_index].resource_id) {
                status = FONT_ENGINE_INVALID_FONT;
                goto done;
            }
        }
        for (face_index = 0u; face_index < face_count; ++face_index) {
            const MacColorResource *color;
            if (faces[face_index].source_kind != FONT_ENGINE_SOURCE_MAC_NFNT ||
                (faces[face_index].info.flags & FONT_ENGINE_FACE_INFO_COLOR) == 0u)
                continue;
            color = find_color_resource(color_resources, color_resource_count, faces[face_index].resource_id);
            if (color != 0) {
                faces[face_index].resource_color_offset = color->payload_offset;
                faces[face_index].resource_color_size = color->payload_size;
                faces[face_index].info.flags |= FONT_ENGINE_FACE_INFO_COLOR;
            }
        }
    }
    status = font_engine_mac_fond_associate(bytes, byte_count, reader, view, fork_info.resource_count,
                                                faces, face_count);
    if (status != FONT_ENGINE_OK)
        goto done;
    {
        FontEngineCachedFace *post_faces = 0;
        uint32_t post_count = 0u;
        int append_status;
        status = font_engine_mac_post_source_faces(bytes, byte_count, reader, &post_count, &post_faces);
        if (status == FONT_ENGINE_OK) {
            uint32_t post_index;
            for (post_index = 0u; post_index < post_count; ++post_index)
                post_faces[post_index].resource_payload_kind = FONT_ENGINE_RESOURCE_PAYLOAD_MAC_POST;
            append_status = append_faces(&faces, &face_count, &face_capacity, post_faces, post_count);
            free(post_faces);
            if (append_status <= 0) {
                status = append_status == 0 ? FONT_ENGINE_INVALID_FONT : FONT_ENGINE_OUT_OF_MEMORY;
                goto done;
            }
        } else if (status == FONT_ENGINE_OUT_OF_MEMORY) {
            goto done;
        }
    }
    status = face_count == 0u ? FONT_ENGINE_UNSUPPORTED : FONT_ENGINE_OK;
    if (status == FONT_ENGINE_OK) {
        *out_count = face_count;
        *out_faces = faces;
        faces = 0;
    }
done:
    reader->mac.close_resource_fork(view);
    free(color_resources);
    free(faces);
    return status;
}
