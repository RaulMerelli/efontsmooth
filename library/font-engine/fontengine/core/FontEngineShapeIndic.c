#include "fontengine/core/FontEngineShapeIndic.h"
#include "fontengine/core/FontEngineUnicodeBidi.h"
#include "fontengine/core/FontEngineUnicodeMark.h"

#include <stdlib.h>
#include <string.h>

static int consonant(uint32_t c)
{
    return (c >= 0x0915u && c <= 0x0939u) || (c >= 0x0958u && c <= 0x095fu) ||
           (c >= 0x0978u && c <= 0x097fu) || (c >= 0x0995u && c <= 0x09b9u) ||
           (c >= 0x09dcu && c <= 0x09dfu) || c == 0x09ceu || c == 0x09f0u || c == 0x09f1u ||
           (c >= 0x0a15u && c <= 0x0a39u) || (c >= 0x0a59u && c <= 0x0a5eu) ||
           (c >= 0x0a95u && c <= 0x0ab9u) || c == 0x0af9u || (c >= 0x0b15u && c <= 0x0b39u) ||
           (c >= 0x0b5cu && c <= 0x0b5fu) || c == 0x0b71u || (c >= 0x0b95u && c <= 0x0bb9u) ||
           (c >= 0x0c15u && c <= 0x0c39u) || (c >= 0x0c58u && c <= 0x0c5au) ||
           (c >= 0x0c95u && c <= 0x0cb9u) || c == 0x0cdeu || (c >= 0x0d15u && c <= 0x0d3au) ||
           (c >= 0x0d54u && c <= 0x0d56u) || (c >= 0x0d7au && c <= 0x0d7fu);
}

static int sign(uint32_t c)
{
    return (c >= 0x0900u && c <= 0x0903u) || (c >= 0x093au && c <= 0x093cu) ||
           (c >= 0x093eu && c <= 0x094fu) || (c >= 0x0951u && c <= 0x0957u) ||
           (c >= 0x0962u && c <= 0x0963u) || (c >= 0x0981u && c <= 0x0983u) || c == 0x09bcu ||
           (c >= 0x09beu && c <= 0x09cdu) || c == 0x09d7u || (c >= 0x09e2u && c <= 0x09e3u) || c == 0x09fcu ||
           (c >= 0x0a81u && c <= 0x0a83u) || c == 0x0abcu || (c >= 0x0abeu && c <= 0x0acdu) || c == 0x0ad7u ||
           (c >= 0x0ae2u && c <= 0x0ae3u) || (c >= 0x0a01u && c <= 0x0a03u) || c == 0x0a3cu ||
           (c >= 0x0a3eu && c <= 0x0a4du) || c == 0x0a51u || (c >= 0x0a70u && c <= 0x0a71u) ||
           (c >= 0x0b01u && c <= 0x0b03u) || c == 0x0b3cu || (c >= 0x0b3eu && c <= 0x0b4du) || c == 0x0b56u ||
           c == 0x0b57u || (c >= 0x0b62u && c <= 0x0b63u) || (c >= 0x0b82u && c <= 0x0b82u) ||
           (c >= 0x0bbeu && c <= 0x0bcdu) || c == 0x0bd7u || (c >= 0x0c00u && c <= 0x0c04u) ||
           (c >= 0x0c3eu && c <= 0x0c4du) || c == 0x0c55u || c == 0x0c56u || c == 0x0c80u ||
           (c >= 0x0c62u && c <= 0x0c63u) || (c >= 0x0c81u && c <= 0x0c83u) ||
           (c >= 0x0cbeu && c <= 0x0ccdu) || c == 0x0cd5u || c == 0x0cd6u || (c >= 0x0ce2u && c <= 0x0ce3u) ||
           (c >= 0x0d00u && c <= 0x0d03u) || (c >= 0x0d3bu && c <= 0x0d4du) || c == 0x0d04u || c == 0x0d57u ||
           (c >= 0x0d62u && c <= 0x0d63u);
}

