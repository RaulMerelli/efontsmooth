#include "fontengine/reader/SfntVariation.h"

static uint16_t map_read_u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t map_read_u32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

static int map_range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

FontEngineStatus fe_sfnt_delta_set_index_map_delta(const unsigned char *table, uint32_t length,
                                                       uint32_t map_offset, uint32_t var_index,
                                                       const SfntHvar *store, double *out_delta)
{
    uint32_t entry_count;
    uint32_t entry_size;
    uint32_t inner_bits;
    uint32_t map_index;
    uint32_t map_header_size;
    uint32_t packed;
    uint32_t outer;
    uint32_t inner;
    uint32_t inner_mask;
    uint32_t index;
    uint8_t format;
    uint8_t entry_format;
    if (table == 0 || out_delta == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_delta = 0.0;
    if (var_index == 0xffffffffu)
        return FONT_ENGINE_OK;
    if (store == 0)
        return FONT_ENGINE_INVALID_FONT;
    if (map_offset == 0u) {
        outer = var_index >> 16;
        inner = var_index & 0xffffu;
    } else {
        if (!map_range(length, map_offset, 4u))
            return FONT_ENGINE_INVALID_FONT;
        format = table[map_offset];
        entry_format = table[map_offset + 1u];
        inner_bits = (uint32_t)(entry_format & 0x0fu) + 1u;
        entry_size = ((uint32_t)(entry_format & 0x30u) >> 4) + 1u;
        if ((entry_format & 0xc0u) != 0u || format > 1u || inner_bits > entry_size * 8u)
            return FONT_ENGINE_INVALID_FONT;
        if (format == 0u) {
            entry_count = map_read_u16(table + map_offset + 2u);
            map_header_size = 4u;
        } else {
            if (!map_range(length, map_offset, 6u))
                return FONT_ENGINE_INVALID_FONT;
            entry_count = map_read_u32(table + map_offset + 2u);
            map_header_size = 6u;
        }
        if (entry_count == 0u || entry_count > (length - map_offset - map_header_size) / entry_size)
            return FONT_ENGINE_INVALID_FONT;
        map_index = var_index < entry_count ? var_index : entry_count - 1u;
        packed = 0u;
        for (index = 0u; index < entry_size; ++index)
            packed = (packed << 8) | table[map_offset + map_header_size + map_index * entry_size + index];
        inner_mask = (1u << inner_bits) - 1u;
        outer = packed >> inner_bits;
        inner = packed & inner_mask;
    }
    if (outer == 0xffffu && inner == 0xffffu)
        return FONT_ENGINE_OK;
    return fe_sfnt_item_variation_store_delta(store, outer, inner, out_delta);
}
