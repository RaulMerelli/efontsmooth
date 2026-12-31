#include "fontengine/core/FontEngineBidiResolveRuns.h"
#include "fontengine/core/FontEngineUnicodeBidiPairs.h"

#include <stdlib.h>

static int compare_pairs(const void *left, const void *right)
{
    const FontEngineBidiBracketPair *a = (const FontEngineBidiBracketPair *)left;
    const FontEngineBidiBracketPair *b = (const FontEngineBidiBracketPair *)right;
    if (a->open < b->open)
        return -1;
    if (a->open > b->open)
        return 1;
    return 0;
}

static int is_strong(unsigned char bidi_class)
{
    return bidi_class == FONT_ENGINE_BIDI_L || bidi_class == FONT_ENGINE_BIDI_R ||
           bidi_class == FONT_ENGINE_BIDI_AL;
}

static unsigned char strong_direction(unsigned char bidi_class)
{
    if (bidi_class == FONT_ENGINE_BIDI_L)
        return FONT_ENGINE_BIDI_L;
    if (bidi_class == FONT_ENGINE_BIDI_R || bidi_class == FONT_ENGINE_BIDI_AL ||
        bidi_class == FONT_ENGINE_BIDI_EN || bidi_class == FONT_ENGINE_BIDI_AN)
        return FONT_ENGINE_BIDI_R;
    return 0xffu;
}

static int is_neutral(unsigned char bidi_class)
{
    return bidi_class == FONT_ENGINE_BIDI_ON || bidi_class == FONT_ENGINE_BIDI_WS ||
           bidi_class == FONT_ENGINE_BIDI_S;
}

static int is_isolate(unsigned char bidi_class)
{
    return bidi_class == FONT_ENGINE_BIDI_LRI || bidi_class == FONT_ENGINE_BIDI_RLI ||
           bidi_class == FONT_ENGINE_BIDI_FSI || bidi_class == FONT_ENGINE_BIDI_PDI;
}

static uint32_t canonical_bracket(uint32_t codepoint)
{
    return codepoint == 0x3009u ? 0x232au : codepoint;
}

static void resolve_brackets(const uint32_t *text, uint32_t length, unsigned char *classes,
                             const unsigned char *levels, unsigned char sos,
                             FontEngineBidiBracketPair *pairs)
{
    uint32_t stack_open[63], stack_pair[63], stack_count = 0u, pair_count = 0u, index;
    for (index = 0u; index < length; ++index) {
        uint32_t paired;
        int is_open;
        if (classes[index] != FONT_ENGINE_BIDI_ON ||
            !font_engine_unicode_bidi_bracket(text[index], &paired, &is_open))
            continue;
        if (is_open) {
            if (stack_count == 63u) {
                pair_count = 0u;
                break;
            }
            stack_open[stack_count] = index;
            stack_pair[stack_count] = canonical_bracket(paired);
            ++stack_count;
        } else {
            uint32_t cursor = stack_count;
            while (cursor != 0u) {
                --cursor;
                if (stack_pair[cursor] == canonical_bracket(text[index])) {
                    pairs[pair_count].open = stack_open[cursor];
                    pairs[pair_count].close = index;
                    ++pair_count;
                    stack_count = cursor;
                    break;
                }
            }
        }
    }
    qsort(pairs, (size_t)pair_count, sizeof(*pairs), compare_pairs);
    for (index = 0u; index < pair_count; ++index) {
        uint32_t open = pairs[index].open, close = pairs[index].close, at;
        unsigned char embedding = (levels[open] & 1u) != 0u ? FONT_ENGINE_BIDI_R : FONT_ENGINE_BIDI_L;
        unsigned char opposite =
            embedding == FONT_ENGINE_BIDI_L ? FONT_ENGINE_BIDI_R : FONT_ENGINE_BIDI_L;
        unsigned char enclosed = 0xffu, preceding = sos, resolved;
        for (at = open + 1u; at < close; ++at) {
            unsigned char strong = strong_direction(classes[at]);
            if (strong == embedding) {
                enclosed = embedding;
                break;
            }
            if (strong == opposite)
                enclosed = opposite;
        }
        if (enclosed == 0xffu)
            continue;
        resolved = embedding;
        if (enclosed == opposite) {
            at = open;
            while (at != 0u) {
                unsigned char strong;
                --at;
                strong = strong_direction(classes[at]);
                if (strong != 0xffu) {
                    preceding = strong;
                    break;
                }
            }
            if (preceding == opposite)
                resolved = opposite;
        }
        classes[open] = resolved;
        classes[close] = resolved;
        at = open + 1u;
        while (at < length && font_engine_unicode_bidi_class(text[at]) == FONT_ENGINE_BIDI_NSM)
            classes[at++] = resolved;
        at = close + 1u;
        while (at < length && font_engine_unicode_bidi_class(text[at]) == FONT_ENGINE_BIDI_NSM)
            classes[at++] = resolved;
    }
}

