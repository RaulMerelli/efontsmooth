#include "fontengine/core/FontEngineInternal.h"

#include <stdlib.h>
#include <string.h>

typedef struct AfmName {
    unsigned char name[FONT_ENGINE_READER_NAME_CAPACITY];
    uint32_t length, index;
    double advance;
} AfmName;

static int name_compare(const unsigned char *a, uint32_t na, const unsigned char *b, uint32_t nb)
{
    uint32_t common = na < nb ? na : nb;
    int result = memcmp(a, b, common);
    return result != 0 ? result : na < nb ? -1 : na != nb;
}

static int compare_names(const void *left, const void *right)
{
    const AfmName *a = (const AfmName *)left, *b = (const AfmName *)right;
    int result = name_compare(a->name, a->length, b->name, b->length);
    return result != 0 ? result : a->index < b->index ? -1 : a->index != b->index;
}

static const AfmName *find_name(const AfmName *names, uint32_t count,
                                const unsigned char *name, uint32_t length)
{
    uint32_t low = 0u, high = count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (name_compare(names[middle].name, names[middle].length, name, length) < 0)
            low = middle + 1u;
        else
            high = middle;
    }
    return low < count && name_compare(names[low].name, names[low].length, name, length) == 0
               ? &names[low] : 0;
}

static int compare_pairs(const void *left, const void *right)
{
    const AfmLigaturePair *a = (const AfmLigaturePair *)left;
    const AfmLigaturePair *b = (const AfmLigaturePair *)right;
    if (a->first != b->first)
        return a->first < b->first ? -1 : 1;
    return a->second < b->second ? -1 : a->second != b->second;
}

FontEngineStatus fe_afm_ligatures_prepare(FontEngineFont *font, const FontEngineReaderAbi *reader)
{
    FontEngineAfmInfo info;
    FontEngineAfmGlyphInfo glyph;
    FontEngineAfmLigatureInfo ligature;
    FontEngineStatus status;
    AfmName *names = 0;
    uint32_t index, j, count = 0u;
    memset(&info, 0, sizeof(info));
    info.struct_size = sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->afm_info(font->afm_view, &info);
    if (status != FONT_ENGINE_OK)
        return status;
    for (index = 0u; index < info.glyph_count; ++index) {
        memset(&glyph, 0, sizeof(glyph));
        glyph.struct_size = sizeof(glyph);
        status = reader->afm_glyph_at(font->afm_view, index, &glyph);
        if (status != FONT_ENGINE_OK)
            return status;
        if (glyph.ligature_count > UINT32_MAX - count)
            return FONT_ENGINE_OUT_OF_MEMORY;
        count += glyph.ligature_count;
    }
    if (count == 0u)
        return FONT_ENGINE_OK;
    if (reader->afm_ligature_at == 0 || info.glyph_count > SIZE_MAX / sizeof(*names) ||
        count > SIZE_MAX / sizeof(*font->afm_ligatures))
        return FONT_ENGINE_UNSUPPORTED;
    names = (AfmName *)calloc(info.glyph_count, sizeof(*names));
    font->afm_ligatures = (AfmLigaturePair *)malloc((size_t)count * sizeof(*font->afm_ligatures));
    if (names == 0 || font->afm_ligatures == 0) {
        free(names);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    for (index = 0u; index < info.glyph_count; ++index) {
        memset(&glyph, 0, sizeof(glyph));
        glyph.struct_size = sizeof(glyph);
        status = reader->afm_glyph_at(font->afm_view, index, &glyph);
        if (status != FONT_ENGINE_OK)
            goto done;
        names[index].length = glyph.name_length;
        names[index].index = index;
        names[index].advance = (glyph.metric_flags & FONT_ENGINE_AFM_GLYPH_DIRECTION_0_X) == 0u &&
                               (info.direction_flags[0] & FONT_ENGINE_AFM_DIR_HAS_CHAR_WIDTH) != 0u
                                   ? info.char_width_x[0] : glyph.advance;
        memcpy(names[index].name, glyph.name, glyph.name_length);
    }
    qsort(names, info.glyph_count, sizeof(*names), compare_names);
    for (index = 0u; index < info.glyph_count; ++index) {
        memset(&glyph, 0, sizeof(glyph));
        glyph.struct_size = sizeof(glyph);
        status = reader->afm_glyph_at(font->afm_view, index, &glyph);
        if (status != FONT_ENGINE_OK)
            goto done;
        for (j = 0u; j < glyph.ligature_count; ++j) {
            const AfmName *second, *result;
            AfmLigaturePair *pair;
            memset(&ligature, 0, sizeof(ligature));
            ligature.struct_size = sizeof(ligature);
            status = reader->afm_ligature_at(font->afm_view, index, j, &ligature);
            if (status != FONT_ENGINE_OK)
                goto done;
            second = find_name(names, info.glyph_count, ligature.successor_name, ligature.successor_name_length);
            result = find_name(names, info.glyph_count, ligature.ligature_name, ligature.ligature_name_length);
            if (second == 0 || result == 0)
                continue;
            pair = &font->afm_ligatures[font->afm_ligature_count++];
            pair->first = index;
            pair->second = second->index;
            pair->result = result->index;
            pair->advance = result->advance;
        }
    }
    qsort(font->afm_ligatures, font->afm_ligature_count, sizeof(*font->afm_ligatures), compare_pairs);
done:
    free(names);
    return status;
}

const AfmLigaturePair *fe_afm_ligature_find(const FontEngineFont *font, uint32_t first, uint32_t second)
{
    uint32_t low = 0u, high = font->afm_ligature_count;
    AfmLigaturePair key;
    key.first = first;
    key.second = second;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (compare_pairs(&font->afm_ligatures[middle], &key) < 0)
            low = middle + 1u;
        else
            high = middle;
    }
    return low < font->afm_ligature_count && compare_pairs(&font->afm_ligatures[low], &key) == 0
               ? &font->afm_ligatures[low] : 0;
}
