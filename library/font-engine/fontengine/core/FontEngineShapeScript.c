#include "fontengine/core/FontEngineInternal.h"

int font_engine_shape_is_indic_scalar(uint32_t codepoint, uint32_t script)
{
    if (codepoint >= 0x0900u && codepoint <= 0x097fu)
        return script == 0u || script == 0x64657632u || script == 0x64657661u;
    if (codepoint >= 0x0980u && codepoint <= 0x09ffu)
        return script == 0u || script == 0x626e6732u || script == 0x62656e67u;
    if (codepoint >= 0x0a80u && codepoint <= 0x0affu)
        return script == 0u || script == 0x676a7232u || script == 0x67756a72u;
    if (codepoint >= 0x0a00u && codepoint <= 0x0a7fu)
        return script == 0u || script == 0x67757232u || script == 0x67757275u;
    if (codepoint >= 0x0b00u && codepoint <= 0x0b7fu)
        return script == 0u || script == 0x6f727932u || script == 0x6f727961u;
    if (codepoint >= 0x0b80u && codepoint <= 0x0bffu)
        return script == 0u || script == 0x746d6c32u || script == 0x74616d6cu;
    if (codepoint >= 0x0c00u && codepoint <= 0x0c7fu)
        return script == 0u || script == 0x74656c32u || script == 0x74656c75u;
    if (codepoint >= 0x0c80u && codepoint <= 0x0cffu)
        return script == 0u || script == 0x6b6e6432u || script == 0x6b6e6461u;
    if (codepoint >= 0x0d00u && codepoint <= 0x0d7fu)
        return script == 0u || script == 0x6d6c6d32u || script == 0x6d6c796du;
    return 0;
}

int font_engine_shape_is_indic_script(uint32_t script)
{
    return script == 0x64657632u || script == 0x64657661u || script == 0x626e6732u || script == 0x62656e67u ||
           script == 0x676a7232u || script == 0x67756a72u ||
           script == 0x67757232u || script == 0x67757275u || script == 0x6f727932u || script == 0x6f727961u ||
           script == 0x746d6c32u || script == 0x74616d6cu || script == 0x74656c32u || script == 0x74656c75u ||
           script == 0x6b6e6432u || script == 0x6b6e6461u || script == 0x6d6c6d32u || script == 0x6d6c796du;
}

int font_engine_shape_is_supported_complex_scalar(uint32_t codepoint, uint32_t script)
{
    if (codepoint >= 0x0e00u && codepoint <= 0x0e7fu)
        return script == 0u || script == 0x74686169u;
    if (codepoint >= 0x0e80u && codepoint <= 0x0effu)
        return script == 0u || script == 0x6c616f20u;
    return font_engine_shape_is_indic_scalar(codepoint, script);
}

static int complex_mixed_script(const uint32_t *text, uint32_t length)
{
    uint32_t i;
    uint32_t complex = 0u;
    for (i = 0u; i < length; ++i) {
        if (font_engine_shape_is_supported_complex_scalar(text[i], 0u)) {
            complex = font_engine_shape_infer_script_tag(text[i]);
            break;
        }
    }
    if (!complex)
        return 0;
    for (i = 0u; i < length; ++i) {
        uint32_t script = font_engine_shape_infer_script_tag(text[i]);
        if (script != 0u && script != complex)
            return 1;
    }
    return 0;
}

int font_engine_shape_needs_mixed(const FontEngineFont *font, const uint32_t *text, uint32_t length,
                                      uint32_t script, FontEngineTextDirection direction, uint32_t ltr,
                                      uint32_t rtl, uint32_t embedding, uint32_t arabic_number, uint32_t bracket)
{
    return embedding || (arabic_number && bracket) || (ltr && rtl) ||
           (direction == FONT_ENGINE_DIRECTION_LTR && rtl) ||
           (direction == FONT_ENGINE_DIRECTION_RTL && ltr) ||
           (font->source_kind == FONT_ENGINE_SOURCE_SFNT && script == 0u && complex_mixed_script(text, length));
}