static int independent_vowel(uint32_t c)
{
    return (c >= 0x0904u && c <= 0x0914u) || (c >= 0x0985u && c <= 0x0994u) ||
           (c >= 0x0a85u && c <= 0x0a94u) || (c >= 0x0a05u && c <= 0x0a14u) ||
           (c >= 0x0b05u && c <= 0x0b14u) || (c >= 0x0b85u && c <= 0x0b94u) ||
           (c >= 0x0c05u && c <= 0x0c14u) || (c >= 0x0c85u && c <= 0x0c94u) ||
           (c >= 0x0d05u && c <= 0x0d14u) || (c >= 0x0d5fu && c <= 0x0d61u);
}

static int virama(uint32_t c)
{
    return c == 0x094du || c == 0x09cdu || c == 0x0a4du || c == 0x0acdu || c == 0x0b4du || c == 0x0bcdu ||
           c == 0x0c4du || c == 0x0ccdu || c == 0x0d4du;
}

static int prebase_vowel(uint32_t c)
{
    return c == 0x093fu || c == 0x094eu || c == 0x09bfu || c == 0x09c7u || c == 0x09c8u || c == 0x0abfu ||
           c == 0x0a3fu || c == 0x0b47u || (c >= 0x0bc6u && c <= 0x0bc8u) || (c >= 0x0d46u && c <= 0x0d48u);
}

static int reph_candidate(uint32_t c, uint32_t following)
{
    if (c == 0x0c30u) /* Telugu uses an explicit Ra + virama + ZWJ. */
        return following == 0x200du;
    return (c == 0x0930u || c == 0x09b0u || c == 0x0a30u || c == 0x0ab0u || c == 0x0b30u || c == 0x0bb0u ||
            c == 0x0cb0u) &&
           following != 0x200cu && following != 0x200du;
}

static uint32_t syllable_end(const uint32_t *text, uint32_t length, uint32_t start)
{
    uint32_t i = start + 1u;
    if (text[start] == 0x0d4eu && i < length && (consonant(text[i]) || independent_vowel(text[i])))
        ++i;
    if (!consonant(text[start]) && !independent_vowel(text[start]) && text[start] != 0x25ccu &&
        text[start] != 0x09fcu && text[start] != 0x0d4eu)
        return i;
    /* A dotted circle inserted for a broken Malayalam repha is its base. */
    if (text[start] == 0x25ccu && i < length && text[i] == 0x0d4eu)
        ++i;
    while (i < length && sign(text[i])) {
        uint32_t previous = text[i++];
        if (virama(previous) && i < length && text[i] == 0x200du) {
            ++i;
            /* In Telugu and Kannada a joiner ends the consonant sequence.
               Initial Ra is the exception: it can form an explicit repha. */
            if (text[start] >= 0x0c00u && text[start] <= 0x0cffu &&
                !(i == start + 3u && (text[start] == 0x0c30u || text[start] == 0x0cb0u)))
                return i;
        }
        if (virama(previous) && i < length && consonant(text[i])) {
            ++i;
            continue;
        }
        if (virama(previous) && i < length && text[i] == 0x200cu)
            ++i;
    }
    return i;
}

static void move_glyph(FontEngineGlyph *glyphs, uint32_t from, uint32_t to)
{
    FontEngineGlyph value = glyphs[from];
    if (from > to)
        memmove(glyphs + to + 1u, glyphs + to, (size_t)(from - to) * sizeof(*glyphs));
    else if (from < to)
        memmove(glyphs + from, glyphs + from + 1u, (size_t)(to - from) * sizeof(*glyphs));
    glyphs[to] = value;
}

static void reorder_tamil_prebase(const uint32_t *text, uint32_t start, uint32_t end,
                                  FontEngineGlyph *glyphs, uint32_t count)
{
    uint32_t i, base = start, matra = count;
    if (count < 3u)
        return;
    /* A Tamil conjunct can retain explicit viramas. Place the left matra
       immediately before the final base after the half forms have run. */
    for (i = start + 1u; i < end; ++i)
        if (consonant(text[i]))
            base = i;
    if (base == start)
        return;
    for (i = 0u; i < count; ++i) {
        uint32_t pos = glyphs[i].cluster_start;
        if (prebase_vowel(text[pos]))
            matra = i;
        if (pos <= base && glyphs[i].cluster_length > base - pos) {
            if (matra < i && matra + 1u < i)
                move_glyph(glyphs, matra, i - 1u);
            return;
        }
    }
}

