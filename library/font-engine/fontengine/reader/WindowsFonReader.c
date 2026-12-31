#include "fontengine/reader/WindowsFonReader.h"

#include <stdlib.h>
#include <string.h>

#define WINDOWS_FON_MAX_BYTES (64u * 1024u * 1024u)
#define WINDOWS_FON_MAX_RESOURCES 4096u
#define WINDOWS_FON_DIR_ENTRY_HEADER_BYTES 113u
#define WINDOWS_FON_DIR_ENTRY_BYTES (2u + WINDOWS_FON_DIR_ENTRY_HEADER_BYTES)

typedef struct WindowsFonResource {
    uint32_t resource_id;
    uint32_t offset;
    uint32_t size;
} WindowsFonResource;

struct FontEngineWindowsFonView {
    const unsigned char *bytes;
    uint32_t byte_count;
    WindowsFonResource *resources;
    uint32_t resource_count;
    uint32_t resource_capacity;
    uint32_t directory_offset;
    uint32_t directory_size;
    uint32_t directory_count;
};

static uint16_t read_le16(const unsigned char *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

static uint32_t read_le32(const unsigned char *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

static int range_fits(uint64_t offset, uint64_t size, uint64_t total)
{
    return offset <= total && size <= total - offset;
}

static int is_resource_type_name(const unsigned char *bytes, uint32_t table_offset,
                                 uint32_t table_end, uint16_t type_id,
                                 const unsigned char *expected, uint32_t expected_length)
{
    uint32_t offset = table_offset + (uint32_t)(type_id & 0x7fffu);
    uint32_t length;
    uint32_t index;

    if ((type_id & 0x8000u) != 0u || offset >= table_end)
        return 0;
    length = bytes[offset++];
    if (length != expected_length || !range_fits(offset, length, table_end))
        return 0;
    for (index = 0u; index < length; ++index) {
        unsigned char value = bytes[offset + index];
        if (value >= 'a' && value <= 'z')
            value = (unsigned char)(value - 'a' + 'A');
        if (value != expected[index])
            return 0;
    }
    return 1;
}

static int is_font_type_name(const unsigned char *bytes, uint32_t table_offset,
                             uint32_t table_end, uint16_t type_id)
{
    static const unsigned char rt_font_name[] = {'R', 'T', '_', 'F', 'O', 'N', 'T'};
    static const unsigned char font_name[] = {'F', 'O', 'N', 'T'};
    return is_resource_type_name(bytes, table_offset, table_end, type_id,
                                 rt_font_name, sizeof(rt_font_name)) ||
           is_resource_type_name(bytes, table_offset, table_end, type_id,
                                 font_name, sizeof(font_name));
}

static int is_font_directory_type_name(const unsigned char *bytes, uint32_t table_offset,
                                       uint32_t table_end, uint16_t type_id)
{
    static const unsigned char rt_font_dir_name[] =
        {'R', 'T', '_', 'F', 'O', 'N', 'T', 'D', 'I', 'R'};
    static const unsigned char font_dir_name[] = {'F', 'O', 'N', 'T', 'D', 'I', 'R'};
    return is_resource_type_name(bytes, table_offset, table_end, type_id,
                                 rt_font_dir_name, sizeof(rt_font_dir_name)) ||
           is_resource_type_name(bytes, table_offset, table_end, type_id,
                                 font_dir_name, sizeof(font_dir_name));
}

static const WindowsFonResource *find_font_resource(
    const FontEngineWindowsFonView *view, uint32_t resource_id)
{
    uint32_t index;
    for (index = 0u; index < view->resource_count; ++index) {
        if (view->resources[index].resource_id == resource_id)
            return &view->resources[index];
    }
    return 0;
}

static int skip_directory_string(const unsigned char *directory, uint32_t directory_size,
                                 uint32_t *position)
{
    if (*position >= directory_size)
        return 0;
    while (*position < directory_size && directory[*position] != 0u)
        ++*position;
    if (*position >= directory_size)
        return 0;
    ++*position;
    return 1;
}

static int font_directory_metrics_match(const unsigned char *directory_header,
                                        const unsigned char *font_header)
{
    return memcmp(directory_header, font_header, 6u) == 0 &&
           /* Localized FON files can retain the original FONTDIR charset.
              Decode with the FONT resource's charset; its validated metrics
              and glyph data remain authoritative. Other metrics must agree. */
           memcmp(directory_header + 66u, font_header + 66u, 19u) == 0 &&
           memcmp(directory_header + 86u, font_header + 86u, 11u) == 0 &&
           memcmp(directory_header + 99u, font_header + 99u, 2u) == 0;
}

static int validate_font_directory(const FontEngineWindowsFonView *view)
{
    const unsigned char *directory = view->bytes + view->directory_offset;
    uint32_t directory_size = view->directory_size;
    uint32_t position = 2u;
    uint32_t font_count;
    uint32_t index;
    uint32_t seen_count = 0u;
    uint32_t *seen;

    if (view->directory_count != 1u || directory_size < 2u)
        return 0;
    font_count = read_le16(directory);
    if (font_count != view->resource_count || font_count == 0u)
        return 0;
    seen = (uint32_t *)calloc(font_count, sizeof(*seen));
    if (seen == 0)
        return -1;
    for (index = 0u; index < font_count; ++index) {
        const WindowsFonResource *font_resource;
        const unsigned char *font;
        uint32_t resource_id;
        uint32_t ordinal_index;
        if (!range_fits(position, WINDOWS_FON_DIR_ENTRY_BYTES, directory_size)) {
            free(seen);
            return 0;
        }
        resource_id = read_le16(directory + position);
        position += 2u;
        font_resource = find_font_resource(view, resource_id);
        if (font_resource == 0 || font_resource->size < WINDOWS_FON_DIR_ENTRY_HEADER_BYTES) {
            free(seen);
            return 0;
        }
        for (ordinal_index = 0u; ordinal_index < seen_count; ++ordinal_index) {
            if (seen[ordinal_index] == resource_id) {
                free(seen);
                return 0;
            }
        }
        seen[seen_count++] = resource_id;
        font = view->bytes + font_resource->offset;
        if (!font_directory_metrics_match(directory + position, font)) {
            free(seen);
            return 0;
        }
        position += WINDOWS_FON_DIR_ENTRY_HEADER_BYTES;
        if (!skip_directory_string(directory, directory_size, &position) ||
            !skip_directory_string(directory, directory_size, &position)) {
            free(seen);
            return 0;
        }
    }
    free(seen);
    return 1;
}

static FontEngineStatus append_font_resource(FontEngineWindowsFonView *view,
                                                uint16_t align_shift, uint16_t offset_units,
                                                uint16_t size_units, uint16_t resource_name)
{
    uint64_t offset = (uint64_t)offset_units << align_shift;
    uint64_t size = (uint64_t)size_units << align_shift;
    WindowsFonResource *grown;
    uint32_t capacity;

    if (size == 0u || !range_fits(offset, size, view->byte_count) || offset > 0xffffffffu ||
        size > 0xffffffffu)
        return FONT_ENGINE_INVALID_FONT;
    if (view->resource_count >= WINDOWS_FON_MAX_RESOURCES)
        return FONT_ENGINE_INVALID_FONT;
    if (view->resource_count == view->resource_capacity) {
        capacity = view->resource_capacity == 0u ? 8u : view->resource_capacity * 2u;
        if (capacity < view->resource_capacity || capacity > WINDOWS_FON_MAX_RESOURCES)
            capacity = WINDOWS_FON_MAX_RESOURCES;
        grown = (WindowsFonResource *)realloc(view->resources, (size_t)capacity * sizeof(*grown));
        if (grown == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        view->resources = grown;
        view->resource_capacity = capacity;
    }
    view->resources[view->resource_count].resource_id = (uint32_t)(resource_name & 0x7fffu);
    view->resources[view->resource_count].offset = (uint32_t)offset;
    view->resources[view->resource_count].size = (uint32_t)size;
    ++view->resource_count;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_windows_fon_open(const unsigned char *bytes, uint32_t byte_count,
                                                     FontEngineWindowsFonView **out_view)
{
    FontEngineWindowsFonView *view;
    uint32_t ne_offset;
    uint32_t table_offset;
    uint32_t table_end;
    uint32_t current;
    uint16_t resource_table_relative;
    uint16_t resident_names_relative;
    uint16_t align_shift;
    int is_mz;
    int terminated = 0;

    if (out_view == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (bytes == 0 || byte_count < 2u || byte_count > WINDOWS_FON_MAX_BYTES)
        return FONT_ENGINE_INVALID_ARGUMENT;
    is_mz = bytes[0] == 'M' && bytes[1] == 'Z';
    if (is_mz) {
        if (byte_count < 0x40u)
            return FONT_ENGINE_INVALID_FONT;
        ne_offset = read_le32(bytes + 0x3cu);
    } else if (bytes[0] == 'N' && bytes[1] == 'E') {
        ne_offset = 0u;
    } else {
        return FONT_ENGINE_UNSUPPORTED;
    }
    if (!range_fits(ne_offset, 0x40u, byte_count))
        return FONT_ENGINE_INVALID_FONT;
    if (bytes[ne_offset] != 'N' || bytes[ne_offset + 1u] != 'E')
        return FONT_ENGINE_UNSUPPORTED;

    resource_table_relative = read_le16(bytes + ne_offset + 0x24u);
    resident_names_relative = read_le16(bytes + ne_offset + 0x26u);
    if (resource_table_relative == 0u || resident_names_relative <= resource_table_relative)
        return FONT_ENGINE_UNSUPPORTED;
    if (!range_fits((uint64_t)ne_offset + resource_table_relative, 2u, byte_count))
        return FONT_ENGINE_INVALID_FONT;
    table_offset = ne_offset + resource_table_relative;
    table_end = ne_offset + resident_names_relative;
    if (table_end > byte_count)
        table_end = byte_count;
    if (table_end < table_offset + 2u)
        return FONT_ENGINE_INVALID_FONT;
    align_shift = read_le16(bytes + table_offset);
    if (align_shift > 31u)
        return FONT_ENGINE_INVALID_FONT;

    view = (FontEngineWindowsFonView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->bytes = bytes;
    view->byte_count = byte_count;
    current = table_offset + 2u;
    while (current < table_end) {
        uint16_t type_id;
        uint16_t count;
        uint32_t entries_offset;
        uint32_t index;
        int is_font_type;
        int is_font_directory_type;
        if (!range_fits(current, 2u, table_end))
            goto invalid;
        type_id = read_le16(bytes + current);
        if (type_id == 0u) {
            terminated = 1;
            break;
        }
        if (!range_fits(current, 8u, table_end))
            goto invalid;
        count = read_le16(bytes + current + 2u);
        is_font_type = ((type_id & 0x8000u) != 0u && (type_id & 0x7fffu) == 8u) ||
                       is_font_type_name(bytes, table_offset, table_end, type_id);
        is_font_directory_type =
            ((type_id & 0x8000u) != 0u && (type_id & 0x7fffu) == 7u) ||
            is_font_directory_type_name(bytes, table_offset, table_end, type_id);
        entries_offset = current + 8u;
        if (!range_fits(entries_offset, (uint64_t)count * 12u, table_end))
            goto invalid;
        if (is_font_directory_type) {
            uint32_t directory_entry;
            uint64_t directory_offset;
            uint64_t directory_size;
            if (count != 1u || view->directory_count != 0u)
                goto invalid;
            directory_entry = entries_offset;
            directory_offset = (uint64_t)read_le16(bytes + directory_entry) << align_shift;
            directory_size = (uint64_t)read_le16(bytes + directory_entry + 2u) << align_shift;
            if (directory_size == 0u ||
                !range_fits(directory_offset, directory_size, byte_count) ||
                directory_offset > 0xffffffffu || directory_size > 0xffffffffu)
                goto invalid;
            view->directory_offset = (uint32_t)directory_offset;
            view->directory_size = (uint32_t)directory_size;
            view->directory_count = 1u;
        }
        if (is_font_type) {
            for (index = 0u; index < count; ++index) {
                uint32_t entry = entries_offset + index * 12u;
                FontEngineStatus status = append_font_resource(
                    view, align_shift, read_le16(bytes + entry),
                    read_le16(bytes + entry + 2u), read_le16(bytes + entry + 6u));
                if (status != FONT_ENGINE_OK) {
                    font_engine_windows_fon_close(view);
                    return status;
                }
            }
        }
        current = entries_offset + (uint32_t)count * 12u;
    }
    if (!terminated) {
        font_engine_windows_fon_close(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    if (view->resource_count == 0u) {
        font_engine_windows_fon_close(view);
        return FONT_ENGINE_UNSUPPORTED;
    }
    {
        int directory_status = validate_font_directory(view);
        if (directory_status < 0) {
            font_engine_windows_fon_close(view);
            return FONT_ENGINE_OUT_OF_MEMORY;
        }
        if (directory_status == 0) {
            font_engine_windows_fon_close(view);
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    *out_view = view;
    return FONT_ENGINE_OK;

invalid:
    font_engine_windows_fon_close(view);
    return FONT_ENGINE_INVALID_FONT;
}

void font_engine_windows_fon_close(FontEngineWindowsFonView *view)
{
    if (view == 0)
        return;
    free(view->resources);
    free(view);
}

FontEngineStatus font_engine_windows_fon_info(const FontEngineWindowsFonView *view,
                                                     FontEngineWindowsFonInfo *out_info)
{
    if (view == 0 || out_info == 0 || out_info->struct_size < (uint32_t)sizeof(*out_info) ||
        out_info->version != FONT_ENGINE_READER_ABI_VERSION)
        return FONT_ENGINE_INVALID_ARGUMENT;
    out_info->font_resource_count = view->resource_count;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_windows_fon_resource(
    const FontEngineWindowsFonView *view, uint32_t index,
    FontEngineWindowsFonResourceInfo *out_info)
{
    const WindowsFonResource *resource;
    if (view == 0 || out_info == 0 || out_info->struct_size < (uint32_t)sizeof(*out_info) ||
        out_info->version != FONT_ENGINE_READER_ABI_VERSION)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->resource_count)
        return FONT_ENGINE_NOT_FOUND;
    resource = &view->resources[index];
    out_info->resource_id = resource->resource_id;
    out_info->payload_offset = resource->offset;
    out_info->payload_size = resource->size;
    return FONT_ENGINE_OK;
}
