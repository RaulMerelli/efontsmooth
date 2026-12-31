#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineMacFondKern.h"
#include "fontengine/core/FontEngineMacContainer.h"

#include <stdlib.h>
#include <string.h>

FontEngineStatus font_engine_resolve_cached_resource_payload(FontEngineFont *font,
                                                                    const FontEngineCachedFace *cached)
{
    unsigned char *payload;
    unsigned char *color_payload = 0;
    if (font == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (cached == 0 || cached->resource_payload_kind == 0u)
        return FONT_ENGINE_OK;
    if (cached->resource_container_kind == FONT_ENGINE_RESOURCE_CONTAINER_BINHEX) {
        unsigned char *fork = 0;
        uint32_t fork_size = 0u;
        FontEngineStatus status =
            font_engine_mac_binhex_fork(font->source_bytes, font->source_byte_count, &fork, &fork_size);
        if (status != FONT_ENGINE_OK)
            return status;
        font_engine_core_release_font_source_bytes(font);
        font->source_bytes = fork;
        font->source_byte_count = fork_size;
    }
    if (cached->resource_payload_kind == FONT_ENGINE_RESOURCE_PAYLOAD_MAC_POST) {
        const FontEngineReaderAbi *reader =
            font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
        uint32_t payload_size = 0u;
        uint32_t offset = cached->resource_payload_offset;
        uint32_t size = cached->resource_payload_size;
        FontEngineStatus status;
        if (size == 0u) {
            offset = 0u;
            size = font->source_byte_count;
        }
        if (offset > font->source_byte_count || size > font->source_byte_count - offset)
            return FONT_ENGINE_INVALID_FONT;
        status = font_engine_mac_post_resource_pfb(font->source_bytes + offset, size, reader, &payload,
                                                       &payload_size);
        if (status != FONT_ENGINE_OK)
            return status;
        font_engine_core_release_font_source_bytes(font);
        font->source_bytes = payload;
        font->source_byte_count = payload_size;
        font->face_index = 0u;
        return FONT_ENGINE_OK;
    }
    if (cached->resource_payload_kind != FONT_ENGINE_RESOURCE_PAYLOAD_SPAN)
        return FONT_ENGINE_UNSUPPORTED;
    if (cached->resource_payload_size == 0u || cached->resource_payload_offset > font->source_byte_count ||
        cached->resource_payload_size > font->source_byte_count - cached->resource_payload_offset)
        return FONT_ENGINE_INVALID_FONT;
    if (cached->resource_color_size != 0u) {
        if (cached->resource_color_offset > font->source_byte_count ||
            cached->resource_color_size > font->source_byte_count - cached->resource_color_offset)
            return FONT_ENGINE_INVALID_FONT;
        color_payload = (unsigned char *)malloc(cached->resource_color_size);
        if (color_payload == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        memcpy(color_payload, font->source_bytes + cached->resource_color_offset,
               cached->resource_color_size);
    }
    payload = (unsigned char *)malloc(cached->resource_payload_size);
    if (payload == 0) {
        free(color_payload);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    memcpy(payload, font->source_bytes + cached->resource_payload_offset, cached->resource_payload_size);
    if (cached->resource_fond_size != 0u) {
        FontEngineStatus status = font_engine_load_mac_fond_kern(font, cached);
        if (status != FONT_ENGINE_OK) {
            free(payload);
            free(color_payload);
            return status;
        }
    }
    font_engine_core_release_font_source_bytes(font);
    font->source_bytes = payload;
    font->source_byte_count = cached->resource_payload_size;
    font->face_index = cached->resource_subface_index;
    font->mac_nfnt_color_table_bytes = color_payload;
    font->mac_nfnt_color_table_byte_count = cached->resource_color_size;
    font->mac_nfnt_script = cached->resource_fond_size != 0u && cached->resource_fond_family_id >= 16384u
                                ? (int)((cached->resource_fond_family_id - 16384u) / 512u + 1u)
                                : 0;
    font->mac_nfnt_symbol = cached->resource_fond_symbol;
    return FONT_ENGINE_OK;
}
