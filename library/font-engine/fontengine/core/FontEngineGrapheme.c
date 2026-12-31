#include "fontengine/core/FontEngineGrapheme.h"
#include "fontengine/core/FontEngineGraphemeRanges.h"

typedef enum GraphemeClass {
    FE_GRAPHEME_OTHER,
    FE_GRAPHEME_CR,
    FE_GRAPHEME_LF,
    FE_GRAPHEME_CONTROL,
    FE_GRAPHEME_EXTEND,
    FE_GRAPHEME_ZWJ,
    FE_GRAPHEME_REGIONAL_INDICATOR,
    FE_GRAPHEME_PREPEND,
    FE_GRAPHEME_SPACING_MARK,
    FE_GRAPHEME_L,
    FE_GRAPHEME_V,
    FE_GRAPHEME_T,
    FE_GRAPHEME_LV,
    FE_GRAPHEME_LVT
} GraphemeClass;

typedef struct GraphemeState {
    GraphemeClass previous;
    uint32_t regional_indicator_count;
    int extended_pictographic_extend_suffix;
    int previous_zwj_after_extended_pictographic;
    int indic_consonant_suffix;
    int indic_linker_seen;
    int initialized;
} GraphemeState;

static int range_contains(const FontEngineGraphemeRange *ranges, uint32_t count, uint32_t value)
{
    uint32_t low = 0u, high = count;

    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        if (value < ranges[middle].first)
            high = middle;
        else if (ranges[middle].last < value)
            low = middle + 1u;
        else
            return 1;
    }
    return 0;
}

static GraphemeClass grapheme_class(uint32_t codepoint)
{
    if (codepoint == 0x000du)
        return FE_GRAPHEME_CR;
    if (codepoint == 0x000au)
        return FE_GRAPHEME_LF;
    if ((codepoint >= 0x1100u && codepoint <= 0x115fu) || (codepoint >= 0xa960u && codepoint <= 0xa97cu))
        return FE_GRAPHEME_L;
    if ((codepoint >= 0x1160u && codepoint <= 0x11a7u) || (codepoint >= 0xd7b0u && codepoint <= 0xd7c6u))
        return FE_GRAPHEME_V;
    if ((codepoint >= 0x11a8u && codepoint <= 0x11ffu) || (codepoint >= 0xd7cbu && codepoint <= 0xd7fbu))
        return FE_GRAPHEME_T;
    if (codepoint >= 0xac00u && codepoint <= 0xd7a3u)
        return (codepoint - 0xac00u) % 28u == 0u ? FE_GRAPHEME_LV : FE_GRAPHEME_LVT;
    if (range_contains(fe_grapheme_control, fe_grapheme_control_count, codepoint))
        return FE_GRAPHEME_CONTROL;
    if (range_contains(fe_grapheme_extend, fe_grapheme_extend_count, codepoint))
        return FE_GRAPHEME_EXTEND;
    if (range_contains(fe_grapheme_zwj, fe_grapheme_zwj_count, codepoint))
        return FE_GRAPHEME_ZWJ;
    if (range_contains(fe_grapheme_regional_indicator, fe_grapheme_regional_indicator_count, codepoint))
        return FE_GRAPHEME_REGIONAL_INDICATOR;
    if (range_contains(fe_grapheme_prepend, fe_grapheme_prepend_count, codepoint))
        return FE_GRAPHEME_PREPEND;
    if (range_contains(fe_grapheme_spacing_mark, fe_grapheme_spacing_mark_count, codepoint))
        return FE_GRAPHEME_SPACING_MARK;
    return FE_GRAPHEME_OTHER;
}

