#include "fontengine/reader/SfnFontReaderInternal.h"
#include "fontengine/reader/ZlibInflate.h"

#include <stdlib.h>
#include <string.h>

static uint32_t read_le32(const unsigned char *bytes, uint32_t offset)
{
    return (uint32_t)bytes[offset] | ((uint32_t)bytes[offset + 1u] << 8) |
           ((uint32_t)bytes[offset + 2u] << 16) | ((uint32_t)bytes[offset + 3u] << 24);
}

static int range_fits(uint32_t offset, uint64_t length, uint32_t limit)
{
    return (uint64_t)offset + length <= limit;
}

static FontEngineStatus collection_member(const unsigned char *bytes, uint32_t byte_count,
                                             uint32_t requested, uint32_t *out_offset, uint32_t *out_size,
                                             uint32_t *out_count)
{
    uint32_t position = 8u, count = 0u, found_offset = 0u, found_size = 0u;
    if (bytes == 0 || byte_count < 8u || byte_count > SFN_MAX_BYTES || memcmp(bytes, "SFNC", 4u) != 0 ||
        read_le32(bytes, 4u) != byte_count)
        return FONT_ENGINE_INVALID_FONT;
    while (position < byte_count) {
        uint32_t size;
        if (count >= SFN_MAX_FONTS || !range_fits(position, 8u, byte_count) ||
            memcmp(bytes + position, "SFN2", 4u) != 0)
            return FONT_ENGINE_INVALID_FONT;
        size = read_le32(bytes, position + 4u);
        if (size < 36u || !range_fits(position, size, byte_count))
            return FONT_ENGINE_INVALID_FONT;
        if (count == requested) {
            found_offset = position;
            found_size = size;
        }
        ++count;
        position += size;
    }
    if (position != byte_count || count == 0u)
        return FONT_ENGINE_INVALID_FONT;
    if (out_offset != 0)
        *out_offset = found_offset;
    if (out_size != 0)
        *out_size = found_size;
    if (out_count != 0)
        *out_count = count;
    return requested >= count ? FONT_ENGINE_NOT_FOUND : FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfn_collection_count(const unsigned char *bytes, uint32_t byte_count,
                                                         uint32_t *out_count)
{
    FontEngineStatus status;
    uint32_t count, position, index;
    if (out_count == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (bytes != 0 && byte_count >= 2u && bytes[0] == 0x1fu && bytes[1] == 0x8bu) {
        unsigned char *inflated = 0;
        uint32_t inflated_size = 0u;
        if (byte_count > SFN_MAX_BYTES ||
            !fe_gzip_inflate(bytes, byte_count, &inflated, &inflated_size, SFN_MAX_BYTES))
            return FONT_ENGINE_INVALID_FONT;
        status = font_engine_sfn_collection_count(inflated, inflated_size, out_count);
        free(inflated);
        return status;
    }
    if (bytes != 0 && byte_count >= 4u && memcmp(bytes, "SFN2", 4u) == 0) {
        FontEngineSfnView *view = 0;
        status = fe_sfn_parse_font(bytes, byte_count, &view);
        fe_sfn_destroy_view(view);
        if (status == FONT_ENGINE_OK)
            *out_count = 1u;
        return status;
    }
    status = collection_member(bytes, byte_count, 0u, 0, 0, &count);
    if (status != FONT_ENGINE_OK)
        return status;
    position = 8u;
    for (index = 0u; index < count; ++index) {
        FontEngineSfnView *view = 0;
        uint32_t size = read_le32(bytes, position + 4u);
        status = fe_sfn_parse_font(bytes + position, size, &view);
        fe_sfn_destroy_view(view);
        if (status != FONT_ENGINE_OK)
            return status;
        position += size;
    }
    *out_count = count;
    return status;
}

FontEngineStatus font_engine_open_sfn(const unsigned char *bytes, uint32_t byte_count,
                                             uint32_t face_index, FontEngineSfnView **out_view)
{
    uint32_t offset, size;
    FontEngineStatus status;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes != 0 && byte_count >= 2u && bytes[0] == 0x1fu && bytes[1] == 0x8bu) {
        unsigned char *inflated = 0;
        uint32_t inflated_size = 0u;
        if (byte_count > SFN_MAX_BYTES ||
            !fe_gzip_inflate(bytes, byte_count, &inflated, &inflated_size, SFN_MAX_BYTES))
            return FONT_ENGINE_INVALID_FONT;
        status = font_engine_open_sfn(inflated, inflated_size, face_index, out_view);
        if (status != FONT_ENGINE_OK) {
            free(inflated);
            return status;
        }
        (*out_view)->owned_bytes = inflated;
        return FONT_ENGINE_OK;
    }
    if (bytes == 0 || byte_count < 4u)
        return FONT_ENGINE_INVALID_FONT;
    if (memcmp(bytes, "SFN2", 4u) == 0) {
        if (face_index != 0u)
            return FONT_ENGINE_NOT_FOUND;
        return fe_sfn_parse_font(bytes, byte_count, out_view);
    }
    {
        uint32_t count;
        status = font_engine_sfn_collection_count(bytes, byte_count, &count);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    status = collection_member(bytes, byte_count, face_index, &offset, &size, 0);
    if (status != FONT_ENGINE_OK)
        return status;
    return fe_sfn_parse_font(bytes + offset, size, out_view);
}

void font_engine_close_sfn(FontEngineSfnView *view)
{
    fe_sfn_destroy_view(view);
}
