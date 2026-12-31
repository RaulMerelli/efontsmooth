#include "fontengine/reader/SfnFontReaderInternal.h"

#include <stdlib.h>
#include <string.h>

static uint16_t read_le16(const unsigned char *bytes, uint32_t offset)
{
    return (uint16_t)((uint16_t)bytes[offset] | ((uint16_t)bytes[offset + 1u] << 8));
}

static uint32_t read_le24(const unsigned char *bytes, uint32_t offset)
{
    return (uint32_t)bytes[offset] | ((uint32_t)bytes[offset + 1u] << 8) |
           ((uint32_t)bytes[offset + 2u] << 16);
}

static uint32_t read_le32(const unsigned char *bytes, uint32_t offset)
{
    return (uint32_t)bytes[offset] | ((uint32_t)bytes[offset + 1u] << 8) |
           ((uint32_t)bytes[offset + 2u] << 16) | ((uint32_t)bytes[offset + 3u] << 24);
}

static int range_fits(uint32_t offset, uint64_t length, uint32_t limit)
{
    return (uint64_t)offset + length <= limit;
}

static int valid_utf8(const unsigned char *bytes, uint32_t length)
{
    uint32_t position = 0u;
    while (position < length) {
        uint32_t first = bytes[position++], extra, value, minimum;
        if (first < 0x80u) {
            if (first < 0x20u)
                return 0;
            continue;
        }
        if (first >= 0xc2u && first <= 0xdfu) {
            extra = 1u;
            value = first & 0x1fu;
            minimum = 0x80u;
        } else if (first >= 0xe0u && first <= 0xefu) {
            extra = 2u;
            value = first & 0x0fu;
            minimum = 0x800u;
        } else if (first >= 0xf0u && first <= 0xf4u) {
            extra = 3u;
            value = first & 0x07u;
            minimum = 0x10000u;
        } else {
            return 0;
        }
        if (!range_fits(position, extra, length))
            return 0;
        while (extra-- != 0u) {
            uint32_t next = bytes[position++];
            if ((next & 0xc0u) != 0x80u)
                return 0;
            value = (value << 6) | (next & 0x3fu);
        }
        if (value < minimum || value > 0x10ffffu || (value >= 0xd800u && value <= 0xdfffu))
            return 0;
    }
    return 1;
}

static int read_string(FontEngineSfnView *view, uint32_t *position, uint32_t limit, SfnString *string)
{
    uint32_t start = *position;
    while (*position < limit && view->bytes[*position] != 0u) {
        if (view->bytes[*position] < 0x20u || *position - start >= 255u)
            return 0;
        ++*position;
    }
    if (*position >= limit || !valid_utf8(view->bytes + start, *position - start))
        return 0;
    string->offset = start;
    string->length = *position - start;
    ++*position;
    return 1;
}

static void close_view(FontEngineSfnView *view)
{
    if (view != 0) {
        free(view->owned_bytes);
        free(view->glyphs);
        free(view->layers);
        free(view->fragments);
        free(view->fragment_slots);
        free(view);
    }
}

static int grow_glyphs(FontEngineSfnView *view)
{
    uint32_t capacity = view->glyph_capacity == 0u ? 256u : view->glyph_capacity * 2u;
    SfnGlyph *glyphs;
    if (capacity > SFN_MAX_GLYPHS)
        capacity = SFN_MAX_GLYPHS;
    if (capacity <= view->glyph_capacity)
        return 0;
    glyphs = (SfnGlyph *)realloc(view->glyphs, (size_t)capacity * sizeof(glyphs[0]));
    if (glyphs == 0)
        return -1;
    view->glyphs = glyphs;
    view->glyph_capacity = capacity;
    return 1;
}

