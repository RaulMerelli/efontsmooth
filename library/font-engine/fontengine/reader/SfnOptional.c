#include "fontengine/reader/SfnFontReaderInternal.h"

#include <string.h>

static uint16_t sfn_read16(const unsigned char *bytes, uint32_t offset)
{
    return (uint16_t)((uint16_t)bytes[offset] | ((uint16_t)bytes[offset + 1u] << 8));
}

static int sfn_decode_utf8(const unsigned char *bytes, uint32_t length, uint32_t *position,
                           uint32_t *out_codepoint)
{
    uint32_t first, value, extra, minimum, index;
    if (*position >= length)
        return 0;
    first = bytes[(*position)++];
    if (first < 0x80u) {
        value = first;
        extra = 0u;
        minimum = 0u;
    } else if (first >= 0xc2u && first <= 0xdfu) {
        value = first & 0x1fu;
        extra = 1u;
        minimum = 0x80u;
    } else if (first >= 0xe0u && first <= 0xefu) {
        value = first & 0x0fu;
        extra = 2u;
        minimum = 0x800u;
    } else if (first >= 0xf0u && first <= 0xf4u) {
        value = first & 7u;
        extra = 3u;
        minimum = 0x10000u;
    } else {
        return 0;
    }
    if (extra > length - *position)
        return 0;
    for (index = 0u; index < extra; ++index) {
        uint32_t next = bytes[(*position)++];
        if ((next & 0xc0u) != 0x80u)
            return 0;
        value = (value << 6) | (next & 0x3fu);
    }
    if (value < minimum || value > 0x10ffffu || (value >= 0xd800u && value <= 0xdfffu))
        return 0;
    *out_codepoint = value;
    return 1;
}

static int sfn_valid_ligature_string(const FontEngineSfnView *view, uint32_t offset)
{
    uint32_t end = offset, position = 0u, ignored;
    if (offset < 32u || offset >= view->fragment_end)
        return 0;
    while (end < view->fragment_end && view->bytes[end] != 0u && end - offset <= 255u)
        ++end;
    if (end == offset || end >= view->fragment_end || end - offset > 255u)
        return 0;
    while (position < end - offset)
        if (!sfn_decode_utf8(view->bytes + offset, end - offset, &position, &ignored) || ignored < 0x20u)
            return 0;
    return 1;
}

static int sfn_validate_kerning_stream(const FontEngineSfnView *view, uint32_t offset, uint32_t count)
{
    uint32_t position, produced = 0u;
    if (view->kerning_offset == 0u || offset >= view->kerning_end - view->kerning_offset)
        return 0;
    position = view->kerning_offset + offset;
    while (produced < count) {
        uint32_t packet, run;
        if (position >= view->kerning_end)
            return 0;
        packet = view->bytes[position++];
        run = (packet & 0x7fu) + 1u;
        if ((packet & 0x80u) != 0u) {
            if (position >= view->kerning_end)
                return 0;
            ++position;
        } else {
            if ((uint64_t)position + run > view->kerning_end)
                return 0;
            position += run;
        }
        produced += run > count - produced ? count - produced : run;
    }
    return 1;
}

static int sfn_validate_kerning_groups(const FontEngineSfnView *view)
{
    uint32_t index;
    for (index = 0u; index < view->fragment_count; ++index) {
        const SfnFragmentData *fragment = &view->fragments[index];
        uint32_t first, count, record, records;
        if ((view->bytes[fragment->offset] & 0xe0u) != 0xc0u)
            continue;
        if (view->kerning_offset == 0u)
            return 0;
        first = view->bytes[fragment->offset];
        count = (((first & 3u) << 8) | view->bytes[fragment->offset + 1u]) + 1u;
        if (count > 1024u)
            return 0;
        records = fragment->offset + 2u;
        for (record = 0u; record < count; ++record, records += 8u) {
            uint32_t low = ((uint32_t)(view->bytes[records + 2u] & 0x0fu) << 16) |
                           ((uint32_t)view->bytes[records + 1u] << 8) | view->bytes[records];
            uint32_t high = ((uint32_t)(view->bytes[records + 5u] & 0x0fu) << 16) |
                            ((uint32_t)view->bytes[records + 4u] << 8) | view->bytes[records + 3u];
            uint32_t offset = ((uint32_t)(view->bytes[records + 2u] >> 4) << 20) |
                              ((uint32_t)(view->bytes[records + 5u] >> 4) << 16) |
                              ((uint32_t)view->bytes[records + 7u] << 8) | view->bytes[records + 6u];
            if (low > high || high >= SFN_UNICODE_LIMIT ||
                !sfn_validate_kerning_stream(view, offset, high - low + 1u))
                return 0;
        }
    }
    return 1;
}

