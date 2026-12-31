#include "fontengine/core/FontEngineShapeIndic.h"

static int consonant(uint32_t c)
{
    return (c >= 0x0c15u && c <= 0x0c39u) || (c >= 0x0c58u && c <= 0x0c5au) ||
           (c >= 0x0c95u && c <= 0x0cb9u) || c == 0x0cdeu;
}

static int halant(uint32_t c)
{
    return c == 0x0c4du || c == 0x0ccdu;
}

static FontEngineStatus substitutes(const SfntGsubPlan *plan, uint32_t feature,
                                       const FontEngineGlyph *pair, int *matched)
{
    FontEngineGlyph scratch[8];
    uint32_t count = 2u;
    FontEngineStatus status;
    scratch[0] = pair[0];
    scratch[1] = pair[1];
    status = fe_sfnt_gsub_apply_feature_at(plan, feature, scratch, &count, 8u, 0u);
    if (status == FONT_ENGINE_BUFFER_TOO_SMALL)
        return status;
    *matched = status == FONT_ENGINE_OK && (count != 2u || scratch[0].glyph_id != pair[0].glyph_id ||
                                                scratch[1].glyph_id != pair[1].glyph_id);
    return status;
}

FontEngineStatus font_engine_southern_base(const SfntGsubPlan *plan, const uint32_t *text,
                                                  uint32_t start, uint32_t end,
                                                  const FontEngineGlyph *glyphs, uint32_t count,
                                                  uint32_t *base)
{
    uint32_t pos = end;
    int seen_below = 0;
    *base = start;
    while (pos > start) {
        uint32_t i, h = count, c = count, feature;
        FontEngineGlyph pair[2];
        int below = 0, post = 0;
        --pos;
        if (text[pos] == 0x200du && pos > start && halant(text[pos - 1u])) {
            /* The consonant before an explicit halant and ZWJ is the base. */
            if (pos >= start + 2u)
                *base = pos - 2u;
            break;
        }
        if (!consonant(text[pos]))
            continue;
        *base = pos;
        if (pos == start || !halant(text[pos - 1u]))
            break;
        for (i = 0u; i < count; ++i) {
            if (glyphs[i].cluster_start == pos - 1u)
                h = i;
            if (glyphs[i].cluster_start == pos)
                c = i;
        }
        if (h == count || c == count)
            break;
        pair[0] = glyphs[h];
        pair[1] = glyphs[c];
        for (feature = 0u; feature < 4u; ++feature) {
            static const uint32_t tags[] = {0x626c7766u, 0x76617475u, 0x70737466u, 0x70726566u};
            int matched;
            FontEngineStatus status = substitutes(plan, tags[feature], pair, &matched);
            if (status != FONT_ENGINE_OK)
                return status;
            if (feature < 2u)
                below |= matched;
            else
                post |= matched;
        }
        if (!below && (!post || seen_below))
            break;
        seen_below |= below;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_southern_below(const SfntGsubPlan *plan, uint32_t feature,
                                                   const uint32_t *text, uint32_t base, uint32_t end,
                                                   FontEngineGlyph *glyphs, uint32_t *count,
                                                   uint32_t capacity)
{
    uint32_t i;
    for (i = 0u; i < *count; ++i) {
        uint32_t pos = glyphs[i].cluster_start;
        FontEngineStatus status;
        if (pos <= base || (!halant(text[pos]) && !consonant(text[pos])))
            continue;
        /* ZWJ requests an explicit form; it must not be skipped by a
           below-base or post-base ligature lookup. */
        if (halant(text[pos]) && pos + 1u < end && text[pos + 1u] == 0x200du)
            continue;
        status = fe_sfnt_gsub_apply_feature_at(plan, feature, glyphs, count, capacity, i);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}