static int grow_layers(FontEngineSfnView *view)
{
    uint32_t capacity = view->layer_capacity == 0u ? 512u : view->layer_capacity * 2u;
    SfnLayer *layers;
    if (capacity > SFN_MAX_LAYERS)
        capacity = SFN_MAX_LAYERS;
    if (capacity <= view->layer_capacity)
        return 0;
    layers = (SfnLayer *)realloc(view->layers, (size_t)capacity * sizeof(layers[0]));
    if (layers == 0)
        return -1;
    view->layers = layers;
    view->layer_capacity = capacity;
    return 1;
}

static uint32_t fragment_hash(uint32_t offset)
{
    offset ^= offset >> 16;
    offset *= 0x7feb352du;
    offset ^= offset >> 15;
    offset *= 0x846ca68bu;
    return offset ^ (offset >> 16);
}

static int grow_fragment_index(FontEngineSfnView *view)
{
    uint32_t capacity = view->fragment_slot_count == 0u ? 64u : view->fragment_slot_count * 2u;
    uint32_t *slots, index;
    if (capacity > 2097152u)
        return 0;
    slots = (uint32_t *)calloc(capacity, sizeof(slots[0]));
    if (slots == 0)
        return -1;
    for (index = 0u; index < view->fragment_count; ++index) {
        uint32_t slot = fragment_hash(view->fragments[index].offset) & (capacity - 1u);
        while (slots[slot] != 0u)
            slot = (slot + 1u) & (capacity - 1u);
        slots[slot] = index + 1u;
    }
    free(view->fragment_slots);
    view->fragment_slots = slots;
    view->fragment_slot_count = capacity;
    return 1;
}

static int find_fragment(FontEngineSfnView *view, uint32_t offset, uint32_t *out_index)
{
    uint32_t slot, index;
    if (view->fragment_slot_count == 0u ||
        (view->fragment_count + 1u) * 10u >= view->fragment_slot_count * 7u) {
        int result = grow_fragment_index(view);
        if (result <= 0)
            return result;
    }
    slot = fragment_hash(offset) & (view->fragment_slot_count - 1u);
    while (view->fragment_slots[slot] != 0u) {
        index = view->fragment_slots[slot] - 1u;
        if (view->fragments[index].offset == offset) {
            *out_index = index;
            return 1;
        }
        slot = (slot + 1u) & (view->fragment_slot_count - 1u);
    }
    if (view->fragment_count == view->fragment_capacity) {
        uint32_t capacity = view->fragment_capacity == 0u ? 256u : view->fragment_capacity * 2u;
        SfnFragmentData *fragments;
        if (capacity > SFN_MAX_LAYERS)
            capacity = SFN_MAX_LAYERS;
        if (capacity <= view->fragment_capacity)
            return 0;
        fragments = (SfnFragmentData *)realloc(view->fragments, (size_t)capacity * sizeof(fragments[0]));
        if (fragments == 0)
            return -1;
        view->fragments = fragments;
        view->fragment_capacity = capacity;
    }
    if (!fe_sfn_fragment_parse(view->bytes, view->fragment_end, offset, view->width, view->height,
                                &view->fragments[view->fragment_count]))
        return 0;
    if (view->fragments[view->fragment_count].type == 2u) {
        if (view->color_count == 0u ||
            !fe_sfn_fragment_palette_valid(view->bytes, &view->fragments[view->fragment_count],
                                            view->color_count))
            return 0;
    }
    view->fragment_slots[slot] = view->fragment_count + 1u;
    *out_index = view->fragment_count++;
    return 1;
}

