#include "fontengine/reader/SvgFontReaderInternal.h"

#include <stdlib.h>

static int hex_digit(unsigned char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int parse_range(const unsigned char *p, uint32_t length, SvgUnicodeRange *range)
{
    uint32_t i = 2u, digits = 0u, first = 0u, last = 0u;
    int wildcard = 0;
    if (length < 3u || (p[0] != 'U' && p[0] != 'u') || p[1] != '+')
        return 0;
    while (i < length && p[i] != '-') {
        int digit = hex_digit(p[i]);
        if (++digits > 6u)
            return 0;
        if (p[i] == '?') {
            wildcard = 1;
            digit = 0;
        } else if (digit < 0 || wildcard)
            return 0;
        first = first * 16u + (uint32_t)digit;
        last = last * 16u + (wildcard ? 15u : (uint32_t)digit);
        ++i;
    }
    if (digits == 0u)
        return 0;
    if (i < length) {
        if (wildcard)
            return 0;
        ++i;
        digits = 0u;
        last = 0u;
        while (i < length) {
            int digit = hex_digit(p[i++]);
            if (digit < 0 || ++digits > 6u)
                return 0;
            last = last * 16u + (uint32_t)digit;
        }
        if (digits == 0u)
            return 0;
    }
    if (first > last || last > 0x10ffffu)
        return 0;
    range->first = first;
    range->last = last;
    return 1;
}

static int compare_ranges(const void *left, const void *right)
{
    const SvgUnicodeRange *a = (const SvgUnicodeRange *)left;
    const SvgUnicodeRange *b = (const SvgUnicodeRange *)right;
    return a->first < b->first ? -1 : a->first > b->first ? 1 : 0;
}

int fe_svg_font_unicode_ranges(FontEngineSvgFontView *view, const SvgXmlToken *token)
{
    const SvgXmlAttribute *attribute = fe_svg_xml_attribute(token, "unicode-range");
    unsigned char *text;
    SvgUnicodeRange *ranges;
    uint32_t length, start = 0u, count = 0u, capacity = 1u, merged = 0u, i;
    if (attribute == 0)
        return 1;
    text = fe_svg_xml_decode(attribute->value.bytes, attribute->value.length, &length);
    if (text == 0)
        return 0;
    for (i = 0u; i < length; ++i)
        if (text[i] == ',' && ++capacity > 65536u) {
            free(text);
            return 0;
        }
    ranges = (SvgUnicodeRange *)malloc((size_t)capacity * sizeof(*ranges));
    if (ranges == 0) {
        free(text);
        return 0;
    }
    while (start < length) {
        uint32_t end = start, left, right;
        while (end < length && text[end] != ',') ++end;
        left = start;
        right = end;
        while (left < right && text[left] <= 32u) ++left;
        while (right > left && text[right - 1u] <= 32u) --right;
        if (!parse_range(text + left, right - left, &ranges[count]) || (end < length && end + 1u == length)) {
            free(ranges);
            free(text);
            return 0;
        }
        ++count;
        start = end + 1u;
    }
    free(text);
    if (count == 0u) {
        free(ranges);
        return 0;
    }
    qsort(ranges, count, sizeof(*ranges), compare_ranges);
    for (i = 0u; i < count; ++i) {
        if (merged != 0u && ranges[i].first <= ranges[merged - 1u].last + 1u) {
            if (ranges[i].last > ranges[merged - 1u].last)
                ranges[merged - 1u].last = ranges[i].last;
        } else
            ranges[merged++] = ranges[i];
    }
    view->unicode_ranges = ranges;
    view->unicode_range_count = merged;
    return 1;
}

static int contains(const FontEngineSvgFontView *view, uint32_t scalar)
{
    uint32_t low = 0u, high = view->unicode_range_count;
    while (low < high) {
        uint32_t mid = low + (high - low) / 2u;
        const SvgUnicodeRange *range = &view->unicode_ranges[mid];
        if (scalar < range->first) high = mid;
        else if (scalar > range->last) low = mid + 1u;
        else return 1;
    }
    return 0;
}

int fe_svg_font_glyph_in_range(const FontEngineSvgFontView *view, const unsigned char *text, uint32_t length)
{
    uint32_t pos = 0u;
    if (view->unicode_range_count == 0u)
        return 1;
    while (pos < length) {
        uint32_t scalar, count, minimum, i;
        unsigned char lead = text[pos++];
        if (lead < 0x80u) { scalar = lead; count = 0u; minimum = 0u; }
        else if (lead >= 0xc2u && lead <= 0xdfu) { scalar = lead & 31u; count = 1u; minimum = 0x80u; }
        else if (lead >= 0xe0u && lead <= 0xefu) { scalar = lead & 15u; count = 2u; minimum = 0x800u; }
        else if (lead >= 0xf0u && lead <= 0xf4u) { scalar = lead & 7u; count = 3u; minimum = 0x10000u; }
        else return 0;
        if (count > length - pos)
            return 0;
        for (i = 0u; i < count; ++i) {
            unsigned char next = text[pos++];
            if ((next & 0xc0u) != 0x80u)
                return 0;
            scalar = (scalar << 6) | (next & 63u);
        }
        if (scalar < minimum || scalar > 0x10ffffu || (scalar >= 0xd800u && scalar <= 0xdfffu) ||
            !contains(view, scalar))
            return 0;
    }
    return 1;
}
