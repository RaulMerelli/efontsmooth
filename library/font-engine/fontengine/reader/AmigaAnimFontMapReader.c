#include "fontengine/reader/AmigaAnimFontMapReader.h"
#include "fontengine/abi/FontEngineReaderAbi.h"

#include <stdlib.h>
#include <string.h>

#define FE_AMIGA_ANIMFONT_MAP_MAX_BYTES 4194304u
#define FE_AMIGA_ANIMFONT_MAP_MAX_GLYPHS 65536u
#define FE_AMIGA_ANIMFONT_MAP_MAX_LINE 1024u

typedef struct AnimFontMapEntry {
    uint32_t codepoint;
    uint32_t has_brush;
    int32_t advance;
    int32_t handle_x;
    uint32_t name_length;
    unsigned char name[128];
} AnimFontMapEntry;

struct FontEngineAmigaAnimFontMapView {
    uint32_t count;
    uint32_t skip_first_frame;
    int32_t frame_offset;
    uint32_t family_name_length;
    unsigned char family_name[128];
    AnimFontMapEntry *entries;
};

static int is_space(unsigned char value)
{
    return value == ' ' || value == '\t' || value == '\r' || value == '\n';
}

static int parse_integer(const unsigned char *text, uint32_t length, uint32_t *cursor, int32_t *out_value)
{
    int negative = 0;
    uint64_t value = 0u;
    uint64_t limit;
    uint32_t start;
    while (*cursor < length && (text[*cursor] == ' ' || text[*cursor] == '\t'))
        ++*cursor;
    if (*cursor < length && (text[*cursor] == '-' || text[*cursor] == '+')) {
        negative = text[*cursor] == '-';
        ++*cursor;
    }
    start = *cursor;
    limit = negative ? 2147483648u : 2147483647u;
    while (*cursor < length && text[*cursor] >= '0' && text[*cursor] <= '9') {
        uint32_t digit = (uint32_t)(text[*cursor] - '0');
        if (value > (limit - digit) / 10u)
            return 0;
        value = value * 10u + digit;
        ++*cursor;
    }
    if (*cursor == start)
        return 0;
    if (negative) {
        if (value > 2147483648u)
            return 0;
        *out_value = value == 2147483648u ? (-2147483647 - 1) : -(int32_t)value;
    } else {
        if (value > 2147483647u)
            return 0;
        *out_value = (int32_t)value;
    }
    return 1;
}

static int next_line(const unsigned char *bytes, uint32_t byte_count, uint32_t *cursor,
                     const unsigned char **out_line, uint32_t *out_length)
{
    uint32_t start = *cursor;
    while (*cursor < byte_count && bytes[*cursor] != '\n' && bytes[*cursor] != '\r')
        ++*cursor;
    *out_line = bytes + start;
    *out_length = *cursor - start;
    if (*out_length > FE_AMIGA_ANIMFONT_MAP_MAX_LINE)
        return 0;
    if (*cursor < byte_count && bytes[*cursor] == '\r')
        ++*cursor;
    if (*cursor < byte_count && bytes[*cursor] == '\n')
        ++*cursor;
    return 1;
}

static int parse_header(const unsigned char *line, uint32_t length, FontEngineAmigaAnimFontMapView *view)
{
    static const unsigned char marker[] = " AnimFont Data";
    uint32_t marker_at, start, end;
    if (length < sizeof(marker) - 1u || memcmp(line, "Cloanto", 7u) != 0)
        return 0;
    for (marker_at = 7u; marker_at + sizeof(marker) - 1u <= length; ++marker_at) {
        if (memcmp(line + marker_at, marker, sizeof(marker) - 1u) == 0)
            break;
    }
    if (marker_at + sizeof(marker) - 1u > length)
        return 0;
    start = marker_at;
    while (start >= 3u && !(line[start - 3u] == ' ' && line[start - 2u] == '-' && line[start - 1u] == ' '))
        --start;
    if (start < 3u)
        return 0;
    end = marker_at;
    while (end > start && is_space(line[end - 1u]))
        --end;
    if (end <= start || end - start > sizeof(view->family_name))
        return 0;
    view->family_name_length = end - start;
    memcpy(view->family_name, line + start, view->family_name_length);
    return 1;
}

