#include "fontengine/reader/SvgFontReaderInternal.h"
#include "fontengine/abi/FontEngineSvgKerningAbi.h"

#include <stdlib.h>
#include <string.h>

static int hex(unsigned char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

static int scalar(const unsigned char *p, uint32_t n, uint32_t *out)
{
    uint32_t i, value, count;
    if (n == 0u)
        return 0;
    if (p[0] < 128u) {
        value = p[0];
        count = 1u;
    } else if ((p[0] & 0xe0u) == 0xc0u) {
        value = p[0] & 31u;
        count = 2u;
    } else if ((p[0] & 0xf0u) == 0xe0u) {
        value = p[0] & 15u;
        count = 3u;
    } else if ((p[0] & 0xf8u) == 0xf0u) {
        value = p[0] & 7u;
        count = 4u;
    } else
        return 0;
    if (count != n)
        return 0;
    for (i = 1u; i < count; ++i) {
        if ((p[i] & 0xc0u) != 0x80u)
            return 0;
        value = (value << 6) | (p[i] & 63u);
    }
    *out = value;
    return value <= 0x10ffffu;
}

static int unicode_range(const unsigned char *p, uint32_t n, uint32_t value)
{
    uint32_t i, low = 0u, high = 0u, digits = 0u;
    int upper = 0, wildcard = 0;
    if (n < 3u || (p[0] != 'U' && p[0] != 'u') || p[1] != '+')
        return 0;
    for (i = 2u; i < n; ++i) {
        int digit = hex(p[i]);
        if (p[i] == '-' && !upper && !wildcard && digits != 0u) {
            upper = 1;
            high = 0u;
            digits = 0u;
            continue;
        }
        if (p[i] == '?' && !upper) {
            wildcard = 1;
            digit = 0;
        } else if (digit < 0 || wildcard)
            return 0;
        if (high > 0x07ffffffu || (!upper && low > 0x07ffffffu))
            return 0;
        if (upper) {
            high = high * 16u + (uint32_t)digit;
        } else {
            low = low * 16u + (uint32_t)digit;
            high = high * 16u + (wildcard ? 15u : (uint32_t)digit);
        }
        ++digits;
    }
    return digits != 0u && low <= high && value >= low && value <= high;
}

static int selector_matches(const unsigned char *list, uint32_t length, const unsigned char *value,
                            uint32_t value_length, int unicode)
{
    uint32_t start = 0u, code;
    if (list == 0 || value == 0 || value_length == 0u)
        return 0;
    while (start < length) {
        uint32_t end = start, left, right;
        while (end < length && list[end] != ',')
            ++end;
        left = start;
        right = end;
        while (left < right && list[left] <= 32u)
            ++left;
        while (right > left && list[right - 1u] <= 32u)
            --right;
        if (unicode) {
            /* A glyph's unicode attribute may contain a sequence, such as a ligature. */
            if ((right - left == value_length && memcmp(list + left, value, value_length) == 0) ||
                (scalar(value, value_length, &code) && unicode_range(list + left, right - left, code)))
                return 1;
        } else if (right - left == value_length && memcmp(list + left, value, value_length) == 0)
            return 1;
        start = end + 1u;
    }
    return 0;
}

static int matches(const SvgKernRule *rule, const SvgStoredGlyph *glyph, uint32_t side)
{
    uint32_t start = 0u;
    int named = 0;
    while (start < glyph->name_length && !named) {
        uint32_t end = start, left, right;
        while (end < glyph->name_length && glyph->name[end] != ',')
            ++end;
        left = start;
        right = end;
        while (left < right && glyph->name[left] <= 32u)
            ++left;
        while (right > left && glyph->name[right - 1u] <= 32u)
            --right;
        named = selector_matches(rule->selectors[side + 2u], rule->lengths[side + 2u], glyph->name + left,
                                 right - left, 0);
        start = end + 1u;
    }
    return selector_matches(rule->selectors[side], rule->lengths[side], glyph->unicode, glyph->unicode_length,
                            1) ||
           named;
}

int fe_svg_font_add_kern(FontEngineSvgFontView *view, const SvgXmlToken *token, int vertical)
{
    static const char *const names[4] = {"u1", "u2", "g1", "g2"};
    const SvgXmlAttribute *k = fe_svg_xml_attribute(token, "k");
    SvgKernRule rule, *grown;
    unsigned char *number;
    uint32_t i, length, pos = 0u;
    memset(&rule, 0, sizeof(rule));
    if (k == 0 || view->kern_count >= 100000u)
        return 0;
    number = fe_svg_xml_decode(k->value.bytes, k->value.length, &length);
    if (number == 0)
        return 0;
    if (!fe_svg_font_parse_number(number, length, &pos, &rule.adjustment, 0)) {
        free(number);
        return 0;
    }
    while (pos < length && number[pos] <= 32u)
        ++pos;
    free(number);
    if (pos != length)
        return 0;
    rule.vertical = vertical;
    for (i = 0u; i < 4u; ++i) {
        const SvgXmlAttribute *a = fe_svg_xml_attribute(token, names[i]);
        if (a != 0) {
            rule.selectors[i] = fe_svg_xml_decode(a->value.bytes, a->value.length, &rule.lengths[i]);
            if (rule.selectors[i] == 0 || rule.lengths[i] == 0u)
                goto fail;
        }
    }
    if ((rule.lengths[0] == 0u && rule.lengths[2] == 0u) || (rule.lengths[1] == 0u && rule.lengths[3] == 0u))
        goto fail;
    if (view->kern_count == view->kern_capacity) {
        uint32_t cap = view->kern_capacity == 0u ? 16u : view->kern_capacity * 2u;
        grown = (SvgKernRule *)realloc(view->kern_rules, (size_t)cap * sizeof(*grown));
        if (grown == 0)
            goto fail;
        view->kern_rules = grown;
        view->kern_capacity = cap;
    }
    view->kern_rules[view->kern_count++] = rule;
    return 1;
fail:
    for (i = 0u; i < 4u; ++i)
        free(rule.selectors[i]);
    return 0;
}

void fe_svg_font_clear_kern(FontEngineSvgFontView *view)
{
    uint32_t i, j;
    for (i = 0u; i < view->kern_count; ++i)
        for (j = 0u; j < 4u; ++j)
            free(view->kern_rules[i].selectors[j]);
    free(view->kern_rules);
}

static FontEngineStatus kern_pair(const FontEngineSvgFontView *view, uint32_t first, uint32_t second,
                                     int vertical, double *out)
{
    uint32_t i;
    if (view == 0 || out == 0 || first >= view->glyph_count || second >= view->glyph_count)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out = 0.0;
    for (i = 0u; i < view->kern_count; ++i) {
        const SvgKernRule *rule = &view->kern_rules[i];
        if (rule->vertical == (vertical != 0) && matches(rule, &view->glyphs[first], 0u) &&
            matches(rule, &view->glyphs[second], 1u)) {
            *out = rule->adjustment;
            break;
        }
    }
    return FONT_ENGINE_OK;
}

static const FontEngineSvgKerningAbi kerning_abi = {(uint32_t)sizeof(FontEngineSvgKerningAbi),
                                                       FONT_ENGINE_SVG_KERNING_ABI_VERSION, kern_pair};

const FontEngineSvgKerningAbi *font_engine_svg_kerning_get_abi(uint32_t version)
{
    return version == FONT_ENGINE_SVG_KERNING_ABI_VERSION ? &kerning_abi : 0;
}
