#include "fontengine/reader/SfntMacCjk.h"
#include "fontengine/reader/FontEngineSfntViewInternal.h"
#include "fontengine/reader/SfntOutline.h"
#include <string.h>

static const SfntMacCjkTable *table_for_encoding(uint32_t encoding)
{
    switch (encoding) {
    case 1u: return &fe_sfnt_mac_japanese;
    case 2u: return &fe_sfnt_mac_chintrad;
    case 3u: return &fe_sfnt_mac_korean;
    case 25u: return &fe_sfnt_mac_chinsimp;
    default: return 0;
    }
}

static uint32_t lookup(const uint32_t *table, uint32_t count, uint32_t key)
{
    uint32_t low = 0u, high = count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        uint32_t entry = table[middle];
        if (key < (entry >> 16))
            high = middle;
        else if (key > (entry >> 16))
            low = middle + 1u;
        else
            return entry & 0xffffu;
    }
    return 0xffffffffu;
}

int fe_sfnt_mac_cjk_encoding(uint32_t encoding)
{
    return table_for_encoding(encoding) != 0;
}

uint32_t fe_sfnt_mac_cjk_encode(uint32_t encoding, uint32_t scalar)
{
    const SfntMacCjkTable *table = table_for_encoding(encoding);
    if (table == 0 || scalar > 0xffffu)
        return 0xffffffffu;
    if (scalar < 0x20u || scalar == 0x7fu)
        return scalar;
    return lookup(table->encode, table->encode_count, scalar);
}

uint32_t fe_sfnt_mac_cjk_decode(uint32_t encoding, uint32_t code, uint16_t *out, uint32_t capacity)
{
    const SfntMacCjkTable *table = table_for_encoding(encoding);
    uint32_t value, count, index;
    if (table == 0 || code > 0xffffu || out == 0 || capacity == 0u)
        return 0u;
    value = lookup(table->decode, table->decode_count, code);
    if (value != 0xffffffffu) {
        out[0] = (uint16_t)value;
        return 1u;
    }
    value = lookup(table->sequences, table->sequence_count, code);
    if (value == 0xffffffffu)
        return 0u;
    count = table->sequence_data[value];
    if (count > capacity)
        return 0u;
    for (index = 0u; index < count; ++index)
        out[index] = (uint16_t)table->sequence_data[value + 1u + index];
    return count;
}

/* Match the longest Unicode sequence beginning at text. The index is sorted
 * by its first scalar and points into the encoded-code table. */
uint32_t fe_sfnt_mac_cjk_sequence(uint32_t encoding, const uint32_t *text, uint32_t length,
                                     uint32_t max_length, uint32_t *consumed)
{
    const SfntMacCjkTable *table = table_for_encoding(encoding);
    uint32_t low = 0u, high, best = 1u, code = 0xffffffffu;
    if (consumed == 0)
        return code;
    *consumed = 1u;
    if (table == 0 || text == 0 || length < 2u || text[0] > 0xffffu || max_length < 2u)
        return code;
    high = table->sequence_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if ((table->sequence_index[middle] >> 16) < text[0])
            low = middle + 1u;
        else
            high = middle;
    }
    for (; low < table->sequence_count; ++low) {
        uint32_t entry = table->sequence_index[low], mapping, offset, count, i;
        if ((entry >> 16) != text[0])
            break;
        mapping = table->sequences[entry & 0xffffu];
        offset = mapping & 0xffffu;
        count = table->sequence_data[offset];
        if (count <= best || count > length || count > max_length)
            continue;
        for (i = 1u; i < count && text[i] == table->sequence_data[offset + 1u + i]; ++i) {}
        if (i == count) {
            best = count;
            code = mapping >> 16;
        }
    }
    if (code != 0xffffffffu)
        *consumed = best;
    return code;
}

int font_engine_sfnt_view_has_mac_cjk(const FontEngineSfntView *view)
{
    return view != 0 && view->info.cmap_mac && fe_sfnt_mac_cjk_encoding(view->info.cmap_mac_encoding);
}

int fe_sfnt_cmap_mac_sequence(const SfntDirectory *directory, const SfntFontInfo *info,
                                 const uint32_t *text, uint32_t length, uint32_t *consumed, uint32_t *glyph)
{
    uint32_t limit = length;
    if (directory == 0 || info == 0 || text == 0 || consumed == 0 || glyph == 0 ||
        !info->cmap_mac || !fe_sfnt_mac_cjk_encoding(info->cmap_mac_encoding))
        return 0;
    while (limit >= 2u) {
        uint16_t id;
        uint32_t count, code = fe_sfnt_mac_cjk_sequence(info->cmap_mac_encoding, text, length, limit, &count);
        if (code == 0xffffffffu)
            return 0;
        if (fe_sfnt_cmap_glyph_for_encoded(directory, info, code, &id) && id != 0u) {
            *consumed = count;
            *glyph = id;
            return 1;
        }
        limit = count - 1u;
    }
    return 0;
}

int font_engine_sfnt_view_mac_sequence(const FontEngineSfntView *view, const uint32_t *text,
                                           uint32_t length, uint32_t *consumed, uint32_t *glyph)
{
    if (view == 0)
        return 0;
    return fe_sfnt_cmap_mac_sequence(&view->directory, &view->info, text, length, consumed, glyph);
}

/* Resolve grapheme and bidi properties using the represented character while
 * retaining the original scalar positions for shaping and cluster reporting. */
void fe_sfnt_cmap_mac_analysis(const SfntDirectory *directory, const SfntFontInfo *info,
                                 const uint32_t *text, uint32_t length, uint32_t *analysis)
{
    uint32_t i = 0u;
    memcpy(analysis, text, (size_t)length * sizeof(*text));
    while (i < length) {
        uint32_t count, glyph, base, j;
        if (!fe_sfnt_cmap_mac_sequence(directory, info, text + i, length - i, &count, &glyph)) {
            ++i;
            continue;
        }
        base = text[i];
        for (j = 0u; j < count; ++j)
            if (text[i + j] < 0xf860u || text[i + j] > 0xf87fu) {
                base = text[i + j];
                break;
            }
        analysis[i] = base;
        for (j = 1u; j < count; ++j)
            analysis[i + j] = 0x0300u;
        i += count;
    }
}

void font_engine_sfnt_view_mac_analysis(const FontEngineSfntView *view, const uint32_t *text,
                                            uint32_t length, uint32_t *analysis)
{
    if (view != 0)
        fe_sfnt_cmap_mac_analysis(&view->directory, &view->info, text, length, analysis);
}
