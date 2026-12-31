#include "fontengine/reader/PostscriptGlyphName.h"
#include "fontengine/reader/AdobeGlyphList.h"
#include "fontengine/reader/AdobeGlyphListSequence.h"

#include <string.h>

static uint32_t type1_named_ascii_codepoint(const unsigned char *name, uint32_t length)
{
    static const char *const names[] = {
        "exclam",    "quotedbl",    "numbersign", "dollar",       "percent",     "ampersand",  "quoteright",
        "parenleft", "parenright",  "asterisk",   "plus",         "comma",       "hyphen",     "period",
        "slash",     "colon",       "semicolon",  "less",         "equal",       "greater",    "question",
        "at",        "bracketleft", "backslash",  "bracketright", "asciicircum", "underscore", "quoteleft",
        "braceleft", "bar",         "braceright", "asciitilde"};
    static const uint32_t values[] = {33u, 34u, 35u, 36u, 37u, 38u, 39u,  40u,  41u,  42u, 43u,
                                      44u, 45u, 46u, 47u, 58u, 59u, 60u,  61u,  62u,  63u, 64u,
                                      91u, 92u, 93u, 94u, 95u, 96u, 123u, 124u, 125u, 126u};
    uint32_t index;

    if (length == 1u && name[0] >= 33u && name[0] <= 126u)
        return name[0];
    if (length == 5u && memcmp(name, "space", 5u) == 0)
        return 32u;
    if (length == 3u && memcmp(name, "one", 3u) == 0)
        return 49u;
    if (length == 3u && memcmp(name, "two", 3u) == 0)
        return 50u;
    if (length == 5u && memcmp(name, "three", 5u) == 0)
        return 51u;
    if (length == 4u && memcmp(name, "zero", 4u) == 0)
        return 48u;
    if (length == 4u && memcmp(name, "four", 4u) == 0)
        return 52u;
    if (length == 4u && memcmp(name, "five", 4u) == 0)
        return 53u;
    if (length == 3u && memcmp(name, "six", 3u) == 0)
        return 54u;
    if (length == 5u && memcmp(name, "seven", 5u) == 0)
        return 55u;
    if (length == 5u && memcmp(name, "eight", 5u) == 0)
        return 56u;
    if (length == 4u && memcmp(name, "nine", 4u) == 0)
        return 57u;
    for (index = 0u; index < sizeof(names) / sizeof(names[0]); ++index)
        if (strlen(names[index]) == length && memcmp(name, names[index], length) == 0)
            return values[index];
    return 0u;
}

static int uppercase_hex_value(unsigned char value)
{
    if (value >= '0' && value <= '9')
        return value - '0';
    if (value >= 'A' && value <= 'F')
        return value - 'A' + 10;
    return -1;
}

static uint32_t type1_unicode_name_component(const unsigned char *name, uint32_t length,
                                             uint32_t *out_scalars, uint32_t scalar_capacity)
{
    uint32_t digit_count, index;
    if (length >= 7u && memcmp(name, "uni", 3u) == 0) {
        digit_count = length - 3u;
        if (digit_count == 0u || digit_count % 4u != 0u || digit_count / 4u > scalar_capacity)
            return 0u;
        for (index = 0u; index < digit_count; index += 4u) {
            uint32_t scalar = 0u, digit_index;
            for (digit_index = 0u; digit_index < 4u; ++digit_index) {
                int digit = uppercase_hex_value(name[3u + index + digit_index]);
                if (digit < 0)
                    return 0u;
                scalar = (scalar << 4) | (uint32_t)digit;
            }
            if (scalar >= 0xd800u && scalar <= 0xdfffu)
                return 0u;
            out_scalars[index / 4u] = scalar;
        }
        return digit_count / 4u;
    }
    if (length >= 5u && length <= 7u && name[0] == 'u') {
        uint32_t value = 0u;
        for (index = 1u; index < length; ++index) {
            int digit = uppercase_hex_value(name[index]);
            if (digit < 0)
                return 0u;
            value = (value << 4) | (uint32_t)digit;
        }
        if (value > 0x10ffffu || (value >= 0xd800u && value <= 0xdfffu))
            return 0u;
        if (scalar_capacity == 0u)
            return 0u;
        out_scalars[0] = value;
        return 1u;
    }
    return 0u;
}

uint32_t fe_postscript_glyph_name_sequence(const unsigned char *name, uint32_t length, uint32_t *out_scalars,
                                            uint32_t scalar_capacity)
{
    uint32_t end = 0u, start = 0u, scalar_count = 0u;
    if (name == 0 || length == 0u || out_scalars == 0 || scalar_capacity == 0u)
        return 0u;
    while (end < length && name[end] != '.')
        ++end;
    while (start < end) {
        uint32_t component_end = start, component_count,
                 component_scalars[FE_POSTSCRIPT_GLYPH_NAME_SEQUENCE_MAX];
        while (component_end < end && name[component_end] != '_')
            ++component_end;
        component_count = fe_postscript_agl_sequence(name + start, component_end - start, component_scalars,
                                                      FE_POSTSCRIPT_GLYPH_NAME_SEQUENCE_MAX);
        if (component_count == 0u) {
            uint32_t codepoint = fe_postscript_agl_codepoint(name + start, component_end - start);
            if (codepoint != 0u) {
                component_scalars[0] = codepoint;
                component_count = 1u;
            }
        }
        if (component_count == 0u)
            component_count =
                type1_unicode_name_component(name + start, component_end - start, component_scalars,
                                             FE_POSTSCRIPT_GLYPH_NAME_SEQUENCE_MAX);
        if (component_count == 0u) {
            uint32_t codepoint = type1_named_ascii_codepoint(name + start, component_end - start);
            if (codepoint != 0u) {
                component_scalars[0] = codepoint;
                component_count = 1u;
            }
        }
        if (component_count == 0u || component_count > scalar_capacity - scalar_count)
            return 0u;
        memcpy(out_scalars + scalar_count, component_scalars, component_count * sizeof(*out_scalars));
        scalar_count += component_count;
        start = component_end + 1u;
    }
    return scalar_count;
}

uint32_t fe_postscript_glyph_name_codepoint(const unsigned char *name, uint32_t length)
{
    uint32_t scalars[FE_POSTSCRIPT_GLYPH_NAME_SEQUENCE_MAX];
    uint32_t scalar_count =
        fe_postscript_glyph_name_sequence(name, length, scalars, FE_POSTSCRIPT_GLYPH_NAME_SEQUENCE_MAX);
    return scalar_count == 1u ? scalars[0] : 0u;
}
