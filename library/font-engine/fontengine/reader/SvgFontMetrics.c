#include "fontengine/reader/SvgFontReaderInternal.h"
#include "fontengine/abi/FontEngineSvgMetricsAbi.h"

#include <stdlib.h>
#include <stddef.h>
#include <string.h>

static unsigned char ascii_lower(unsigned char c);

static int descriptor_word(const unsigned char *text, uint32_t length, const char *word)
{
    uint32_t i;
    if (strlen(word) != length)
        return 0;
    for (i = 0u; i < length; ++i)
        if (ascii_lower(text[i]) != (unsigned char)word[i])
            return 0;
    return 1;
}

static int descriptor(const SvgXmlToken *token, const char *name, const char *const *words, uint32_t count,
                      uint32_t fallback, int allow_all, uint32_t *mask)
{
    const SvgXmlAttribute *attribute = fe_svg_xml_attribute(token, name);
    unsigned char *text;
    uint32_t length, start = 0u, result = 0u;
    if (attribute == 0) {
        *mask = fallback;
        return 1;
    }
    text = fe_svg_xml_decode(attribute->value.bytes, attribute->value.length, &length);
    if (text == 0)
        return 0;
    while (start < length) {
        uint32_t end = start, left, right, i;
        while (end < length && text[end] != ',')
            ++end;
        left = start;
        right = end;
        while (left < right && text[left] <= 32u)
            ++left;
        while (right > left && text[right - 1u] <= 32u)
            --right;
        if (allow_all && descriptor_word(text + left, right - left, "all"))
            result |= (1u << count) - 1u;
        else {
            for (i = 0u; i < count; ++i)
                if (descriptor_word(text + left, right - left, words[i]))
                    break;
            if (i == count) {
                free(text);
                return 0;
            }
            result |= 1u << i;
        }
        if (end < length && end + 1u == length) {
            free(text);
            return 0;
        }
        start = end + 1u;
    }
    free(text);
    if (result == 0u)
        return 0;
    *mask = result;
    return 1;
}

int fe_svg_font_descriptors(FontEngineSvgFontView *view, const SvgXmlToken *token)
{
    static const char *const styles[] = {"normal", "italic", "oblique"};
    static const char *const variants[] = {"normal", "small-caps"};
    static const char *const widths[] = {"ultra-condensed", "extra-condensed", "condensed",
                                         "semi-condensed",  "normal",          "semi-expanded",
                                         "expanded",        "extra-expanded",  "ultra-expanded"};
    const SvgXmlAttribute *a;
    /* CSS permits normal and bold as aliases for 400 and 700. */
    if (!descriptor(token, "font-style", styles, 3u, 7u, 1, &view->style_mask) ||
        !descriptor(token, "font-variant", variants, 2u, 1u, 0, &view->variant_mask) ||
        !descriptor(token, "font-stretch", widths, 9u, 16u, 1, &view->width_mask))
        return 0;
    a = fe_svg_xml_attribute(token, "font-weight");
    if (a == 0) {
        view->weight_mask = 511u;
        return 1;
    }
    {
        static const char *const weight_words[] = {"100", "200", "300", "400",    "500", "600",
                                                   "700", "800", "900", "normal", "bold"};
        uint32_t mask;
        if (!descriptor(token, "font-weight", weight_words, 11u, 511u, 1, &mask))
            return 0;
        if (mask & (1u << 9))
            mask |= 1u << 3;
        if (mask & (1u << 10))
            mask |= 1u << 6;
        view->weight_mask = mask & 511u;
    }
    return view->weight_mask != 0u;
}

