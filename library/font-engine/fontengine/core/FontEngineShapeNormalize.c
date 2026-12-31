#include "fontengine/core/FontEngineShapeNormalize.h"
#include "fontengine/core/FontEngineUnicodeMark.h"
#include "fontengine/core/FontEngineUnicodeNormalize.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"

#include <stdlib.h>
#include <string.h>

static int indic_avagraha(uint32_t code)
{
    return code == 0x093du || code == 0x09bdu || code == 0x0abdu || code == 0x0b3du || code == 0x0c3du ||
           code == 0x0cbdu || code == 0x0d3du;
}

static int malayalam_base(uint32_t code)
{
    return (code >= 0x0d05u && code <= 0x0d14u) || (code >= 0x0d15u && code <= 0x0d3au) ||
           (code >= 0x0d54u && code <= 0x0d56u) || (code >= 0x0d5fu && code <= 0x0d61u) ||
           (code >= 0x0d7au && code <= 0x0d7fu);
}

static int is_variation_selector(uint32_t code)
{
    return (code >= 0xfe00u && code <= 0xfe0fu) || (code >= 0xe0100u && code <= 0xe01efu);
}

static int split_matra(uint32_t code)
{
    return code == 0x09cbu || code == 0x09ccu || code == 0x0b48u || code == 0x0b4bu || code == 0x0b4cu ||
           (code >= 0x0bcau && code <= 0x0bccu) || code == 0x0c48u || (code >= 0x0cc0u && code <= 0x0ccbu) ||
           (code >= 0x0d4au && code <= 0x0d4cu);
}

static FontEngineStatus has_glyph(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                     uint32_t code, int *found)
{
    uint32_t glyph;
    double advance;
    FontEngineStatus status = reader->glyph(font->sfnt_view, code, &glyph, &advance);
    *found = status == FONT_ENGINE_OK;
    return status == FONT_ENGINE_NOT_FOUND ? FONT_ENGINE_OK : status;
}

static FontEngineStatus append_scalar(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                         uint32_t code, uint32_t start, uint32_t end, unsigned depth,
                                         FontEngineNormalizedScalar *out, uint32_t capacity,
                                         uint32_t *count)
{
    uint32_t first, second, saved = *count, index;
    int found;
    FontEngineStatus status = has_glyph(font, reader, code, &found);
    if (status != FONT_ENGINE_OK)
        return status;
    /* Bengali O/AU vowel signs have a prebase component even when the font
       contains a glyph for the composed scalar. */
    if ((!found || split_matra(code)) && depth < 8u &&
        font_engine_unicode_decompose(code, &first, &second)) {
        status = append_scalar(font, reader, first, start, end, depth + 1u, out, capacity, count);
        if (status == FONT_ENGINE_OK && second != 0u)
            status = append_scalar(font, reader, second, start, end, depth + 1u, out, capacity, count);
        if (status != FONT_ENGINE_OK)
            return status;
        /* Keep the original .notdef if any part of the decomposition is missing. */
        for (index = saved; index < *count; ++index) {
            status = has_glyph(font, reader, out[index].code, &found);
            if (status != FONT_ENGINE_OK)
                return status;
            if (!found) {
                *count = saved;
                break;
            }
        }
        if (found)
            return FONT_ENGINE_OK;
    }
    if (*count >= capacity)
        return FONT_ENGINE_OUT_OF_MEMORY;
    out[*count].code = code;
    out[*count].start = start;
    out[*count].end = end;
    ++*count;
    return FONT_ENGINE_OK;
}

static void merge_span(FontEngineNormalizedScalar *items, uint32_t first, uint32_t last)
{
    uint32_t i, start = items[first].start, end = items[first].end;
    for (i = first + 1u; i <= last; ++i) {
        if (items[i].start < start)
            start = items[i].start;
        if (items[i].end > end)
            end = items[i].end;
    }
    for (i = first; i <= last; ++i) {
        items[i].start = start;
        items[i].end = end;
    }
}

static int is_thai_lao_above(uint32_t code, uint32_t sara_am)
{
    uint32_t offset = sara_am == 0x0eb3u ? 0x80u : 0u;
    if (code < offset)
        return 0;
    code -= offset;
    return code == 0x0e31u || (code >= 0x0e34u && code <= 0x0e37u) || (code >= 0x0e47u && code <= 0x0e4eu) ||
           (offset != 0u && code == 0x0e3bu);
}