static int has_boundary(const GraphemeState *state, uint32_t codepoint, GraphemeClass after)
{
    const GraphemeClass before = state->previous;

    if (before == FE_GRAPHEME_CR && after == FE_GRAPHEME_LF)
        return 0;
    if (before == FE_GRAPHEME_CR || before == FE_GRAPHEME_LF || before == FE_GRAPHEME_CONTROL ||
        after == FE_GRAPHEME_CR || after == FE_GRAPHEME_LF || after == FE_GRAPHEME_CONTROL)
        return 1;
    if (after == FE_GRAPHEME_EXTEND || after == FE_GRAPHEME_ZWJ || after == FE_GRAPHEME_SPACING_MARK ||
        before == FE_GRAPHEME_PREPEND)
        return 0;
    if (before == FE_GRAPHEME_L && (after == FE_GRAPHEME_L || after == FE_GRAPHEME_V ||
                                     after == FE_GRAPHEME_LV || after == FE_GRAPHEME_LVT))
        return 0;
    if ((before == FE_GRAPHEME_LV || before == FE_GRAPHEME_V) &&
        (after == FE_GRAPHEME_V || after == FE_GRAPHEME_T))
        return 0;
    if ((before == FE_GRAPHEME_LVT || before == FE_GRAPHEME_T) && after == FE_GRAPHEME_T)
        return 0;
    if (range_contains(fe_grapheme_incb_consonant, fe_grapheme_incb_consonant_count, codepoint) &&
        state->indic_consonant_suffix && state->indic_linker_seen)
        return 0;
    if (range_contains(fe_grapheme_extended_pictographic, fe_grapheme_extended_pictographic_count,
                       codepoint) &&
        state->previous_zwj_after_extended_pictographic)
        return 0;
    if (after == FE_GRAPHEME_REGIONAL_INDICATOR && before == FE_GRAPHEME_REGIONAL_INDICATOR &&
        state->regional_indicator_count % 2u != 0u)
        return 0;
    return 1;
}

static void update_state(GraphemeState *state, uint32_t codepoint, GraphemeClass current)
{
    const int is_extended_pictographic = range_contains(fe_grapheme_extended_pictographic,
                                                        fe_grapheme_extended_pictographic_count, codepoint);
    const int is_incb_consonant =
        range_contains(fe_grapheme_incb_consonant, fe_grapheme_incb_consonant_count, codepoint);
    const int is_incb_extend =
        range_contains(fe_grapheme_incb_extend, fe_grapheme_incb_extend_count, codepoint);
    const int is_incb_linker =
        range_contains(fe_grapheme_incb_linker, fe_grapheme_incb_linker_count, codepoint);

    state->previous_zwj_after_extended_pictographic =
        current == FE_GRAPHEME_ZWJ && state->extended_pictographic_extend_suffix;
    if (is_extended_pictographic)
        state->extended_pictographic_extend_suffix = 1;
    else if (current != FE_GRAPHEME_EXTEND)
        state->extended_pictographic_extend_suffix = 0;

    if (current == FE_GRAPHEME_REGIONAL_INDICATOR)
        ++state->regional_indicator_count;
    else
        state->regional_indicator_count = 0u;

    if (is_incb_consonant) {
        state->indic_consonant_suffix = 1;
        state->indic_linker_seen = 0;
    } else if ((is_incb_extend || is_incb_linker) && state->indic_consonant_suffix) {
        if (is_incb_linker)
            state->indic_linker_seen = 1;
    } else {
        state->indic_consonant_suffix = 0;
        state->indic_linker_seen = 0;
    }
    state->previous = current;
    state->initialized = 1;
}

static int valid_scalar(uint32_t value)
{
    return value <= 0x10ffffu && !(value >= 0xd800u && value <= 0xdfffu);
}

static uint32_t collect_boundaries(const uint32_t *text, uint32_t text_length, uint32_t *boundaries,
                                   int validate)
{
    GraphemeState state = {FE_GRAPHEME_OTHER, 0u, 0, 0, 0, 0, 0};
    uint32_t index, count = 1u;

    if (boundaries != 0)
        boundaries[0] = 0u;
    for (index = 0u; index < text_length; ++index) {
        const uint32_t codepoint = text[index];
        const GraphemeClass current = grapheme_class(codepoint);

        if (validate && !valid_scalar(codepoint))
            return 0u;
        if (state.initialized && has_boundary(&state, codepoint, current)) {
            if (boundaries != 0)
                boundaries[count] = index;
            ++count;
        }
        update_state(&state, codepoint, current);
    }
    if (text_length != 0u) {
        if (boundaries != 0)
            boundaries[count] = text_length;
        ++count;
    }
    return count;
}

FontEngineStatus font_engine_grapheme_boundaries(const uint32_t *text, uint32_t text_length,
                                                        uint32_t *boundaries, uint32_t capacity,
                                                        uint32_t *out_boundary_count)
{
    uint32_t count;

    if (out_boundary_count == 0 || (text_length != 0u && text == 0) || (boundaries == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_boundary_count = 0u;
    if (text_length == 0xffffffffu)
        return FONT_ENGINE_OUT_OF_MEMORY;
    count = collect_boundaries(text, text_length, 0, 1);
    if (count == 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_boundary_count = count;
    if (boundaries == 0 || capacity < count)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    count = collect_boundaries(text, text_length, boundaries, 0);
    *out_boundary_count = count;
    return FONT_ENGINE_OK;
}