/* Bengali and Oriya may retain a halant before the final base. Put the
   prebase matra immediately before that base, after half-form substitution. */
static void reorder_eastern_matra(const uint32_t *text, uint32_t start, uint32_t end,
                                  FontEngineGlyph *glyphs, uint32_t count)
{
    uint32_t i, base = start, matra = count, base_glyph = count;
    for (i = start + 1u; i < end; ++i)
        if (consonant(text[i]))
            base = i;
    if (base == start)
        return;
    for (i = 0u; i < count; ++i) {
        uint32_t pos = glyphs[i].cluster_start, c = text[pos];
        if (c == 0x09c7u || c == 0x09c8u || c == 0x0b3fu)
            matra = i;
        if (pos <= base && glyphs[i].cluster_length > base - pos)
            base_glyph = i;
    }
    if (matra < count && base_glyph < count && matra != base_glyph) {
        uint32_t target = matra;
        if (text[base] >= 0x0b00u && text[base] <= 0x0b7fu && text[glyphs[matra].cluster_start] == 0x0b3fu)
            target = base_glyph;
        else {
            /* A ligated halant no longer controls the matra position. */
            for (i = 0u; i < base_glyph; ++i) {
                uint32_t pos = glyphs[i].cluster_start;
                if (pos + 1u < end && virama(text[pos]) && text[pos + 1u] == 0x09afu &&
                    glyphs[i].cluster_length >= 2u) {
                    target = i - (matra < i ? 1u : 0u);
                    break;
                }
                if (virama(text[pos]) && glyphs[i].cluster_length == 1u) {
                    uint32_t next = i + 1u;
                    if (next < base_glyph && text[glyphs[next].cluster_start] == 0x200cu)
                        ++next;
                    target = next - (matra < next ? 1u : 0u);
                }
            }
        }
        if (matra != target)
            move_glyph(glyphs, matra, target);
    }
}

/* Malayalam encodes repha before the base. Unlike a Ra + virama sequence,
   the encoded mark is already a glyph and needs no rphf substitution. */
static void reorder_malayalam_repha(const uint32_t *text, uint32_t start, uint32_t end,
                                    FontEngineGlyph *glyphs, uint32_t count)
{
    uint32_t i, base = start, repha = count, target = count;
    if (text[start] == 0x25ccu && start + 1u < end && text[start + 1u] == 0x0d4eu) {
        /* In a broken syllable the repha follows any halant on the circle. */
        for (i = 0u; i < count; ++i) {
            uint32_t pos = glyphs[i].cluster_start;
            if (pos == start + 1u)
                repha = i;
            if (pos == start + 2u && virama(text[pos]))
                target = i;
        }
        if (repha < target && target < count)
            move_glyph(glyphs, repha, target);
        return;
    }
    if (text[start] != 0x0d4eu)
        return;
    for (i = start + 1u; i < end; ++i)
        if (consonant(text[i]) || independent_vowel(text[i]))
            base = i;
    if (base == start)
        return;
    for (i = 0u; i < count; ++i) {
        uint32_t pos = glyphs[i].cluster_start;
        if (pos == start)
            repha = i;
        if (pos <= base && glyphs[i].cluster_length > base - pos)
            target = i;
    }
    if (repha < count && target < count && repha < target)
        move_glyph(glyphs, repha, target);
}

