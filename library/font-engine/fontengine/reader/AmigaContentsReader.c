#include "fontengine/reader/AmigaContentsReader.h"

#include <stdlib.h>
#include <string.h>

#define AMIGA_CONTENTS_RECORD_SIZE 260u
#define AMIGA_CONTENTS_MAX_BYTES (4u * 1024u * 1024u)
#define AMIGA_CONTENTS_MAX_STRIKES 4096u
#define AMIGA_CONTENTS_MAX_TAGS 32u

typedef struct AmigaStrike {
    uint32_t name_offset;
    uint32_t name_length;
    uint32_t pixel_height;
    uint32_t style;
    uint32_t flags;
    uint32_t tag_count;
} AmigaStrike;

struct FontEngineAmigaContentsView {
    const unsigned char *bytes;
    uint32_t byte_count;
    uint32_t file_id;
    uint32_t strike_count;
    AmigaStrike *strikes;
};

static uint16_t read_be16(const unsigned char *bytes, uint32_t offset)
{
    return (uint16_t)(((uint16_t)bytes[offset] << 8) | bytes[offset + 1u]);
}

static uint32_t read_be32(const unsigned char *bytes, uint32_t offset)
{
    return ((uint32_t)bytes[offset] << 24) | ((uint32_t)bytes[offset + 1u] << 16) |
           ((uint32_t)bytes[offset + 2u] << 8) | bytes[offset + 3u];
}

static void destroy_view(FontEngineAmigaContentsView *view)
{
    if (view != 0) {
        free(view->strikes);
        free(view);
    }
}

FontEngineStatus font_engine_open_amiga_contents(const unsigned char *bytes, uint32_t byte_count,
                                                        FontEngineAmigaContentsView **out_view)
{
    FontEngineAmigaContentsView *view;
    uint32_t file_id, strike_count, index;
    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count < 4u || byte_count > AMIGA_CONTENTS_MAX_BYTES)
        return FONT_ENGINE_INVALID_FONT;
    file_id = read_be16(bytes, 0u);
    strike_count = read_be16(bytes, 2u);
    if ((file_id != 0x0f00u && file_id != 0x0f02u && file_id != 0x0f03u) ||
        strike_count > AMIGA_CONTENTS_MAX_STRIKES ||
        4u + (uint64_t)strike_count * AMIGA_CONTENTS_RECORD_SIZE > byte_count)
        return FONT_ENGINE_INVALID_FONT;
    view = (FontEngineAmigaContentsView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    if (strike_count != 0u) {
        view->strikes = (AmigaStrike *)calloc(strike_count, sizeof(view->strikes[0]));
        if (view->strikes == 0) {
            destroy_view(view);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
    }
    for (index = 0u; index < strike_count; ++index) {
        const uint32_t record = 4u + index * AMIGA_CONTENTS_RECORD_SIZE;
        const uint32_t tag_count = file_id == 0x0f00u ? 0u : read_be16(bytes, record + 250u);
        const uint32_t tags_offset = 256u - tag_count * 8u;
        const uint32_t name_length = file_id == 0x0f00u ? 256u : tags_offset;
        uint32_t terminator;
        AmigaStrike *strike = &view->strikes[index];
        if (tag_count > AMIGA_CONTENTS_MAX_TAGS)
            goto invalid_contents;
        for (terminator = 0u; terminator < name_length && bytes[record + terminator] != 0u; ++terminator) {
        }
        if (terminator == 0u || terminator == name_length)
            goto invalid_contents;
        if (tag_count != 0u) {
            uint32_t tag_index;
            for (tag_index = 0u; tag_index < tag_count; ++tag_index) {
                const uint32_t tag_offset = record + tags_offset + tag_index * 8u;
                const uint32_t tag_id = read_be32(bytes, tag_offset);
                const uint32_t tag_data = read_be32(bytes, tag_offset + 4u);
                if ((tag_index + 1u == tag_count && (tag_id != 0u || tag_data != tag_count)) ||
                    (tag_index + 1u != tag_count && tag_id == 0u))
                    goto invalid_contents;
            }
        }
        strike->name_offset = record;
        strike->name_length = terminator;
        strike->pixel_height = read_be16(bytes, record + 256u);
        strike->style = bytes[record + 258u];
        strike->flags = bytes[record + 259u];
        strike->tag_count = tag_count;
        if (strike->pixel_height == 0u)
            goto invalid_contents;
    }
    view->bytes = bytes;
    view->byte_count = byte_count;
    view->file_id = file_id;
    view->strike_count = strike_count;
    *out_view = view;
    return FONT_ENGINE_OK;

invalid_contents:
    destroy_view(view);
    return FONT_ENGINE_INVALID_FONT;
}

void font_engine_close_amiga_contents(FontEngineAmigaContentsView *view)
{
    destroy_view(view);
}

FontEngineStatus font_engine_amiga_contents_info(const FontEngineAmigaContentsView *view,
                                                        FontEngineAmigaContentsInfo *out_info)
{
    FontEngineAmigaContentsInfo info;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.file_id = view->file_id;
    info.strike_count = view->strike_count;
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_amiga_contents_strike(const FontEngineAmigaContentsView *view,
                                                          uint32_t index,
                                                          FontEngineAmigaStrikeInfo *out_info)
{
    const AmigaStrike *strike;
    FontEngineAmigaStrikeInfo info;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->strike_count)
        return FONT_ENGINE_NOT_FOUND;
    strike = &view->strikes[index];
    if (strike->name_length > sizeof(info.file_name) || strike->name_offset > view->byte_count ||
        strike->name_length > view->byte_count - strike->name_offset)
        return FONT_ENGINE_INVALID_FONT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.index = index;
    info.pixel_height = strike->pixel_height;
    info.style = strike->style;
    info.flags = strike->flags;
    info.tag_count = strike->tag_count;
    info.file_name_length = strike->name_length;
    memcpy(info.file_name, view->bytes + strike->name_offset, strike->name_length);
    *out_info = info;
    return FONT_ENGINE_OK;
}