int fe_sfn_validate_optional(FontEngineSfnView *view)
{
    uint32_t position, count = 0u, end;
    if (view->ligature_offset != 0u) {
        end = view->ligature_end;
        position = view->ligature_offset;
        for (;;) {
            uint32_t string_offset;
            if ((uint64_t)position + 2u > end)
                return 0;
            string_offset = sfn_read16(view->bytes, position);
            position += 2u;
            if (string_offset == 0u)
                break;
            if (count >= 2304u || !sfn_valid_ligature_string(view, string_offset))
                return 0;
            ++count;
        }
        view->ligature_count = count;
    }
    return sfn_validate_kerning_groups(view);
}

FontEngineStatus font_engine_sfn_ligature_match(const FontEngineSfnView *view,
                                                       const uint32_t *codepoints, uint32_t count,
                                                       uint32_t *out_codepoint, uint32_t *out_consumed)
{
    uint32_t index, best_length = 0u, best_codepoint = 0u;
    if (view == 0 || (count != 0u && codepoints == 0) || out_codepoint == 0 || out_consumed == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_codepoint = 0u;
    *out_consumed = 0u;
    for (index = 0u; index < view->ligature_count; ++index) {
        uint32_t string_offset = sfn_read16(view->bytes, view->ligature_offset + index * 2u);
        uint32_t byte_length = 0u, string_length = 0u, cp, position = 0u;
        while (view->bytes[string_offset + byte_length] != 0u)
            ++byte_length;
        while (position < byte_length && string_length < count) {
            if (!sfn_decode_utf8(view->bytes + string_offset, byte_length, &position, &cp) ||
                cp != codepoints[string_length])
                break;
            ++string_length;
        }
        if (position == byte_length && string_length > best_length) {
            best_length = string_length;
            best_codepoint = 0xf000u + index;
        }
    }
    if (best_length == 0u)
        return FONT_ENGINE_NOT_FOUND;
    *out_codepoint = best_codepoint;
    *out_consumed = best_length;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfn_kerning(const FontEngineSfnView *view,
                                                uint32_t first_codepoint, uint32_t second_codepoint,
                                                uint32_t vertical, int32_t *out_adjustment)
{
    uint32_t glyph_index, low = 0u, high, layer_index;
    if (view == 0 || out_adjustment == 0 || vertical > 1u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_adjustment = 0;
    high = view->glyph_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (view->glyphs[middle].codepoint < first_codepoint)
            low = middle + 1u;
        else
            high = middle;
    }
    if (low >= view->glyph_count || view->glyphs[low].codepoint != first_codepoint)
        return FONT_ENGINE_NOT_FOUND;
    glyph_index = low;
    for (layer_index = 0u; layer_index < view->glyphs[glyph_index].layer_count; ++layer_index) {
        const SfnLayer *layer = &view->layers[view->glyphs[glyph_index].first_layer + layer_index];
        const SfnFragmentData *fragment = &view->fragments[layer->fragment_id];
        uint32_t first, group_count, group, records;
        if ((view->bytes[fragment->offset] & 0xe0u) != 0xc0u ||
            (vertical != 0u ? !(layer->x != 0u && layer->y == 0u) : !(layer->x == 0u && layer->y != 0u)))
            continue;
        first = view->bytes[fragment->offset];
        group_count = (((first & 3u) << 8) | view->bytes[fragment->offset + 1u]) + 1u;
        records = fragment->offset + 2u;
        for (group = 0u; group < group_count; ++group, records += 8u) {
            uint32_t start = ((uint32_t)(view->bytes[records + 2u] & 0x0fu) << 16) |
                             ((uint32_t)view->bytes[records + 1u] << 8) | view->bytes[records];
            uint32_t end = ((uint32_t)(view->bytes[records + 5u] & 0x0fu) << 16) |
                           ((uint32_t)view->bytes[records + 4u] << 8) | view->bytes[records + 3u];
            uint32_t offset = ((uint32_t)(view->bytes[records + 2u] >> 4) << 20) |
                              ((uint32_t)(view->bytes[records + 5u] >> 4) << 16) |
                              ((uint32_t)view->bytes[records + 7u] << 8) | view->bytes[records + 6u];
            if (second_codepoint >= start && second_codepoint <= end) {
                uint32_t position = view->kerning_offset + offset;
                uint32_t wanted = second_codepoint - start, produced = 0u;
                while (produced <= wanted) {
                    uint32_t packet = view->bytes[position++], run = (packet & 0x7fu) + 1u;
                    if ((packet & 0x80u) != 0u) {
                        int value = view->bytes[position++];
                        if (value >= 128)
                            value -= 256;
                        if (wanted < produced + run) {
                            *out_adjustment = value;
                            return FONT_ENGINE_OK;
                        }
                    } else {
                        if (wanted < produced + run) {
                            int value = view->bytes[position + wanted - produced];
                            if (value >= 128)
                                value -= 256;
                            *out_adjustment = value;
                            return FONT_ENGINE_OK;
                        }
                        position += run;
                    }
                    produced += run;
                }
            }
        }
    }
    return FONT_ENGINE_OK;
}
