#include "fontengine/core/FontEngineWindowsFonSource.h"

#include <stdlib.h>
#include <string.h>

#define WINDOWS_FON_MAX_FACES 4096u

static uint32_t read_le32(const unsigned char *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

static int is_ne_container(const unsigned char *bytes, uint32_t byte_count)
{
    uint32_t ne_offset;
    if (bytes == 0 || byte_count < 2u)
        return 0;
    if (bytes[0] == 'N' && bytes[1] == 'E')
        return 1;
    if (bytes[0] != 'M' || bytes[1] != 'Z' || byte_count < 0x40u)
        return 0;
    ne_offset = read_le32(bytes + 0x3cu);
    return ne_offset <= byte_count && byte_count - ne_offset >= 2u && bytes[ne_offset] == 'N' &&
           bytes[ne_offset + 1u] == 'E';
}

FontEngineStatus font_engine_windows_fon_source_faces(
    const unsigned char *bytes, uint32_t byte_count, const FontEngineReaderAbi *reader,
    uint32_t *out_count, FontEngineCachedFace **out_faces)
{
    FontEngineWindowsFonView *view = 0;
    FontEngineWindowsFonInfo fon_info;
    FontEngineCachedFace *faces = 0;
    uint32_t face_count = 0u;
    uint32_t resource_index;
    FontEngineStatus status;

    if (out_count == 0 || out_faces == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    *out_faces = 0;
    if (!is_ne_container(bytes, byte_count))
        return FONT_ENGINE_UNSUPPORTED;
    if (reader == 0 || reader->windows_fon.open == 0 || reader->windows_fon.close == 0 ||
        reader->windows_fon.info == 0 || reader->windows_fon.font_resource == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->windows_fon.open(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&fon_info, 0, sizeof(fon_info));
    fon_info.struct_size = (uint32_t)sizeof(fon_info);
    fon_info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->windows_fon.info(view, &fon_info);
    if (status != FONT_ENGINE_OK || fon_info.font_resource_count == 0u ||
        fon_info.font_resource_count > WINDOWS_FON_MAX_FACES) {
        if (status == FONT_ENGINE_OK)
            status = FONT_ENGINE_INVALID_FONT;
        goto done;
    }
    faces = (FontEngineCachedFace *)calloc(fon_info.font_resource_count, sizeof(*faces));
    if (faces == 0) {
        status = FONT_ENGINE_OUT_OF_MEMORY;
        goto done;
    }
    for (resource_index = 0u; resource_index < fon_info.font_resource_count; ++resource_index) {
        FontEngineWindowsFonResourceInfo resource;
        FontEngineStatus resource_status;
        FontEngineCachedFace face;
        memset(&resource, 0, sizeof(resource));
        resource.struct_size = (uint32_t)sizeof(resource);
        resource.version = FONT_ENGINE_READER_ABI_VERSION;
        resource_status = reader->windows_fon.font_resource(view, resource_index, &resource);
        if (resource_status != FONT_ENGINE_OK) {
            status = resource_status;
            goto done;
        }
        if (resource.payload_offset > byte_count || resource.payload_size == 0u ||
            resource.payload_size > byte_count - resource.payload_offset) {
            status = FONT_ENGINE_INVALID_FONT;
            goto done;
        }
        memset(&face, 0, sizeof(face));
        resource_status = font_engine_bitmap_source_info(bytes + resource.payload_offset,
                                                             resource.payload_size, reader, &face);
        if (resource_status == FONT_ENGINE_OUT_OF_MEMORY) {
            status = resource_status;
            goto done;
        }
        if (resource_status != FONT_ENGINE_OK ||
            face.source_kind != FONT_ENGINE_SOURCE_WINDOWS_FNT)
            continue;
        face.resource_payload_offset = resource.payload_offset;
        face.resource_payload_size = resource.payload_size;
        face.resource_subface_index = 0u;
        face.resource_payload_kind = FONT_ENGINE_RESOURCE_PAYLOAD_SPAN;
        faces[face_count++] = face;
    }
    if (face_count == 0u) {
        status = FONT_ENGINE_INVALID_FONT;
        goto done;
    }
    *out_count = face_count;
    *out_faces = faces;
    faces = 0;
    status = FONT_ENGINE_OK;

done:
    reader->windows_fon.close(view);
    free(faces);
    return status;
}