uint32_t font_engine_shape_infer_script_tag(uint32_t codepoint)
{
    if ((codepoint >= 0x0370u && codepoint <= 0x03ffu) || (codepoint >= 0x1f00u && codepoint <= 0x1fffu))
        return 0x6772656bu;
    if ((codepoint >= 0x0400u && codepoint <= 0x052fu) || (codepoint >= 0x2de0u && codepoint <= 0x2dffu) ||
        (codepoint >= 0xa640u && codepoint <= 0xa69fu))
        return 0x6379726cu;
    if (codepoint >= 0x0590u && codepoint <= 0x05ffu)
        return 0x68656272u;
    if ((codepoint >= 0x0700u && codepoint <= 0x074fu) ||
        (codepoint >= 0x0860u && codepoint <= 0x086au))
        return 0x73797263u;
    if ((codepoint >= 0x0600u && codepoint <= 0x08ffu) || (codepoint >= 0xfb50u && codepoint <= 0xfdffu) ||
        (codepoint >= 0xfe70u && codepoint <= 0xfeffu))
        return 0x61726162u;
    if (codepoint >= 0x0900u && codepoint <= 0x097fu)
        return 0x64657632u;
    if (codepoint >= 0x0980u && codepoint <= 0x09ffu)
        return 0x626e6732u;
    if (codepoint >= 0x0a80u && codepoint <= 0x0affu)
        return 0x676a7232u;
    if (codepoint >= 0x0a00u && codepoint <= 0x0a7fu) return 0x67757232u;
    if (codepoint >= 0x0b00u && codepoint <= 0x0b7fu) return 0x6f727932u;
    if (codepoint >= 0x0b80u && codepoint <= 0x0bffu) return 0x746d6c32u;
    if (codepoint >= 0x0c00u && codepoint <= 0x0c7fu) return 0x74656c32u;
    if (codepoint >= 0x0c80u && codepoint <= 0x0cffu) return 0x6b6e6432u;
    if (codepoint >= 0x0d00u && codepoint <= 0x0d7fu) return 0x6d6c6d32u;
    if (codepoint >= 0x0e00u && codepoint <= 0x0e7fu)
        return 0x74686169u;
    if (codepoint >= 0x0e80u && codepoint <= 0x0effu)
        return 0x6c616f20u;
    if (codepoint >= 0x3040u && codepoint <= 0x309fu)
        return 0x68697261u;
    if (codepoint >= 0x30a0u && codepoint <= 0x30ffu)
        return 0x6b616e61u;
    if ((codepoint >= 0x3400u && codepoint <= 0x4dbfu) || (codepoint >= 0x4e00u && codepoint <= 0x9fffu))
        return 0x68616e69u;
    if (codepoint >= 0xac00u && codepoint <= 0xd7afu)
        return 0x68616e67u;
    if ((codepoint >= 0x0041u && codepoint <= 0x024fu) || (codepoint >= 0x1e00u && codepoint <= 0x1effu))
        return 0x6c61746eu;
    return 0u;
}

int font_engine_shape_requires_complex_shaping(uint32_t codepoint)
{
    if ((codepoint >= 0x0300u && codepoint <= 0x036fu) || (codepoint >= 0x0591u && codepoint <= 0x05bdu) ||
        (codepoint >= 0x0600u && codepoint <= 0x08ffu) || (codepoint >= 0x0900u && codepoint <= 0x0dffu) ||
        (codepoint >= 0x0f00u && codepoint <= 0x0fffu) || (codepoint >= 0x1000u && codepoint <= 0x109fu) ||
        (codepoint >= 0x1780u && codepoint <= 0x17ffu) || (codepoint >= 0x1ab0u && codepoint <= 0x1affu) ||
        (codepoint >= 0x1dc0u && codepoint <= 0x1dffu) || (codepoint >= 0x20d0u && codepoint <= 0x20ffu) ||
        (codepoint >= 0xfe20u && codepoint <= 0xfe2fu) || (codepoint >= 0xfe00u && codepoint <= 0xfe0fu) ||
        (codepoint >= 0xe0100u && codepoint <= 0xe01efu) || codepoint == 0x200cu || codepoint == 0x200du)
        return 1;
    return 0;
}
