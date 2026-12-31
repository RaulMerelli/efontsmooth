#include "fontengine/reader/SfntFontInfo.h"
#include "fontengine/core/FontEnginePfmCodepage.h"
#include "fontengine/reader/SfntLegacyCodepage.h"
#include "fontengine/reader/SfntMacCjk.h"

#define FE_SFNT_CMAP_GROUP_LIMIT 100000u

static uint16_t be16(const unsigned char *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static int16_t bes16(const unsigned char *p)
{
    return (int16_t)be16(p);
}

static uint32_t be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static int has_range(uint32_t table_length, uint32_t offset, uint32_t length)
{
    return offset <= table_length && length <= table_length - offset;
}

static uint32_t be24(const unsigned char *p)
{
    return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
}

static int unicode_scalar(uint32_t codepoint)
{
    return codepoint <= 0x10ffffu && !(codepoint >= 0xd800u && codepoint <= 0xdfffu);
}

static int valid_cmap14(const unsigned char *bytes, uint32_t available)
{
    uint32_t length;
    uint32_t count;
    uint32_t index;
    uint32_t previous_selector = 0u;

    if (available < 10u)
        return 0;
    length = be32(bytes + 2u);
    count = be32(bytes + 6u);
    if (length < 10u || length > available || count > (length - 10u) / 11u)
        return 0;
    for (index = 0u; index < count; ++index) {
        const unsigned char *record = bytes + 10u + index * 11u;
        const uint32_t selector = be24(record);
        const uint32_t default_offset = be32(record + 3u);
        const uint32_t nondefault_offset = be32(record + 7u);
        const uint32_t data_start = 10u + count * 11u;
        if ((selector < 0xfe00u || selector > 0xe01efu) || (selector > 0xfe0fu && selector < 0xe0100u) ||
            (index != 0u && selector <= previous_selector))
            return 0;
        previous_selector = selector;
        if (default_offset != 0u) {
            uint32_t ranges;
            uint32_t range_index;
            uint32_t previous_end = 0u;
            if (default_offset < data_start || !has_range(length, default_offset, 4u))
                return 0;
            ranges = be32(bytes + default_offset);
            if (ranges > (length - default_offset - 4u) / 4u)
                return 0;
            for (range_index = 0u; range_index < ranges; ++range_index) {
                const unsigned char *range = bytes + default_offset + 4u + range_index * 4u;
                const uint32_t first = be24(range);
                const uint32_t last = first + range[3];
                if (!unicode_scalar(first) || !unicode_scalar(last) ||
                    (first <= 0xdfffu && last >= 0xd800u) || (range_index != 0u && first <= previous_end))
                    return 0;
                previous_end = last;
            }
        }
        if (nondefault_offset != 0u) {
            uint32_t mappings;
            uint32_t map_index;
            uint32_t previous_codepoint = 0u;
            if (nondefault_offset < data_start || !has_range(length, nondefault_offset, 4u))
                return 0;
            mappings = be32(bytes + nondefault_offset);
            if (mappings > (length - nondefault_offset - 4u) / 5u)
                return 0;
            for (map_index = 0u; map_index < mappings; ++map_index) {
                const unsigned char *mapping = bytes + nondefault_offset + 4u + map_index * 5u;
                const uint32_t codepoint = be24(mapping);
                if (!unicode_scalar(codepoint) || (map_index != 0u && codepoint <= previous_codepoint))
                    return 0;
                previous_codepoint = codepoint;
            }
        }
    }
    return 1;
}

int fe_sfnt_cmap_validate(const SfntDirectory *directory, uint32_t offset, uint32_t table_length,
                           uint16_t *out_format)
{
    const unsigned char *bytes = directory->bytes;
    const uint32_t length = table_length;
    const uint16_t format = be16(bytes + offset);

    if (format == 14u) {
        if (!valid_cmap14(bytes + offset, length))
            return 0;
    } else if (format == 0u) {
        if (length < 262u || be16(bytes + offset + 2u) < 262u ||
            !has_range(length, 0u, be16(bytes + offset + 2u)))
            return 0;
    } else if (format == 2u) {
        uint32_t subheader_count = 1u;
        uint32_t index;
        uint32_t subheaders_end;
        if (length < 518u || be16(bytes + offset + 2u) < 518u ||
            !has_range(length, 0u, be16(bytes + offset + 2u)))
            return 0;
        for (index = 0u; index < 256u; ++index) {
            const uint32_t key = be16(bytes + offset + 6u + index * 2u);
            if ((key & 7u) != 0u)
                return 0;
            if (key / 8u + 1u > subheader_count)
                subheader_count = key / 8u + 1u;
        }
        if (subheader_count > (be16(bytes + offset + 2u) - 518u) / 8u)
            return 0;
        subheaders_end = 518u + subheader_count * 8u;
        for (index = 0u; index < subheader_count; ++index) {
            const unsigned char *subheader = bytes + offset + 518u + index * 8u;
            const uint32_t first = be16(subheader);
            const uint32_t entries = be16(subheader + 2u);
            const uint32_t range_position = 518u + index * 8u + 6u;
            const uint32_t range = be16(subheader + 6u);
            const uint32_t glyph_start = range_position + range;
            if (first > 0xffu || entries > 0x100u - first ||
                (entries != 0u && (glyph_start < subheaders_end ||
                                   !has_range(be16(bytes + offset + 2u), glyph_start, entries * 2u))))
                return 0;
        }
    } else if (format == 4u) {
        uint32_t subtable_length;
        uint16_t segment_count_x2;
        uint32_t segments;
        uint32_t index;
        uint32_t previous_end = 0u;
        if (length < 16u)
            return 0;
        subtable_length = be16(bytes + offset + 2u);
        segment_count_x2 = be16(bytes + offset + 6u);
        segments = (uint32_t)segment_count_x2 / 2u;
        if (segments == 0u || (segment_count_x2 & 1u) != 0u || !has_range(length, 0u, subtable_length) ||
            subtable_length < 16u || segments > (subtable_length - 16u) / 8u)
            return 0;
        for (index = 0u; index < segments; ++index) {
            const uint32_t end = be16(bytes + offset + 14u + index * 2u);
            const uint32_t start = be16(bytes + offset + 16u + segments * 2u + index * 2u);
            if (start > end || (index != 0u && end < previous_end))
                return 0;
            previous_end = end;
        }
        if (previous_end != 0xffffu)
            return 0;
    } else if (format == 6u) {
        uint32_t subtable_length;
        uint32_t first;
        uint32_t entries;
        if (length < 10u)
            return 0;
        subtable_length = be16(bytes + offset + 2u);
        first = be16(bytes + offset + 6u);
        entries = be16(bytes + offset + 8u);
        if (!has_range(length, 0u, subtable_length) || subtable_length < 10u ||
            entries > (subtable_length - 10u) / 2u || entries > 0x10000u - first)
            return 0;
    } else if (format == 8u) {
        uint32_t subtable_length;
        uint32_t groups;
        uint32_t index;
        uint32_t previous_end = 0u;
        if (length < 8208u || be16(bytes + offset + 2u) != 0u)
            return 0;
        subtable_length = be32(bytes + offset + 4u);
        groups = be32(bytes + offset + 8204u);
        if (!has_range(length, 0u, subtable_length) || subtable_length < 8208u ||
            groups > FE_SFNT_CMAP_GROUP_LIMIT || groups > (subtable_length - 8208u) / 12u)
            return 0;
        for (index = 0u; index < groups; ++index) {
            const unsigned char *group = bytes + offset + 8208u + index * 12u;
            const uint32_t first = be32(group);
            const uint32_t last = be32(group + 4u);
            const uint32_t first_glyph = be32(group + 8u);
            const int first_bmp = first <= 0xffffu;
            const int last_bmp = last <= 0xffffu;
            if (first > last || first_bmp != last_bmp || first_glyph > 0xffffu ||
                last - first > 0xffffu - first_glyph ||
                (!first_bmp &&
                 ((first >> 16) < 0xd800u || (first >> 16) > 0xdbffu || (first & 0xffffu) < 0xdc00u ||
                  (first & 0xffffu) > 0xdfffu || (last >> 16) < 0xd800u || (last >> 16) > 0xdbffu ||
                  (last & 0xffffu) < 0xdc00u || (last & 0xffffu) > 0xdfffu)) ||
                (index != 0u && first <= previous_end))
                return 0;
            previous_end = last;
        }
    } else if (format == 10u) {
        uint32_t subtable_length;
        uint32_t first;
        uint32_t entries;
        if (length < 20u)
            return 0;
        subtable_length = be32(bytes + offset + 4u);
        first = be32(bytes + offset + 12u);
        entries = be32(bytes + offset + 16u);
        if (!has_range(length, 0u, subtable_length) || subtable_length < 20u || first > 0x10ffffu ||
            entries > (subtable_length - 20u) / 2u || entries > 0x110000u - first)
            return 0;
    } else if (format == 12u || format == 13u) {
        uint32_t subtable_length;
        uint32_t groups;
        uint32_t index;
        uint32_t previous_end = 0u;
        if (length < 16u)
            return 0;
        subtable_length = be32(bytes + offset + 4u);
        groups = be32(bytes + offset + 12u);
        if (!has_range(length, 0u, subtable_length) || subtable_length < 16u ||
            groups > FE_SFNT_CMAP_GROUP_LIMIT || groups > (subtable_length - 16u) / 12u)
            return 0;
        for (index = 0u; index < groups; ++index) {
            const unsigned char *group = bytes + offset + 16u + index * 12u;
            const uint32_t first = be32(group);
            const uint32_t last = be32(group + 4u);
            if (first > last || last > 0x10ffffu || (index != 0u && first <= previous_end))
                return 0;
            previous_end = last;
        }
    } else {
        return 0;
    }

    *out_format = format;
    return 1;
}

int fe_sfnt_cmap_glyph_for_variation(const SfntDirectory *directory, const SfntFontInfo *info,
                                      uint32_t codepoint, uint32_t selector, uint16_t *out_glyph)
{
    const unsigned char *bytes;
    uint32_t record_count;
    uint32_t low;
    uint32_t high;

    if (directory == 0 || info == 0 || out_glyph == 0 || directory->bytes == 0 ||
        info->cmap_variation_offset > directory->byte_count ||
        info->cmap_variation_length > directory->byte_count - info->cmap_variation_offset ||
        info->cmap_variation_length < 10u)
        return 0;
    bytes = directory->bytes + info->cmap_variation_offset;
    record_count = be32(bytes + 6u);
    low = 0u;
    high = record_count;
    while (low < high) {
        const uint32_t middle = low + (high - low) / 2u;
        const unsigned char *record = bytes + 10u + middle * 11u;
        const uint32_t current_selector = be24(record);
        if (selector < current_selector)
            high = middle;
        else if (selector > current_selector)
            low = middle + 1u;
        else {
            const uint32_t offset = be32(record + 7u);
            uint32_t count;
            uint32_t map_low;
            uint32_t map_high;
            if (offset == 0u || !has_range(info->cmap_variation_length, offset, 4u))
                return 0;
            count = be32(bytes + offset);
            map_low = 0u;
            map_high = count;
            while (map_low < map_high) {
                const uint32_t map_middle = map_low + (map_high - map_low) / 2u;
                const unsigned char *mapping = bytes + offset + 4u + map_middle * 5u;
                const uint32_t current_codepoint = be24(mapping);
                if (codepoint < current_codepoint)
                    map_high = map_middle;
                else if (codepoint > current_codepoint)
                    map_low = map_middle + 1u;
                else {
                    const uint16_t glyph = be16(mapping + 3u);
                    if (glyph >= info->glyph_count)
                        return 0;
                    *out_glyph = glyph;
                    return 1;
                }
            }
            return 0;
        }
    }
    return 0;
}

int fe_sfnt_cmap_glyph_for_encoded(const SfntDirectory *directory, const SfntFontInfo *info,
                                   uint32_t codepoint, uint16_t *out_glyph);

int fe_sfnt_cmap_glyph_for_codepoint(const SfntDirectory *directory, const SfntFontInfo *info,
                                      uint32_t codepoint, uint16_t *out_glyph)
{
    if (directory == 0 || info == 0 || out_glyph == 0 || directory->bytes == 0 ||
        info->cmap_offset > directory->byte_count ||
        info->cmap_length > directory->byte_count - info->cmap_offset)
        return 0;
    if (info->cmap_iso != 0u) {
        const uint32_t limit = info->cmap_iso == 1u ? 0x7fu : info->cmap_iso == 3u ? 0xffu : 0x10ffffu;
        if (codepoint > limit) {
            *out_glyph = 0u;
            return 1;
        }
    }
    if (info->cmap_custom) {
        uint32_t encoded = 0xffffffffu;
        uint32_t byte;
        if (codepoint < 0x80u || (codepoint >= 0xa0u && codepoint <= 0xffu))
            encoded = codepoint;
        else {
            /* The Windows NT compatibility cmap overlays Windows ANSI values. */
            for (byte = 0x80u; byte <= 0x9fu; ++byte) {
                if (font_engine_windows_fnt_codepoint(0u, 0u, byte) == codepoint) {
                    encoded = byte;
                    break;
                }
            }
        }
        if (encoded > 0xffu) {
            *out_glyph = 0u;
            return 1;
        }
        codepoint = encoded;
    }
    if (info->cmap_windows_codepage != 0u) {
        uint32_t encoded = fe_sfnt_legacy_encode(info->cmap_windows_codepage, codepoint);
        if (encoded > 0xffffu) {
            *out_glyph = 0u;
            return 1;
        }
        codepoint = encoded;
    }
    if (info->cmap_mac) {
        const uint32_t encoding = info->cmap_mac_encoding;
        const int cjk = fe_sfnt_mac_cjk_encoding(encoding);
        uint32_t encoded = cjk ? fe_sfnt_mac_cjk_encode(encoding, codepoint)
            : encoding == 0u ? font_engine_mac_roman_byte(codepoint)
                             : font_engine_mac_script_byte(encoding, codepoint, 0);
        if (encoded > (cjk ? 0xffffu : 0xffu)) {
            *out_glyph = 0u;
            return 1;
        }
        codepoint = encoded;
    }
    return fe_sfnt_cmap_glyph_for_encoded(directory, info, codepoint, out_glyph);
}

int fe_sfnt_cmap_glyph_for_encoded(const SfntDirectory *directory, const SfntFontInfo *info,
                                  uint32_t codepoint, uint16_t *out_glyph)
{
    const unsigned char *bytes = directory->bytes + info->cmap_offset;
    uint32_t glyph = 0u;
    if (info->cmap_format == 0u && codepoint <= 0xffu) {
        glyph = bytes[6u + codepoint];
    } else if (info->cmap_format == 2u && codepoint <= 0xffffu) {
        const uint32_t high_byte = codepoint >> 8;
        const uint32_t low_byte = codepoint & 0xffu;
        const uint32_t key = be16(bytes + 6u + high_byte * 2u);
        if (high_byte == 0u || key != 0u) {
            const uint32_t subheader_index = high_byte == 0u ? 0u : key / 8u;
            const unsigned char *subheader = bytes + 518u + subheader_index * 8u;
            const uint32_t first = be16(subheader);
            const uint32_t entries = be16(subheader + 2u);
            if (low_byte >= first && low_byte - first < entries) {
                const uint32_t range_position = 518u + subheader_index * 8u + 6u;
                const uint32_t glyph_position =
                    range_position + be16(subheader + 6u) + (low_byte - first) * 2u;
                glyph = be16(directory->bytes + info->cmap_offset + glyph_position);
                if (glyph != 0u)
                    glyph = (glyph + (uint32_t)bes16(subheader + 4u)) & 0xffffu;
            }
        }
    } else if (info->cmap_format == 8u && codepoint <= 0x10ffffu) {
        uint32_t encoded = codepoint;
        const unsigned char *bitmap = bytes + 12u;
        if (codepoint > 0xffffu) {
            const uint32_t scalar = codepoint - 0x10000u;
            const uint32_t high = 0xd800u + (scalar >> 10);
            const uint32_t low = 0xdc00u + (scalar & 0x3ffu);
            if ((bitmap[high / 8u] & (unsigned char)(0x80u >> (high & 7u))) == 0u)
                return 1;
            encoded = (high << 16) | low;
        }
        {
            uint32_t low = 0u;
            uint32_t high = be32(bytes + 8204u);
            while (low < high) {
                const uint32_t middle = low + (high - low) / 2u;
                const unsigned char *group = bytes + 8208u + middle * 12u;
                const uint32_t first = be32(group);
                const uint32_t last = be32(group + 4u);
                if (encoded < first)
                    high = middle;
                else if (encoded > last)
                    low = middle + 1u;
                else {
                    glyph = be32(group + 8u) + encoded - first;
                    break;
                }
            }
        }
    } else if (info->cmap_format == 10u && codepoint <= 0x10ffffu) {
        const uint32_t first = be32(bytes + 12u);
        const uint32_t count = be32(bytes + 16u);
        if (codepoint >= first && codepoint - first < count)
            glyph = be16(bytes + 20u + (codepoint - first) * 2u);
    } else if (info->cmap_format == 12u || info->cmap_format == 13u) {
        uint32_t low = 0u;
        uint32_t high = be32(bytes + 12u);
        while (low < high) {
            const uint32_t middle = low + (high - low) / 2u;
            const unsigned char *group = bytes + 16u + middle * 12u;
            const uint32_t first = be32(group);
            const uint32_t last = be32(group + 4u);
            if (codepoint < first)
                high = middle;
            else if (codepoint > last)
                low = middle + 1u;
            else {
                glyph = be32(group + 8u);
                if (info->cmap_format == 12u)
                    glyph += codepoint - first;
                break;
            }
        }
    } else if (info->cmap_format == 6u && codepoint <= 0xffffu) {
        const uint32_t first = be16(bytes + 6u);
        const uint32_t count = be16(bytes + 8u);
        if (codepoint >= first && codepoint - first < count) {
            glyph = be16(bytes + 10u + (codepoint - first) * 2u);
        }
    } else if (info->cmap_format == 4u && codepoint <= 0xffffu) {
        const uint32_t segments = (uint32_t)be16(bytes + 6u) / 2u;
        const uint32_t end_codes = info->cmap_offset + 14u;
        const uint32_t start_codes = end_codes + segments * 2u + 2u;
        const uint32_t deltas = start_codes + segments * 2u;
        const uint32_t ranges = deltas + segments * 2u;
        uint32_t low = 0u;
        uint32_t high = segments;
        while (low < high) {
            const uint32_t middle = low + (high - low) / 2u;
            const uint32_t end = be16(directory->bytes + end_codes + middle * 2u);
            if (codepoint > end)
                low = middle + 1u;
            else
                high = middle;
        }
        if (low < segments && codepoint >= be16(directory->bytes + start_codes + low * 2u)) {
            const uint32_t range_position = ranges + low * 2u;
            const uint16_t range = be16(directory->bytes + range_position);
            if (range == 0u)
                glyph = (codepoint + (uint32_t)bes16(directory->bytes + deltas + low * 2u)) & 0xffffu;
            else {
                const uint32_t glyph_offset =
                    range_position + range +
                    (codepoint - be16(directory->bytes + start_codes + low * 2u)) * 2u;
                if (glyph_offset <= info->cmap_offset + info->cmap_length &&
                    info->cmap_offset + info->cmap_length - glyph_offset >= 2u) {
                    glyph = be16(directory->bytes + glyph_offset);
                    if (glyph != 0u)
                        glyph = (glyph + (uint32_t)bes16(directory->bytes + deltas + low * 2u)) & 0xffffu;
                }
            }
        }
    } else {
        /* A valid subtable can omit a scalar outside its encoding range. */
        if ((info->cmap_format == 0u && codepoint > 0xffu) ||
            ((info->cmap_format == 2u || info->cmap_format == 4u || info->cmap_format == 6u) &&
             codepoint > 0xffffu)) {
            *out_glyph = 0u;
            return 1;
        }
        return 0;
    }
    if (glyph >= info->glyph_count)
        glyph = 0u;
    /* Windows symbol fonts commonly encode byte values at U+F000..U+F0FF. */
    if (glyph == 0u && info->cmap_symbol && codepoint < 0x100u)
        return fe_sfnt_cmap_glyph_for_encoded(directory, info, codepoint + 0xf000u, out_glyph);
    *out_glyph = (uint16_t)glyph;
    return 1;
}
