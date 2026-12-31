#include "fontengine/reader/BmfFontReader.h"
#include "fontengine/reader/BmfFontReaderInternal.h"

FontEngineStatus font_engine_bmf_kerning(const FontEngineBmfView *view, uint32_t left_codepoint,
                                                uint32_t right_codepoint, int32_t *out_adjustment)
{
    uint32_t low = 0u, high;
    if (view == 0 || out_adjustment == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_adjustment = 0;
    high = view->kerning_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        const BmfKerning *pair = &view->kernings[middle];
        if (pair->left < left_codepoint || (pair->left == left_codepoint && pair->right < right_codepoint))
            low = middle + 1u;
        else
            high = middle;
    }
    if (low < view->kerning_count && view->kernings[low].left == left_codepoint &&
        view->kernings[low].right == right_codepoint)
        *out_adjustment = view->kernings[low].adjustment;
    return FONT_ENGINE_OK;
}