void font_engine_bidi_resolve_level_run(const uint32_t *text, uint32_t length, unsigned char *classes,
                                            unsigned char *levels, unsigned char sos, unsigned char eos,
                                            FontEngineBidiBracketPair *pairs)
{
    uint32_t index;
    unsigned char previous = sos, last_strong = sos;
    for (index = 0u; index < length; ++index) {
        if (classes[index] == FONT_ENGINE_BIDI_NSM)
            classes[index] = (is_isolate(previous) ? FONT_ENGINE_BIDI_ON : previous);
        previous = classes[index];
        if (classes[index] == FONT_ENGINE_BIDI_EN && last_strong == FONT_ENGINE_BIDI_AL)
            classes[index] = FONT_ENGINE_BIDI_AN;
        if (is_strong(classes[index]))
            last_strong = classes[index];
    }
    for (index = 0u; index < length; ++index)
        if (classes[index] == FONT_ENGINE_BIDI_AL)
            classes[index] = FONT_ENGINE_BIDI_R;
    for (index = 1u; index + 1u < length; ++index) {
        if (classes[index] == FONT_ENGINE_BIDI_ES && classes[index - 1u] == FONT_ENGINE_BIDI_EN &&
            classes[index + 1u] == FONT_ENGINE_BIDI_EN)
            classes[index] = FONT_ENGINE_BIDI_EN;
        else if (classes[index] == FONT_ENGINE_BIDI_CS && classes[index - 1u] == classes[index + 1u] &&
                 (classes[index - 1u] == FONT_ENGINE_BIDI_EN ||
                  classes[index - 1u] == FONT_ENGINE_BIDI_AN))
            classes[index] = classes[index - 1u];
    }
    index = 0u;
    while (index < length) {
        uint32_t end;
        if (classes[index] != FONT_ENGINE_BIDI_ET) {
            ++index;
            continue;
        }
        end = index + 1u;
        while (end < length && classes[end] == FONT_ENGINE_BIDI_ET)
            ++end;
        if ((index != 0u && classes[index - 1u] == FONT_ENGINE_BIDI_EN) ||
            (end < length && classes[end] == FONT_ENGINE_BIDI_EN))
            while (index < end)
                classes[index++] = FONT_ENGINE_BIDI_EN;
        else
            index = end;
    }
    for (index = 0u; index < length; ++index)
        if (classes[index] == FONT_ENGINE_BIDI_ES || classes[index] == FONT_ENGINE_BIDI_ET ||
            classes[index] == FONT_ENGINE_BIDI_CS)
            classes[index] = FONT_ENGINE_BIDI_ON;
    last_strong = sos;
    for (index = 0u; index < length; ++index) {
        if (classes[index] == FONT_ENGINE_BIDI_EN && last_strong == FONT_ENGINE_BIDI_L)
            classes[index] = FONT_ENGINE_BIDI_L;
        if (classes[index] == FONT_ENGINE_BIDI_L || classes[index] == FONT_ENGINE_BIDI_R)
            last_strong = classes[index];
    }
    resolve_brackets(text, length, classes, levels, sos, pairs);
    index = 0u;
    while (index < length) {
        uint32_t start = index, end;
        unsigned char before, after, resolved;
        if (!is_neutral(classes[index]) && !is_isolate(classes[index])) {
            ++index;
            continue;
        }
        end = index + 1u;
        while (end < length && (is_neutral(classes[end]) || is_isolate(classes[end])))
            ++end;
        before = sos;
        after = eos;
        while (index != 0u) {
            unsigned char strong;
            --index;
            strong = strong_direction(classes[index]);
            if (strong != 0xffu) {
                before = strong;
                ++index;
                break;
            }
        }
        {
            uint32_t look = end;
            while (look < length) {
                unsigned char strong = strong_direction(classes[look]);
                if (strong != 0xffu) {
                    after = strong;
                    break;
                }
                ++look;
            }
        }
        resolved = before == after ? before : (sos & 1u ? FONT_ENGINE_BIDI_R : FONT_ENGINE_BIDI_L);
        while (start < end)
            classes[start++] = resolved;
        index = end;
    }
    for (index = 0u; index < length; ++index) {
        if ((levels[index] & 1u) == 0u) {
            if (classes[index] == FONT_ENGINE_BIDI_R)
                levels[index] = (unsigned char)(levels[index] + 1u);
            else if (classes[index] == FONT_ENGINE_BIDI_EN || classes[index] == FONT_ENGINE_BIDI_AN)
                levels[index] = (unsigned char)(levels[index] + 2u);
        } else if (classes[index] == FONT_ENGINE_BIDI_L || classes[index] == FONT_ENGINE_BIDI_EN ||
                   classes[index] == FONT_ENGINE_BIDI_AN)
            levels[index] = (unsigned char)(levels[index] + 1u);
    }
}