static FontEngineStatus svg_variants(const FontEngineSvgFontView *view, uint32_t *variants)
{
    if (view == 0 || variants == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *variants = view->variant_mask;
    return FONT_ENGINE_OK;
}

static FontEngineStatus svg_sizes(const FontEngineSvgFontView *view, const double **sizes, uint32_t *count)
{
    if (view == 0 || sizes == 0 || count == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *sizes = view->font_sizes;
    *count = view->font_size_count;
    return FONT_ENGINE_OK;
}

static FontEngineStatus svg_descriptors(const FontEngineSvgFontView *view, uint32_t *styles,
                                           uint32_t *weights, uint32_t *widths)
{
    if (view == 0 || styles == 0 || weights == 0 || widths == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *styles = view->style_mask;
    *weights = view->weight_mask;
    *widths = view->width_mask;
    return FONT_ENGINE_OK;
}

static unsigned char ascii_lower(unsigned char c)
{
    return c >= 'A' && c <= 'Z' ? (unsigned char)(c + ('a' - 'A')) : c;
}

static int language_matches(const SvgStoredGlyph *glyph, const char *language, uint32_t length)
{
    uint32_t start = 0u;
    if (glyph->languages == 0)
        return 1;
    if (language == 0 || length == 0u)
        return 0;
    while (start < glyph->languages_length) {
        uint32_t end = start, i;
        while (end < glyph->languages_length && glyph->languages[end] != ',')
            ++end;
        while (start < end && (glyph->languages[start] == ' ' || glyph->languages[start] == '\t' ||
                               glyph->languages[start] == '\r' || glyph->languages[start] == '\n'))
            ++start;
        i = end;
        while (i > start && (glyph->languages[i - 1u] == ' ' || glyph->languages[i - 1u] == '\t' ||
                             glyph->languages[i - 1u] == '\r' || glyph->languages[i - 1u] == '\n'))
            --i;
        /* SVG 1.1 permits xml:lang to be a prefix of a listed language tag. */
        if (length <= i - start && i > start &&
            (length == i - start || glyph->languages[start + length] == '-')) {
            uint32_t j;
            for (j = 0u; j < length; ++j)
                if (ascii_lower(glyph->languages[start + j]) != ascii_lower((unsigned char)language[j]))
                    break;
            if (j == length)
                return 1;
        }
        start = end + 1u;
    }
    return 0;
}

static FontEngineStatus find_oriented(const FontEngineSvgFontView *view, const unsigned char *text,
                                         uint32_t length, int vertical, const char *language,
                                         uint32_t language_length, uint32_t arabic_form, uint32_t *out_index)
{
    uint32_t low = 0u, high;
    if (view == 0 || text == 0 || length == 0u || out_index == 0 || (language_length != 0u && language == 0))
        return FONT_ENGINE_INVALID_ARGUMENT;
    high = view->unicode_index_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        const SvgGlyphIndexEntry *entry = &view->unicode_index[middle];
        uint32_t common = length < entry->unicode_length ? length : entry->unicode_length;
        int comparison = memcmp(entry->unicode, text, common);
        if (comparison < 0 || (comparison == 0 && entry->unicode_length < length))
            low = middle + 1u;
        else
            high = middle;
    }
    while (low < view->unicode_index_count) {
        const SvgGlyphIndexEntry *entry = &view->unicode_index[low++];
        unsigned int orientation = view->glyphs[entry->glyph_index].orientation;
        if (entry->unicode_length != length || memcmp(entry->unicode, text, length) != 0)
            break;
        if ((orientation == 0u || orientation == (unsigned int)(vertical ? 'v' : 'h')) &&
            (view->glyphs[entry->glyph_index].arabic_form == 0u ||
             view->glyphs[entry->glyph_index].arabic_form == arabic_form) &&
            language_matches(&view->glyphs[entry->glyph_index], language, language_length)) {
            *out_index = entry->glyph_index;
            return FONT_ENGINE_OK;
        }
    }
    return FONT_ENGINE_NOT_FOUND;
}

static FontEngineStatus svg_metrics(const FontEngineSvgFontView *view, uint32_t index, double *hx,
                                       double *hy, double *advance, double *vx, double *vy)
{
    double local_advance, local_x, local_y;
    unsigned int flags;
    if (view == 0 || hx == 0 || hy == 0 || advance == 0 || vx == 0 || vy == 0 ||
        (index != 0xffffffffu && index >= view->glyph_count))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (index == 0xffffffffu) {
        local_advance = view->missing_vertical_advance;
        local_x = view->missing_vertical_origin_x;
        local_y = view->missing_vertical_origin_y;
        flags = view->missing_vertical_flags;
    } else {
        const SvgStoredGlyph *glyph = &view->glyphs[index];
        local_advance = glyph->vertical_advance;
        local_x = glyph->vertical_origin_x;
        local_y = glyph->vertical_origin_y;
        flags = glyph->vertical_flags;
    }
    *hx = view->horizontal_origin_x;
    *hy = view->horizontal_origin_y;
    *advance = (flags & SVG_VERTICAL_ADVANCE)                  ? local_advance
               : (view->vertical_flags & SVG_VERTICAL_ADVANCE) ? view->vertical_advance
                                                               : view->units_per_em;
    *vx = (flags & SVG_VERTICAL_X)                  ? local_x
          : (view->vertical_flags & SVG_VERTICAL_X) ? view->vertical_origin_x
                                                    : view->default_advance / 2.0;
    *vy = (flags & SVG_VERTICAL_Y)                  ? local_y
          : (view->vertical_flags & SVG_VERTICAL_Y) ? view->vertical_origin_y
                                                    : view->ascent;
    return FONT_ENGINE_OK;
}

static FontEngineStatus svg_face_metrics(const FontEngineSvgFontView *view, FontEngineMetrics *out)
{
    if (view == 0 || out == 0 || out->struct_size < sizeof(*out) ||
        out->version != FONT_ENGINE_ABI_VERSION)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out = view->face_metrics;
    out->struct_size = (uint32_t)sizeof(*out);
    out->version = FONT_ENGINE_ABI_VERSION;
    return FONT_ENGINE_OK;
}

static const FontEngineSvgMetricsAbi metrics_abi = {(uint32_t)sizeof(FontEngineSvgMetricsAbi),
                                                       FONT_ENGINE_SVG_METRICS_ABI_VERSION,
                                                       svg_metrics,
                                                       find_oriented,
                                                       svg_descriptors,
                                                       svg_face_metrics,
                                                       svg_variants,
                                                       svg_sizes};

static const FontEngineSvgMetricsAbi metrics_abi_v6 = {
    (uint32_t)offsetof(FontEngineSvgMetricsAbi, sizes), 6u, svg_metrics, find_oriented,
    svg_descriptors, svg_face_metrics, svg_variants, 0};

static const FontEngineSvgMetricsAbi metrics_abi_v5 = {
    (uint32_t)offsetof(FontEngineSvgMetricsAbi, variants), 5u, svg_metrics, find_oriented,
    svg_descriptors, svg_face_metrics, 0, 0};

const FontEngineSvgMetricsAbi *font_engine_svg_metrics_get_abi(uint32_t version)
{
    if (version == 5u)
        return &metrics_abi_v5;
    if (version == 6u)
        return &metrics_abi_v6;
    return version == FONT_ENGINE_SVG_METRICS_ABI_VERSION ? &metrics_abi : 0;
}