FontEngineStatus fe_sfn_parse_font(const unsigned char *bytes, uint32_t byte_count,
                                       FontEngineSfnView **out_view)
{
    FontEngineSfnView *view;
    uint32_t fragment_offset, characters_offset, optional[3], character_end;
    uint32_t position, codepoint, layer_total = 0u, index;
    if (bytes == 0 || out_view == 0 || byte_count < 36u || byte_count > SFN_MAX_BYTES ||
        memcmp(bytes, "SFN2", 4u) != 0 || read_le32(bytes, 4u) != byte_count ||
        memcmp(bytes + byte_count - 4u, "2NFS", 4u) != 0 || bytes[9] != 0u || (bytes[8] & 0x0fu) > 4u ||
        bytes[10] == 0u || bytes[11] == 0u || bytes[12] > bytes[11])
        return FONT_ENGINE_INVALID_FONT;
    view = (FontEngineSfnView *)calloc(1u, sizeof(*view));
    if (view == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    view->bytes = bytes;
    view->byte_count = byte_count;
    view->data_end = byte_count - 4u;
    view->type = bytes[8];
    view->width = bytes[10];
    view->height = bytes[11];
    view->baseline = bytes[12];
    view->underline = bytes[13];
    fragment_offset = read_le16(bytes, 14u);
    characters_offset = read_le32(bytes, 16u);
    view->fragment_end = characters_offset;
    optional[0] = read_le32(bytes, 20u);
    optional[1] = read_le32(bytes, 24u);
    optional[2] = read_le32(bytes, 28u);
    if (fragment_offset < 32u || characters_offset <= fragment_offset ||
        characters_offset >= view->data_end) {
        close_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    for (index = 0u; index < 3u; ++index) {
        if (optional[index] != 0u &&
            (optional[index] < characters_offset || optional[index] >= view->data_end)) {
            close_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    if ((optional[0] != 0u && optional[1] != 0u && optional[0] >= optional[1]) ||
        (optional[1] != 0u && optional[2] != 0u && optional[1] >= optional[2]) ||
        (optional[0] != 0u && optional[1] == 0u && optional[2] != 0u && optional[0] >= optional[2])) {
        close_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    view->ligature_offset = optional[0];
    view->kerning_offset = optional[1];
    view->ligature_end = optional[1] != 0u ? optional[1] :
                         (optional[2] != 0u ? optional[2] : view->data_end);
    view->kerning_end = optional[2] != 0u ? optional[2] : view->data_end;
    position = 32u;
    for (index = 0u; index < 6u; ++index) {
        if (!read_string(view, &position, fragment_offset, &view->strings[index])) {
            close_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    if (position > fragment_offset) {
        close_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    if (optional[2] != 0u) {
        uint32_t color_bytes = view->data_end - optional[2];
        if (color_bytes % 4u != 0u || color_bytes / 4u > 254u) {
            close_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        view->color_count = color_bytes / 4u;
        for (index = 0u; index < view->color_count; ++index) {
            uint32_t color_offset = optional[2] + index * 4u;
            view->colors[index].blue = bytes[color_offset];
            view->colors[index].green = bytes[color_offset + 1u];
            view->colors[index].red = bytes[color_offset + 2u];
            view->colors[index].alpha = bytes[color_offset + 3u];
        }
    }
    character_end = view->data_end;
    for (index = 0u; index < 3u; ++index)
        if (optional[index] > characters_offset && optional[index] < character_end)
            character_end = optional[index];
    position = characters_offset;
    codepoint = 0u;
    while (codepoint < SFN_UNICODE_LIMIT) {
        uint32_t attributes, layer_index, descriptor_size, current_color_bits;
        uint32_t declared_layer_count;
        SfnGlyph glyph;
        int current_color = -1;
        if (position >= character_end) {
            close_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        attributes = bytes[position];
        if ((attributes & 0x80u) != 0u) {
            uint32_t skipped;
            if (attributes == 0xffu) {
                skipped = 65536u;
                ++position;
            } else if ((attributes & 0xc0u) == 0xc0u) {
                if (!range_fits(position, 2u, character_end)) {
                    close_view(view);
                    return FONT_ENGINE_INVALID_FONT;
                }
                skipped = (((attributes & 0x3fu) << 8) | bytes[position + 1u]) + 1u;
                position += 2u;
            } else {
                skipped = (attributes & 0x3fu) + 1u;
                ++position;
            }
            if ((uint64_t)codepoint + skipped == (uint64_t)SFN_UNICODE_LIMIT + 1u &&
                position == character_end) {
                codepoint = SFN_UNICODE_LIMIT;
                break;
            }
            if ((uint64_t)codepoint + skipped > SFN_UNICODE_LIMIT) {
                close_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
            codepoint += skipped;
            continue;
        }
        if (!range_fits(position, 6u, character_end) || view->glyph_count >= SFN_MAX_GLYPHS) {
            close_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        memset(&glyph, 0, sizeof(glyph));
        glyph.codepoint = codepoint++;
        glyph.overlap = attributes & 0x3fu;
        declared_layer_count = bytes[position + 1u];
        glyph.layer_count = 0u;
        glyph.width = bytes[position + 2u];
        glyph.height = bytes[position + 3u];
        glyph.advance_x = bytes[position + 4u];
        glyph.advance_y = bytes[position + 5u];
        position += 6u;
        descriptor_size = (attributes & 0x40u) != 0u ? 6u : 5u;
        if (!range_fits(position, (uint64_t)declared_layer_count * descriptor_size, character_end) ||
            layer_total + declared_layer_count > SFN_MAX_LAYERS) {
            close_view(view);
            return FONT_ENGINE_INVALID_FONT;
        }
        glyph.first_layer = view->layer_count;
        for (layer_index = 0u; layer_index < declared_layer_count; ++layer_index) {
            uint32_t x = bytes[position], y = bytes[position + 1u], fragment_id;
            uint32_t offset_bytes = position + 2u;
            SfnLayer layer;
            if (x == 0xffu && y == 0xffu) {
                uint32_t padding, pad;
                current_color_bits = bytes[position + 2u];
                padding = descriptor_size - 3u;
                if (current_color_bits > 253u || current_color_bits >= view->color_count) {
                    close_view(view);
                    return FONT_ENGINE_INVALID_FONT;
                }
                for (pad = 0u; pad < padding; ++pad) {
                    if (bytes[position + 3u + pad] != 0u) {
                        close_view(view);
                        return FONT_ENGINE_INVALID_FONT;
                    }
                }
                current_color = (int)current_color_bits;
                position += descriptor_size;
                continue;
            }
            {
                uint32_t fragment_offset_value =
                    descriptor_size == 6u ? read_le32(bytes, offset_bytes) : read_le24(bytes, offset_bytes);
                int found;
                if (fragment_offset_value < fragment_offset || fragment_offset_value >= characters_offset) {
                    close_view(view);
                    return FONT_ENGINE_INVALID_FONT;
                }
                found = find_fragment(view, fragment_offset_value, &fragment_id);
                if (found < 0) {
                    close_view(view);
                    return FONT_ENGINE_OUT_OF_MEMORY;
                }
                if (found == 0) {
                    close_view(view);
                    return FONT_ENGINE_INVALID_FONT;
                }
            }
            if (view->layer_count == view->layer_capacity) {
                int grown = grow_layers(view);
                if (grown < 0) {
                    close_view(view);
                    return FONT_ENGINE_OUT_OF_MEMORY;
                }
                if (grown == 0) {
                    close_view(view);
                    return FONT_ENGINE_INVALID_FONT;
                }
            }
            layer.fragment_id = fragment_id;
            layer.x = x;
            layer.y = y;
            layer.color_index = current_color;
            view->layers[view->layer_count++] = layer;
            ++glyph.layer_count;
            position += descriptor_size;
        }
        if (view->glyph_count == view->glyph_capacity) {
            int grown = grow_glyphs(view);
            if (grown < 0) {
                close_view(view);
                return FONT_ENGINE_OUT_OF_MEMORY;
            }
            if (grown == 0) {
                close_view(view);
                return FONT_ENGINE_INVALID_FONT;
            }
        }
        view->glyphs[view->glyph_count++] = glyph;
        layer_total += declared_layer_count;
    }
    if (view->glyph_count == 0u) {
        close_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    if (!fe_sfn_validate_optional(view)) {
        close_view(view);
        return FONT_ENGINE_INVALID_FONT;
    }
    *out_view = view;
    return FONT_ENGINE_OK;
}

void fe_sfn_destroy_view(FontEngineSfnView *view)
{
    close_view(view);
}