static FontEngineStatus append_sara_am(const FontEngineFont *font, const FontEngineReaderAbi *reader,
                                          uint32_t code, uint32_t index, FontEngineNormalizedScalar *items,
                                          uint32_t capacity, uint32_t *count)
{
    uint32_t nikhahit = code == 0x0e33u ? 0x0e4du : 0x0ecdu;
    uint32_t aa = code - 1u, start = *count;
    int found;
    FontEngineStatus status = has_glyph(font, reader, nikhahit, &found);
    if (status != FONT_ENGINE_OK)
        return status;
    if (found) {
        status = has_glyph(font, reader, aa, &found);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    if (!found)
        return append_scalar(font, reader, code, index, index + 1u, 0u, items, capacity, count);
    if (capacity - *count < 2u)
        return FONT_ENGINE_OUT_OF_MEMORY;
    items[start].code = nikhahit;
    items[start].start = index;
    items[start].end = index + 1u;
    items[start + 1u].code = aa;
    items[start + 1u].start = index;
    items[start + 1u].end = index + 1u;
    *count += 2u;
    /* Only NIKHAHIT derived from SARA AM moves before preceding above marks. */
    while (start != 0u && is_thai_lao_above(items[start - 1u].code, code))
        --start;
    if (start + 2u < *count) {
        FontEngineNormalizedScalar mark = items[*count - 2u];
        memmove(items + start + 1u, items + start, (size_t)(*count - start - 2u) * sizeof(*items));
        items[start] = mark;
    }
    if (start != 0u)
        merge_span(items, start - 1u, *count - 1u);
    return FONT_ENGINE_OK;
}

/* Hebrew fonts commonly compose the consonant with its dot or dagesh before
 * positioning vowels. Reorder the fixed Hebrew classes for shaping only. */
static uint32_t shaping_class(uint32_t code)
{
    static const unsigned char hebrew[17] = {22, 15, 16, 17, 23, 18, 19, 20, 21,
                                             14, 24, 12, 25, 13, 10, 11, 26};
    uint32_t cc = font_engine_unicode_combining_class(code);
    /* Thai vowels U and UU precede PHINTHU in shaping order. */
    if (code == 0x0e38u || code == 0x0e39u)
        return 3u;
    return ((code >= 0x0591u && code <= 0x05c7u) || code == 0xfb1eu) && cc >= 10u && cc <= 26u
               ? hebrew[cc - 10u]
               : cc;
}

static FontEngineStatus order_marks(FontEngineNormalizedScalar *items, uint32_t first, uint32_t end)
{
    uint32_t i;
    int changed = 0;
    if (end - first <= 32u) {
        for (i = first + 1u; i < end; ++i) {
            uint32_t j = i, cc = shaping_class(items[i].code);
            while (j > first && shaping_class(items[j - 1u].code) > cc) {
                FontEngineNormalizedScalar temp = items[j];
                items[j] = items[j - 1u];
                items[j - 1u] = temp;
                --j;
                changed = 1;
            }
        }
    } else {
        uint32_t offsets[256] = {0u}, position = 0u;
        FontEngineNormalizedScalar *sorted;
        if ((size_t)(end - first) > (size_t)-1 / sizeof(*sorted))
            return FONT_ENGINE_OUT_OF_MEMORY;
        sorted = (FontEngineNormalizedScalar *)malloc((size_t)(end - first) * sizeof(*sorted));
        if (sorted == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        for (i = first; i < end; ++i)
            ++offsets[shaping_class(items[i].code)];
        for (i = 0u; i < 256u; ++i) {
            uint32_t n = offsets[i];
            offsets[i] = position;
            position += n;
        }
        for (i = first; i < end; ++i) {
            uint32_t slot = offsets[shaping_class(items[i].code)]++;
            sorted[slot] = items[i];
            if (slot != i - first)
                changed = 1;
        }
        memcpy(items + first, sorted, (size_t)(end - first) * sizeof(*sorted));
        free(sorted);
    }
    /* Hebrew meteg and below marks follow patah/qamats but precede
       sheva/hiriq in this three-mark combination. */
    for (i = first + 2u; i < end; ++i) {
        uint32_t a = shaping_class(items[i - 2u].code);
        uint32_t b = shaping_class(items[i - 1u].code);
        uint32_t c = shaping_class(items[i].code);
        if (items[i - 2u].code >= 0x0591u && items[i - 2u].code <= 0x05c7u && items[i - 1u].code >= 0x0591u &&
            items[i - 1u].code <= 0x05c7u && items[i].code >= 0x0591u && items[i].code <= 0x05c7u &&
            (a == 20u || a == 21u) && (b == 22u || b == 23u) && (c == 25u || c == 220u)) {
            FontEngineNormalizedScalar temp = items[i - 1u];
            items[i - 1u] = items[i];
            items[i] = temp;
            changed = 1;
            break;
        }
    }
    if (changed)
        merge_span(items, first != 0u ? first - 1u : first, end - 1u);
    return FONT_ENGINE_OK;
}

static FontEngineStatus reorder_and_compose(const FontEngineFont *font,
                                               const FontEngineReaderAbi *reader,
                                               FontEngineNormalizedScalar *items, uint32_t *count)
{
    uint32_t i, starter = 0u, last_class = 0u, write = 0u;
    for (i = 0u; i < *count;) {
        uint32_t first, end;
        FontEngineStatus status;
        if (font_engine_unicode_combining_class(items[i].code) == 0u) {
            ++i;
            continue;
        }
        first = i;
        do {
            ++i;
        } while (i < *count && font_engine_unicode_combining_class(items[i].code) != 0u);
        end = i;
        status = order_marks(items, first, end);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    for (i = 0u; i < *count; ++i) {
        uint32_t cc = shaping_class(items[i].code);
        uint32_t composed = 0u;
        if (write != 0u && (last_class < cc || last_class == 0u) &&
            !split_matra(font_engine_unicode_compose(items[starter].code, items[i].code)) &&
            (cc != 0u || font_engine_unicode_mark_class(items[i].code) != 0 ||
             (items[starter].code >= 0x1100u && items[starter].code <= 0xd7a3u) || items[i].code == 0x16d67u))
            composed = font_engine_unicode_compose(items[starter].code, items[i].code);
        if (composed != 0u) {
            int found;
            FontEngineStatus status = has_glyph(font, reader, composed, &found);
            if (status != FONT_ENGINE_OK)
                return status;
            if (found) {
                items[starter].code = composed;
                if (items[i].start < items[starter].start)
                    items[starter].start = items[i].start;
                if (items[i].end > items[starter].end)
                    items[starter].end = items[i].end;
                if (starter + 1u < write) {
                    uint32_t j;
                    for (j = starter + 1u; j < write; ++j) {
                        if (items[j].start < items[starter].start)
                            items[starter].start = items[j].start;
                        if (items[j].end > items[starter].end)
                            items[starter].end = items[j].end;
                    }
                    for (j = starter + 1u; j < write; ++j) {
                        items[j].start = items[starter].start;
                        items[j].end = items[starter].end;
                    }
                }
                continue;
            }
        }
        items[write] = items[i];
        if (cc == 0u)
            starter = write;
        last_class = cc;
        ++write;
    }
    *count = write;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shape_normalize(const FontEngineFont *font, const uint32_t *text,
                                                    uint32_t length, int indic, uint32_t **normalized,
                                                    FontEngineNormalizedScalar **mapping, uint32_t *count)
{
    const FontEngineReaderAbi *reader;
    FontEngineNormalizedScalar *items;
    uint32_t i, capacity, used = 0u, segment_start = 0u, *codes;
    int mac_cjk = font_engine_sfnt_view_has_mac_cjk(font->sfnt_view);
    int needed = 0;
    FontEngineStatus status;
    *normalized = 0;
    *mapping = 0;
    *count = length;
    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    if (reader == 0 || reader->glyph == 0)
        return FONT_ENGINE_UNSUPPORTED;
    for (i = 0u; i < length; ++i) {
        uint32_t code = text[i], first, second;
        int found;
        /* Variation selectors are processed with their preceding scalar by the shaper. */
        if (is_variation_selector(code))
            continue;
        if (code < 0x80u)
            continue;
        if (split_matra(code) || code == 0x0d4eu || code == 0x0e33u || code == 0x0eb3u ||
            font_engine_unicode_combining_class(code) != 0u ||
            (i != 0u && font_engine_unicode_mark_class(code) != 0) ||
            (i != 0u && ((code >= 0x1161u && code <= 0x11c2u) || code == 0x16d67u) &&
             font_engine_unicode_compose(text[i - 1u], code) != 0u))
            needed = 1;
        if (!needed && code >= 0x80u && font_engine_unicode_decompose(code, &first, &second)) {
            status = has_glyph(font, reader, code, &found);
            if (status != FONT_ENGINE_OK)
                return status;
            if (!found)
                needed = 1;
        }
    }
    if (!needed || length == 0u)
        return FONT_ENGINE_OK;
    if (length > (uint32_t)-1 / 4u)
        return FONT_ENGINE_OUT_OF_MEMORY;
    capacity = length * 4u;
    if ((size_t)capacity > (size_t)-1 / sizeof(*items) || (size_t)capacity > (size_t)-1 / sizeof(*codes))
        return FONT_ENGINE_OUT_OF_MEMORY;
    items = (FontEngineNormalizedScalar *)malloc((size_t)capacity * sizeof(*items));
    codes = (uint32_t *)malloc((size_t)capacity * sizeof(*codes));
    if (items == 0 || codes == 0) {
        free(items);
        free(codes);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    for (i = 0u; i < length; ++i) {
        uint32_t consumed, glyph;
        if (mac_cjk && font_engine_sfnt_view_mac_sequence(font->sfnt_view, text + i, length - i,
                                                                &consumed, &glyph)) {
            uint32_t segment_count = used - segment_start, j;
            status = reorder_and_compose(font, reader, items + segment_start, &segment_count);
            if (status != FONT_ENGINE_OK) {
                free(items);
                free(codes);
                return status;
            }
            used = segment_start + segment_count;
            for (j = 0u; j < consumed; ++j) {
                items[used].code = text[i + j];
                items[used].start = i + j;
                items[used].end = i + j + 1u;
                ++used;
            }
            i += consumed - 1u;
            segment_start = used;
            continue;
        }
        if (i + 1u < length && is_variation_selector(text[i + 1u])) {
            items[used].code = text[i];
            items[used].start = i;
            items[used].end = i + 1u;
            ++used;
            continue;
        }
        /* Avagraha is a symbol; a following sign starts a broken syllable.
           Malayalam Dot Reph also needs a base when no letter follows it. */
        if (indic && ((i != 0u && indic_avagraha(text[i - 1u]) &&
                       font_engine_unicode_mark_class(text[i]) != 0) ||
                      (text[i] == 0x0d4eu && (i + 1u == length || !malayalam_base(text[i + 1u]))))) {
            int found;
            status = has_glyph(font, reader, 0x25ccu, &found);
            if (status != FONT_ENGINE_OK) {
                free(items);
                free(codes);
                return status;
            }
            if (found) {
                if (used >= capacity) {
                    free(items);
                    free(codes);
                    return FONT_ENGINE_OUT_OF_MEMORY;
                }
                items[used].code = 0x25ccu;
                items[used].start = i;
                items[used].end = i + 1u;
                ++used;
            }
        }
        if (text[i] == 0x0e33u || text[i] == 0x0eb3u)
            status = append_sara_am(font, reader, text[i], i, items, capacity, &used);
        else
            status = append_scalar(font, reader, text[i], i, i + 1u, 0u, items, capacity, &used);
        if (status != FONT_ENGINE_OK) {
            free(items);
            free(codes);
            return status;
        }
    }
    {
        uint32_t segment_count = used - segment_start;
        status = reorder_and_compose(font, reader, items + segment_start, &segment_count);
        used = segment_start + segment_count;
    }
    if (status != FONT_ENGINE_OK) {
        free(items);
        free(codes);
        return status;
    }
    for (i = 0u; i < used; ++i)
        codes[i] = items[i].code;
    *normalized = codes;
    *mapping = items;
    *count = used;
    return FONT_ENGINE_OK;
}

void font_engine_shape_normalize_clusters(FontEngineGlyph *glyphs, uint32_t count,
                                              const FontEngineNormalizedScalar *mapping, uint32_t length)
{
    uint32_t i;
    for (i = 0u; i < count; ++i) {
        uint32_t j, start = glyphs[i].cluster_start, end, low, high;
        if (start >= length || glyphs[i].cluster_length == 0u || glyphs[i].cluster_length > length - start)
            continue;
        end = start + glyphs[i].cluster_length;
        low = mapping[start].start;
        high = mapping[start].end;
        for (j = start + 1u; j < end; ++j) {
            if (mapping[j].start < low)
                low = mapping[j].start;
            if (mapping[j].end > high)
                high = mapping[j].end;
        }
        glyphs[i].cluster_start = low;
        glyphs[i].cluster_length = high - low;
    }
}