static int indic_word_start(const uint32_t *text, uint32_t start)
{
    uint32_t c;
    FontEngineBidiClass bidi;
    if (start == 0u)
        return 1;
    c = text[start - 1u];
    if (c < 0x80u)
        return !((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'));
    if (font_engine_unicode_mark_class(c) != 0 || c == 0x200cu || c == 0x200du)
        return 0;
    bidi = font_engine_unicode_bidi_class(c);
    return bidi != FONT_ENGINE_BIDI_L && bidi != FONT_ENGINE_BIDI_R &&
           bidi != FONT_ENGINE_BIDI_AL;
}

static int southern_matra(uint32_t c)
{
    return (c >= 0x0c3eu && c <= 0x0c42u) || (c >= 0x0c46u && c <= 0x0c4cu) || c == 0x0c56u ||
           (c >= 0x0c62u && c <= 0x0c63u) || (c >= 0x0cbeu && c <= 0x0cc2u) ||
           (c >= 0x0cc6u && c <= 0x0cccu) || (c >= 0x0ce2u && c <= 0x0ce3u);
}

static void reorder_southern_matra(const uint32_t *text, uint32_t start, FontEngineGlyph *glyphs,
                                   uint32_t count, int reph)
{
    uint32_t i, target = reph ? 3u : 1u;
    for (i = target; i < count; ++i) {
        uint32_t pos = glyphs[i].cluster_start;
        if (pos <= start || !southern_matra(text[pos]))
            continue;
        if (i != target)
            move_glyph(glyphs, i, target);
        ++target;
    }
}

static FontEngineStatus shape_syllable(const SfntGsubPlan *plan, const uint32_t *text, uint32_t start,
                                          uint32_t end, FontEngineGlyph *glyphs, uint32_t *count,
                                          uint32_t capacity)
{
    static const uint32_t basic[] = {0x6e756b74u, 0x616b686eu, 0x72706866u, 0x726b7266u,
                                     0x70726566u, 0x626c7766u, 0x61627666u, 0x68616c66u,
                                     0x70737466u, 0x76617475u, 0x636a6374u};
    static const uint32_t after[] = {0x70726573u, 0x61627673u, 0x626c7773u, 0x70737473u, 0x68616c6eu};
    uint32_t i, feature, reph = 0u, prebase = 0xffffffffu, southern_base = start;
    int southern = text[start] >= 0x0c00u && text[start] <= 0x0cffu &&
                   !(text[start] == 0x0cb0u && start + 2u < end && text[start + 2u] == 0x200du);
    FontEngineStatus status;
    if (*count == 0u || (!consonant(text[start]) && !independent_vowel(text[start]) &&
                         text[start] != 0x25ccu && text[start] != 0x09fcu && text[start] != 0x0d4eu))
        return FONT_ENGINE_OK;
    if (text[start] >= 0x0c00u && text[start] <= 0x0cffu) {
        status = font_engine_southern_base(plan, text, start, end, glyphs, *count, &southern_base);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    for (i = 1u; i < *count; ++i)
        if (prebase_vowel(text[glyphs[i].cluster_start])) {
            prebase = i;
            break;
        }
    if (end - start >= 3u && virama(text[start + 1u]) && reph_candidate(text[start], text[start + 2u]) &&
        (consonant(text[start + 2u]) || (text[start + 2u] == 0x200du && end - start >= 4u)))
        reph = 1u;
    if (prebase != 0xffffffffu) {
        uint32_t target = reph ? 2u : 0u;
        if (prebase > target)
            move_glyph(glyphs, prebase, target);
    }
    if ((text[start] >= 0x0c00u && text[start] <= 0x0cffu) ||
        (text[start] == 0x25ccu && start + 1u < end && text[start + 1u] >= 0x0c00u &&
         text[start + 1u] <= 0x0cffu))
        reorder_southern_matra(text, start, glyphs, *count, reph != 0u);
    if (*count >= 3u && text[start] == 0x0cb0u && end - start >= 4u && text[start + 1u] == 0x0ccdu &&
        text[start + 2u] == 0x200du)
        move_glyph(glyphs, 2u, 1u);
    for (feature = 0u; feature < sizeof(basic) / sizeof(basic[0]); ++feature) {
        if (basic[feature] == 0x72706866u) {
            uint32_t previous, original;
            if (!reph)
                continue;
            previous = *count;
            original = glyphs[0].glyph_id;
            status = fe_sfnt_gsub_apply_feature_at(plan, basic[feature], glyphs, count, capacity, 0u);
            if (status != FONT_ENGINE_OK)
                return status;
            reph = *count < previous || glyphs[0].glyph_id != original;
        } else if (basic[feature] == 0x68616c66u) {
            for (i = 0u; i < *count; ++i) {
                uint32_t pos = glyphs[i].cluster_start;
                uint32_t next = pos + 2u;
                int explicit_half =
                    next < end && text[next] == 0x200du && text[pos] >= 0x0c80u && text[pos] <= 0x0cffu;
                if (next < end && text[next] == 0x200du)
                    ++next;
                if ((reph && pos == start && text[start] == 0x0c30u) ||
                    (southern && pos >= southern_base && !explicit_half) || !consonant(text[pos]) ||
                    pos + 1u >= end || !virama(text[pos + 1u]) ||
                    (!explicit_half && (next >= end || !consonant(text[next]))))
                    continue;
                /* Bengali YA is a postbase form, not a half consonant. */
                if (text[pos + 1u] == 0x09cdu && text[next] == 0x09afu)
                    continue;
                status = fe_sfnt_gsub_apply_feature_at(plan, basic[feature], glyphs, count, capacity, i);
                if (status != FONT_ENGINE_OK)
                    return status;
            }
        } else if (southern && (basic[feature] == 0x626c7766u || basic[feature] == 0x76617475u ||
                                basic[feature] == 0x70737466u)) {
            status = font_engine_southern_below(plan, basic[feature], text, southern_base, end, glyphs,
                                                    count, capacity);
            if (status != FONT_ENGINE_OK)
                return status;
        } else {
            status = fe_sfnt_gsub_apply_feature(plan, basic[feature], glyphs, count, capacity);
            if (status != FONT_ENGINE_OK)
                return status;
        }
    }
    if (text[start] >= 0x0b80u && text[start] <= 0x0bffu)
        reorder_tamil_prebase(text, start, end, glyphs, *count);
    if (text[start] >= 0x0d00u && text[start] <= 0x0d7fu) {
        for (i = 1u; i < *count; ++i) {
            uint32_t pos = glyphs[i].cluster_start;
            if (pos > start && pos + 1u < end && text[pos] == 0x0d4du && text[pos + 1u] == 0x0d30u &&
                glyphs[i].cluster_length >= 2u) {
                move_glyph(glyphs, i, 0u);
                break;
            }
        }
    }
    if (reph && *count > 1u) {
        uint32_t target = 1u;
        int base_seen = 0;
        while (target < *count) {
            uint32_t c = text[glyphs[target].cluster_start];
            if (southern && (text[start] == 0x0cb0u || text[start] == 0x0c30u)
                    ? (c >= (text[start] & ~0x7fu) && c <= (text[start] & ~0x7fu) + 3u)
                : text[start] == 0x0bb0u || text[start] == 0x0cb0u || text[start] == 0x0c30u
                    ? (base_seen && ((virama(c) && glyphs[target].cluster_length >= 2u) ||
                                     ((c & 0x7fu) <= 3u && (c & ~0x7fu) == (text[start] & ~0x7fu))))
                : text[start] == 0x0b30u || text[start] == 0x0d4eu ? (base_seen && sign(c) && !virama(c))
                : text[start] == 0x09b0u ? (base_seen && sign(c) && c != 0x09bcu && c != 0x09cdu &&
                                            !(c >= 0x09c1u && c <= 0x09c4u))
                : text[start] == 0x0ab0u ? (base_seen && c >= 0x0a81u && c <= 0x0a83u)
                                         : (c >= 0x0900u && c <= 0x0903u))
                break;
            if (consonant(c))
                base_seen = 1;
            ++target;
        }
        move_glyph(glyphs, 0u, target - 1u);
    }
    if (text[start] >= 0x0980u && text[start] <= 0x09ffu) {
        /* Dependent vowels precede the postbase YA form in the final glyph order. */
        for (i = 1u; i < *count; ++i) {
            uint32_t pos = glyphs[i].cluster_start, j = i + 1u;
            if (pos + 1u >= end || text[pos] != 0x09cdu || text[pos + 1u] != 0x09afu ||
                glyphs[i].cluster_length < 2u)
                continue;
            while (j < *count) {
                uint32_t c = text[glyphs[j].cluster_start];
                if (c < 0x09c1u || c > 0x09c4u)
                    break;
                move_glyph(glyphs, j, i);
                ++i;
                ++j;
            }
        }
    }
    if ((text[start] >= 0x0980u && text[start] <= 0x09ffu) ||
        (text[start] >= 0x0b00u && text[start] <= 0x0b7fu))
        reorder_eastern_matra(text, start, end, glyphs, *count);
    if (text[start] == 0x0d4eu || text[start] == 0x25ccu)
        reorder_malayalam_repha(text, start, end, glyphs, *count);
    if (*count != 0u && text[glyphs[0].cluster_start] >= 0x09c7u &&
        text[glyphs[0].cluster_start] <= 0x09c8u && indic_word_start(text, start)) {
        status = fe_sfnt_gsub_apply_feature_at(plan, 0x696e6974u, glyphs, count, capacity, 0u);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    for (feature = 0u; feature < sizeof(after) / sizeof(after[0]); ++feature) {
        status = fe_sfnt_gsub_apply_feature(plan, after[feature], glyphs, count, capacity);
        if (status != FONT_ENGINE_OK)
            return status;
    }
    return FONT_ENGINE_OK;
}

static FontEngineStatus hide_joiners(const FontEngineSfntView *view, const uint32_t *text,
                                        FontEngineGlyph *glyphs, uint32_t count)
{
    const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    uint32_t i, space = 0u;
    double advance;
    int have_space = 0;
    for (i = 0u; i < count; ++i) {
        uint32_t c = text[glyphs[i].cluster_start];
        if (c == 0x200cu || c == 0x200du) {
            if (!have_space) {
                FontEngineStatus status = reader->glyph(view, 0x20u, &space, &advance);
                if (status != FONT_ENGINE_OK)
                    return status;
                have_space = 1;
            }
            glyphs[i].glyph_id = space;
        }
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shape_indic(const SfntGsubPlan *plan, const uint32_t *text,
                                                uint32_t length, FontEngineGlyph *glyphs, uint32_t *count,
                                                uint32_t capacity)
{
    uint32_t start = 0u, index = 0u;
    FontEngineGlyph *scratch;
    if (*count == 0u)
        return FONT_ENGINE_OK;
    if ((size_t)capacity > (size_t)-1 / sizeof(*scratch))
        return FONT_ENGINE_OUT_OF_MEMORY;
    scratch = (FontEngineGlyph *)malloc((size_t)capacity * sizeof(*scratch));
    if (scratch == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    while (start < length && index < *count) {
        uint32_t end = syllable_end(text, length, start), last = index, local, available;
        FontEngineStatus status;
        while (last < *count && glyphs[last].cluster_start < end)
            ++last;
        local = last - index;
        if (local == 0u) {
            free(scratch);
            return FONT_ENGINE_INVALID_FONT;
        }
        available = capacity - (*count - local);
        memcpy(scratch, glyphs + index, (size_t)local * sizeof(*scratch));
        status = shape_syllable(plan, text, start, end, scratch, &local, available);
        if (status != FONT_ENGINE_OK) {
            if (status == FONT_ENGINE_BUFFER_TOO_SMALL)
                *count = *count - (last - index) + local;
            free(scratch);
            return status;
        }
        if (local != last - index) {
            memmove(glyphs + index + local, glyphs + last, (size_t)(*count - last) * sizeof(*glyphs));
            *count = *count - (last - index) + local;
        }
        memcpy(glyphs + index, scratch, (size_t)local * sizeof(*scratch));
        index += local;
        start = end;
    }
    free(scratch);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_indic_finish(const FontEngineSfntView *view, const uint32_t *text,
                                                 uint32_t length, FontEngineGlyph *glyphs, uint32_t count)
{
    uint32_t start = 0u, index = 0u;
    FontEngineStatus status = hide_joiners(view, text, glyphs, count);
    if (status != FONT_ENGINE_OK)
        return status;
    while (start < length && index < count) {
        uint32_t end = syllable_end(text, length, start), last = index, i;
        int reordered = 0;
        while (last < count && glyphs[last].cluster_start < end) {
            if (last > index && glyphs[last].cluster_start < glyphs[last - 1u].cluster_start)
                reordered = 1;
            ++last;
        }
        if (reordered)
            for (i = index; i < last; ++i) {
                glyphs[i].cluster_start = start;
                glyphs[i].cluster_length = end - start;
            }
        index = last;
        start = end;
    }
    return FONT_ENGINE_OK;
}
