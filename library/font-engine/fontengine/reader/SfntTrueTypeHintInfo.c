#include "fontengine/reader/SfntTrueTypeHintInfo.h"
#include "fontengine/abi/FontEngineTypes.h"

int32_t fe_sfnt_truetype_hint_get_info(int32_t selector, uint32_t render_flags)
{
    uint32_t requested = (uint32_t)selector;
    uint32_t result = 0u;
    if ((requested & 1u) != 0u)
        result |= 42u;
    if ((requested & 8u) != 0u)
        result |= 1u << 10;
    if ((requested & 16u) != 0u)
        result |= 1u << 11;
    if ((requested & 32u) != 0u &&
        (render_flags & (FONT_ENGINE_RENDER_LCD | FONT_ENGINE_RENDER_CLEARTYPE |
                         FONT_ENGINE_RENDER_MONOCHROME | FONT_ENGINE_RENDER_NO_ANTIALIAS)) == 0u)
        result |= 1u << 12;
    if ((render_flags & (FONT_ENGINE_RENDER_CLEARTYPE | FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING)) != 0u) {
        if ((requested & 64u) != 0u)
            result |= 1u << 13;
        if ((requested & 256u) != 0u && (render_flags & FONT_ENGINE_RENDER_LCD_VERTICAL) == 0u)
            result |= 1u << 15;
        if ((requested & 512u) != 0u && (render_flags & FONT_ENGINE_RENDER_LCD_BGR) != 0u)
            result |= 1u << 16;
        if ((requested & 1024u) != 0u)
            result |= 1u << 17;
        if ((requested & 2048u) != 0u && (render_flags & FE_TT_HINT_LCD_SYMMETRIC) != 0u)
            result |= 1u << 18;
    }
    return (int32_t)result;
}