static int parse_mapping(const unsigned char *line, uint32_t length, AnimFontMapEntry *entry)
{
    uint32_t cursor = 0u, name_start, name_length;
    int32_t codepoint;
    while (cursor < length && is_space(line[cursor]))
        ++cursor;
    if (!parse_integer(line, length, &cursor, &codepoint) || codepoint < 0 ||
        (uint32_t)codepoint > 0x10ffffu || ((uint32_t)codepoint >= 0xd800u && (uint32_t)codepoint <= 0xdfffu))
        return 0;
    if (cursor >= length || !is_space(line[cursor]))
        return 0;
    while (cursor < length && is_space(line[cursor]))
        ++cursor;
    name_start = cursor;
    while (cursor < length && !is_space(line[cursor]))
        ++cursor;
    name_length = cursor - name_start;
    if (name_length == 0u || name_length > sizeof(entry->name))
        return 0;
    entry->has_brush = !(name_length == 2u && line[name_start] == '-' && line[name_start + 1u] == '-');
    if (entry->has_brush) {
        uint32_t index;
        for (index = 0u; index < name_length; ++index) {
            const unsigned char value = line[name_start + index];
            if (!((value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') ||
                  (value >= '0' && value <= '9') || value == '_' || value == '-'))
                return 0;
        }
        memcpy(entry->name, line + name_start, name_length);
        entry->name_length = name_length;
    }
    if (cursor >= length || !is_space(line[cursor]))
        return 0;
    if (!parse_integer(line, length, &cursor, &entry->advance) || cursor >= length ||
        !is_space(line[cursor]) || !parse_integer(line, length, &cursor, &entry->handle_x))
        return 0;
    while (cursor < length && is_space(line[cursor]))
        ++cursor;
    if (cursor != length)
        return 0;
    entry->codepoint = (uint32_t)codepoint;
    return 1;
}

FontEngineStatus font_engine_open_amiga_animfont_map(const unsigned char *bytes, uint32_t byte_count,
                                                            FontEngineAmigaAnimFontMapView **out_view)
{
    FontEngineAmigaAnimFontMapView *view;
    const unsigned char *line;
    uint32_t cursor = 0u, line_cursor, length, skip, count = 0u, capacity = 0u;
    int32_t signed_value;
    if (out_view == 0 || bytes == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_view = 0;
    if (byte_count == 0u || byte_count > FE_AMIGA_ANIMFONT_MAP_MAX_BYTES)
        return FONT_ENGINE_INVALID_FONT;
    view = (FontEngineAmigaAnimFontMapView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    if (!next_line(bytes, byte_count, &cursor, &line, &length) || !parse_header(line, length, view)) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    if (!next_line(bytes, byte_count, &cursor, &line, &length)) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    line_cursor = 0u;
    while (line_cursor < length && is_space(line[line_cursor]))
        ++line_cursor;
    if (line_cursor >= length || (line[line_cursor] != '0' && line[line_cursor] != '1')) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    skip = (uint32_t)(line[line_cursor++] - '0');
    while (line_cursor < length && is_space(line[line_cursor]))
        ++line_cursor;
    if (line_cursor != length) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    if (!next_line(bytes, byte_count, &cursor, &line, &length)) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    line_cursor = 0u;
    if (!parse_integer(line, length, &line_cursor, &signed_value)) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    while (line_cursor < length && is_space(line[line_cursor]))
        ++line_cursor;
    if (line_cursor != length) {
        free(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    view->skip_first_frame = skip;
    view->frame_offset = signed_value;
    while (cursor < byte_count) {
        AnimFontMapEntry entry;
        if (!next_line(bytes, byte_count, &cursor, &line, &length)) {
            font_engine_close_amiga_animfont_map(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        if (length == 0u)
            continue;
        memset(&entry, 0, sizeof(entry));
        if (!parse_mapping(line, length, &entry) ||
            (count != 0u && entry.codepoint <= view->entries[count - 1u].codepoint) ||
            count >= FE_AMIGA_ANIMFONT_MAP_MAX_GLYPHS) {
            font_engine_close_amiga_animfont_map(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        if (count == capacity) {
            uint32_t new_capacity = capacity == 0u ? 32u : capacity * 2u;
            AnimFontMapEntry *entries;
            if (new_capacity > FE_AMIGA_ANIMFONT_MAP_MAX_GLYPHS)
                new_capacity = FE_AMIGA_ANIMFONT_MAP_MAX_GLYPHS;
            entries = (AnimFontMapEntry *)realloc(view->entries, (size_t)new_capacity * sizeof(*entries));
            if (entries == 0) {
                font_engine_close_amiga_animfont_map(view);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
            view->entries = entries;
            capacity = new_capacity;
        }
        view->entries[count++] = entry;
    }
    if (count == 0u) {
        font_engine_close_amiga_animfont_map(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    view->count = count;
    *out_view = view;
    return FONT_ENGINE_OK;
}

void font_engine_close_amiga_animfont_map(FontEngineAmigaAnimFontMapView *view)
{
    if (view != 0) {
        free(view->entries);
        free(view);
    }
}

FontEngineStatus font_engine_amiga_animfont_map_info(const FontEngineAmigaAnimFontMapView *view,
                                                            FontEngineAmigaAnimFontMapInfo *out_info)
{
    FontEngineAmigaAnimFontMapInfo info;
    if (view == 0 || out_info == 0 || out_info->struct_size < sizeof(info) ||
        out_info->version != FONT_ENGINE_READER_ABI_VERSION)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    info.character_count = view->count;
    info.skip_first_frame = view->skip_first_frame;
    info.frame_offset = view->frame_offset;
    info.family_name_length = view->family_name_length;
    memcpy(info.family_name, view->family_name, info.family_name_length);
    *out_info = info;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_amiga_animfont_map_glyph_at(const FontEngineAmigaAnimFontMapView *view,
                                                                uint32_t index,
                                                                FontEngineAmigaAnimFontMapGlyph *out_glyph)
{
    const AnimFontMapEntry *entry;
    FontEngineAmigaAnimFontMapGlyph glyph;
    if (view == 0 || out_glyph == 0 || out_glyph->struct_size < sizeof(glyph) ||
        out_glyph->version != FONT_ENGINE_READER_ABI_VERSION)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index >= view->count)
        return FONT_ENGINE_NOT_FOUND;
    entry = &view->entries[index];
    memset(&glyph, 0, sizeof(glyph));
    glyph.struct_size = (uint32_t)sizeof(glyph);
    glyph.version = FONT_ENGINE_READER_ABI_VERSION;
    glyph.codepoint = entry->codepoint;
    glyph.has_brush = entry->has_brush;
    glyph.advance = entry->advance;
    glyph.handle_x = entry->handle_x;
    glyph.brush_name_length = entry->name_length;
    memcpy(glyph.brush_name, entry->name, entry->name_length);
    *out_glyph = glyph;
    return FONT_ENGINE_OK;
}

FontEngineStatus
font_engine_amiga_animfont_map_find_glyph(const FontEngineAmigaAnimFontMapView *view,
                                              uint32_t codepoint,
                                              FontEngineAmigaAnimFontMapGlyph *out_glyph)
{
    uint32_t low = 0u, high;
    if (view == 0 || out_glyph == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    high = view->count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (view->entries[middle].codepoint < codepoint)
            low = middle + 1u;
        else
            high = middle;
    }
    if (low == view->count || view->entries[low].codepoint != codepoint)
        return FONT_ENGINE_NOT_FOUND;
    return font_engine_amiga_animfont_map_glyph_at(view, low, out_glyph);
}
