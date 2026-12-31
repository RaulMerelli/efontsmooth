#include "fontengine/reader/BdfFontReaderInternal.h"
#include "fontengine/reader/BdfCjk.h"
#include "fontengine/reader/BdfKoi8.h"

#include <string.h>

static int fe_bdf_property_name_is(const BdfLine *line, const char *name)
{
    const unsigned char *property_name;
    uint32_t position = 0u, length;
    return fe_bdf_token(line, &position, &property_name, &length) &&
           fe_bdf_token_equal(property_name, length, name);
}

static int fe_bdf_property_string_is(const BdfLine *line, const char *name, const char *value)
{
    const unsigned char *property_name;
    uint32_t position = 0u, name_length, expected_length = 0u, index;

    if (!fe_bdf_token(line, &position, &property_name, &name_length) ||
        !fe_bdf_token_equal(property_name, name_length, name))
        return 0;
    while (position < line->length && (line->data[position] == ' ' || line->data[position] == '\t'))
        ++position;
    while (value[expected_length] != '\0')
        ++expected_length;
    if (line->length - position != expected_length + 2u || line->data[position] != '"' ||
        line->data[line->length - 1u] != '"')
        return 0;
    for (index = 0u; index < expected_length; ++index) {
        unsigned char actual = line->data[position + index + 1u];
        unsigned char expected = (unsigned char)value[index];
        if (actual >= 'A' && actual <= 'Z')
            actual = (unsigned char)(actual + ('a' - 'A'));
        if (expected >= 'A' && expected <= 'Z')
            expected = (unsigned char)(expected + ('a' - 'A'));
        if (actual != expected)
            return 0;
    }
    return 1;
}

static int fe_bdf_read_quoted_integer_property(const BdfLine *line, const char *name, int32_t *value)
{
    const unsigned char *property_name;
    uint32_t position = 0u, name_length, start, end;

    if (!fe_bdf_token(line, &position, &property_name, &name_length) ||
        !fe_bdf_token_equal(property_name, name_length, name))
        return 0;
    while (position < line->length && (line->data[position] == ' ' || line->data[position] == '\t'))
        ++position;
    if (position >= line->length || line->data[position] != '"')
        return 0;
    start = position + 1u;
    end = start;
    while (end < line->length && line->data[end] != '"')
        ++end;
    if (end + 1u != line->length || !fe_bdf_parse_integer(line->data + start, end - start, value))
        return 0;
    return 1;
}

int fe_bdf_read_charset_property(const BdfLine *line, BdfCharsetState *state)
{
    if (fe_bdf_property_name_is(line, "CHARSET_REGISTRY")) {
        if (state->have_registry)
            return -1;
        state->have_registry = 1;
        state->registry_ibm = fe_bdf_property_string_is(line, "CHARSET_REGISTRY", "ibm");
        state->registry_iso10646 = fe_bdf_property_string_is(line, "CHARSET_REGISTRY", "ISO10646");
        state->registry_iso8859 = fe_bdf_property_string_is(line, "CHARSET_REGISTRY", "ISO8859");
        state->registry_koi8 = fe_bdf_property_string_is(line, "CHARSET_REGISTRY", "KOI8");
        state->registry_font_specific = fe_bdf_property_string_is(line, "CHARSET_REGISTRY", "FontSpecific");
        if (fe_bdf_property_string_is(line, "CHARSET_REGISTRY", "JISX0201.1976"))
            state->registry_cjk = FE_BDF_JIS0201;
        else if (fe_bdf_property_string_is(line, "CHARSET_REGISTRY", "JISX0208.1983") ||
                 fe_bdf_property_string_is(line, "CHARSET_REGISTRY", "JISX0208.1990"))
            state->registry_cjk = FE_BDF_JIS0208;
        else if (fe_bdf_property_string_is(line, "CHARSET_REGISTRY", "GB2312.1980"))
            state->registry_cjk = FE_BDF_GB2312;
        else if (fe_bdf_property_string_is(line, "CHARSET_REGISTRY", "KSC5601.1987") ||
                 fe_bdf_property_string_is(line, "CHARSET_REGISTRY", "KSX1001.1997") ||
                 fe_bdf_property_string_is(line, "CHARSET_REGISTRY", "KSX1001.1998"))
            state->registry_cjk = FE_BDF_KSC5601;
        return 1;
    }
    if (fe_bdf_property_name_is(line, "CHARSET_ENCODING")) {
        int32_t encoding_number;
        if (state->have_encoding)
            return -1;
        state->have_encoding = 1;
        if (fe_bdf_property_string_is(line, "CHARSET_ENCODING", "R"))
            state->koi8_encoding = FE_BDF_KOI8_R;
        else if (fe_bdf_property_string_is(line, "CHARSET_ENCODING", "U"))
            state->koi8_encoding = FE_BDF_KOI8_U;
        if (fe_bdf_read_quoted_integer_property(line, "CHARSET_ENCODING", &encoding_number) &&
            encoding_number >= 0) {
            state->encoding_is_number = 1;
            state->encoding_number = (uint32_t)encoding_number;
        }
        return 1;
    }
    return 0;
}

int fe_bdf_read_charset_string(const unsigned char *name, uint32_t name_length,
                                const unsigned char *value, uint32_t value_length, BdfCharsetState *state)
{
    unsigned char bytes[128];
    BdfLine line;
    if (!name || !value || !state || name_length > sizeof(bytes) - 3u ||
        value_length > sizeof(bytes) - 3u - name_length) return -1;
    memcpy(bytes, name, name_length);
    bytes[name_length] = ' ';
    bytes[name_length + 1u] = '"';
    memcpy(bytes + name_length + 2u, value, value_length);
    bytes[name_length + 2u + value_length] = '"';
    line.data = bytes;
    line.length = name_length + value_length + 3u;
    return fe_bdf_read_charset_property(&line, state);
}

static int fe_bdf_is_supported_ibm_single_byte_codepage(uint32_t code_page)
{
    switch (code_page) {
    case 437u:
    case 737u:
    case 775u:
    case 850u:
    case 852u:
    case 855u:
    case 857u:
    case 858u:
    case 860u:
    case 861u:
    case 862u:
    case 863u:
    case 864u:
    case 865u:
    case 866u:
    case 869u:
    case 874u:
        return 1;
    default:
        return 0;
    }
}

int fe_bdf_resolve_charset(const BdfCharsetState *state, uint32_t *code_page)
{
    *code_page = 0u;
    if (!state->have_registry && !state->have_encoding)
        return 0;
    if (!state->have_registry || !state->have_encoding)
        return -1;
    if (state->registry_ibm && state->encoding_is_number &&
        fe_bdf_is_supported_ibm_single_byte_codepage(state->encoding_number)) {
        *code_page = state->encoding_number;
        return 0;
    }
    if (state->registry_koi8 && state->koi8_encoding) {
        *code_page = state->koi8_encoding;
        return 0;
    }
    if (state->registry_font_specific && state->encoding_is_number && state->encoding_number == 0u) {
        *code_page = BDF_FONT_SPECIFIC;
        return 0;
    }
    if (state->registry_iso10646 && state->encoding_is_number && state->encoding_number == 1u)
        return 0;
    if (state->registry_cjk && state->encoding_is_number && state->encoding_number == 0u) {
        *code_page = state->registry_cjk;
        return 0;
    }
    if (state->registry_iso8859 && state->encoding_is_number && state->encoding_number >= 1u &&
        state->encoding_number <= 16u && state->encoding_number != 12u) {
        *code_page = 0x10000u + state->encoding_number;
        return 0;
    }
    return -1;
}

