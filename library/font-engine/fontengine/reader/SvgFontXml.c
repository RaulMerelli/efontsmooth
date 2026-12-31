#include "fontengine/reader/SvgFontXml.h"

#include <stdlib.h>
#include <string.h>

enum {
    SVG_XML_START = 1u,
    SVG_XML_END = 2u
};

static int is_space(unsigned char value)
{
    return value == ' ' || value == '\t' || value == '\r' || value == '\n';
}

static int is_name_start(unsigned char value)
{
    return (value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z') || value == '_' || value == ':' ||
           value >= 0x80u;
}

static int is_name_char(unsigned char value)
{
    return is_name_start(value) || (value >= '0' && value <= '9') || value == '-' || value == '.';
}

static int slice_equal(SvgXmlSlice left, SvgXmlSlice right)
{
    return left.length == right.length && memcmp(left.bytes, right.bytes, left.length) == 0;
}

static int skip_until(SvgXmlScanner *scanner, const char *terminator)
{
    uint32_t terminator_length = (uint32_t)strlen(terminator);
    while (scanner->position + terminator_length <= scanner->length) {
        if (memcmp(scanner->bytes + scanner->position, terminator, terminator_length) == 0) {
            scanner->position += terminator_length;
            return 1;
        }
        ++scanner->position;
    }
    return 0;
}

static int skip_declaration(SvgXmlScanner *scanner)
{
    unsigned char quote = 0u;
    uint32_t brackets = 0u;
    while (scanner->position < scanner->length) {
        unsigned char value = scanner->bytes[scanner->position++];
        if (quote != 0u) {
            if (value == quote)
                quote = 0u;
        } else if (value == '\'' || value == '"') {
            quote = value;
        } else if (value == '[') {
            ++brackets;
        } else if (value == ']' && brackets != 0u) {
            --brackets;
        } else if (value == '>' && brackets == 0u) {
            return 1;
        }
    }
    return 0;
}

static void skip_space(SvgXmlScanner *scanner)
{
    while (scanner->position < scanner->length && is_space(scanner->bytes[scanner->position]))
        ++scanner->position;
}

static int read_name(SvgXmlScanner *scanner, SvgXmlSlice *name)
{
    uint32_t start;
    if (scanner->position >= scanner->length || !is_name_start(scanner->bytes[scanner->position]))
        return 0;
    start = scanner->position++;
    while (scanner->position < scanner->length && is_name_char(scanner->bytes[scanner->position]))
        ++scanner->position;
    name->bytes = scanner->bytes + start;
    name->length = scanner->position - start;
    return 1;
}

static int literal(SvgXmlSlice slice, const char *value)
{
    size_t length = strlen(value);
    return slice.length == length && memcmp(slice.bytes, value, length) == 0;
}

/* The metadata reader needs XML processing instructions to be well formed.
   SVG keeps its existing permissive processing path. */
static int raw_instruction(SvgXmlScanner *scanner)
{
    SvgXmlSlice target, name, value;
    uint32_t start = scanner->position, stage = 0u;
    unsigned char quote;
    int is_xml;
    if (!read_name(scanner, &target))
        return 0;
    is_xml = target.length == 3u && (target.bytes[0] == 'x' || target.bytes[0] == 'X') &&
             (target.bytes[1] == 'm' || target.bytes[1] == 'M') &&
             (target.bytes[2] == 'l' || target.bytes[2] == 'L');
    if (!is_xml) {
        if (scanner->position >= scanner->length ||
            (!is_space(scanner->bytes[scanner->position]) &&
             !(scanner->position + 1u < scanner->length && scanner->bytes[scanner->position] == '?' &&
               scanner->bytes[scanner->position + 1u] == '>')))
            return 0;
        return skip_until(scanner, "?>");
    }
    if (!literal(target, "xml") ||
        !(start == 2u || (start == 5u && scanner->bytes[0] == 0xefu &&
                         scanner->bytes[1] == 0xbbu && scanner->bytes[2] == 0xbfu)))
        return 0;
    for (;;) {
        uint32_t before = scanner->position;
        skip_space(scanner);
        if (scanner->position + 2u <= scanner->length &&
            memcmp(scanner->bytes + scanner->position, "?>", 2u) == 0) {
            scanner->position += 2u;
            return stage != 0u;
        }
        if (before == scanner->position || !read_name(scanner, &name))
            return 0;
        skip_space(scanner);
        if (scanner->position >= scanner->length || scanner->bytes[scanner->position++] != '=')
            return 0;
        skip_space(scanner);
        if (scanner->position >= scanner->length)
            return 0;
        quote = scanner->bytes[scanner->position++];
        if (quote != '\'' && quote != '"')
            return 0;
        value.bytes = scanner->bytes + scanner->position;
        while (scanner->position < scanner->length && scanner->bytes[scanner->position] != quote)
            ++scanner->position;
        if (scanner->position == scanner->length)
            return 0;
        value.length = scanner->position++ - (uint32_t)(value.bytes - scanner->bytes);
        if (stage == 0u && literal(name, "version") && literal(value, "1.0"))
            stage = 1u;
        else if (stage == 1u && literal(name, "encoding") && value.length == 5u &&
                 (value.bytes[0] == 'U' || value.bytes[0] == 'u') &&
                 (value.bytes[1] == 'T' || value.bytes[1] == 't') &&
                 (value.bytes[2] == 'F' || value.bytes[2] == 'f') &&
                 value.bytes[3] == '-' && value.bytes[4] == '8')
            stage = 2u;
        else if ((stage == 1u || stage == 2u) && literal(name, "standalone") &&
                 (literal(value, "yes") || literal(value, "no")))
            stage = 3u;
        else
            return 0;
    }
}

/* Namespace declarations apply to every attribute on the same element,
   regardless of their order. Keep bindings until the element closes. */
static int bind_attributes(SvgXmlScanner *scanner, SvgXmlToken *token)
{
    uint32_t i;
    for (i = 0u; i < token->attribute_count; ++i) {
        SvgXmlAttribute *a = &token->attributes[i];
        int is_default = literal(a->name, "xmlns");
        if (is_default || (a->name.length > 6u && memcmp(a->name.bytes, "xmlns:", 6u) == 0)) {
            SvgXmlBinding *binding;
            unsigned char *uri;
            uint32_t length;
            if (scanner->binding_count == FE_SVG_XML_MAX_BINDINGS)
                return 0;
            uri = fe_svg_xml_decode(a->value.bytes, a->value.length, &length);
            if (uri == 0)
                return 0;
            binding = &scanner->bindings[scanner->binding_count++];
            binding->prefix.bytes = a->name.bytes + (is_default ? a->name.length : 6u);
            binding->prefix.length = is_default ? 0u : a->name.length - 6u;
            binding->namespace_kind = FE_SVG_XML_NS_OTHER;
            if (length == 0u && is_default)
                binding->namespace_kind = FE_SVG_XML_NS_NONE;
            else if (length == 28u && memcmp(uri,
                                             "http:"
                                             "/"
                                             "/www.w3.org/1999/xlink",
                                             length) == 0)
                binding->namespace_kind = FE_SVG_XML_NS_XLINK;
            else if (length == 26u && memcmp(uri,
                                             "http:"
                                             "/"
                                             "/www.w3.org/2000/svg",
                                             length) == 0)
                binding->namespace_kind = FE_SVG_XML_NS_SVG;
            free(uri);
        }
    }
    for (i = 0u; i < token->attribute_count; ++i) {
        SvgXmlAttribute *a = &token->attributes[i];
        uint32_t j, k;
        a->namespace_kind = 0u;
        for (j = 0u; j < a->name.length; ++j) {
            if (a->name.bytes[j] != ':')
                continue;
            a->namespace_kind = 2u;
            for (k = scanner->binding_count; k != 0u;) {
                SvgXmlBinding *binding = &scanner->bindings[--k];
                if (binding->prefix.length == j && memcmp(binding->prefix.bytes, a->name.bytes, j) == 0) {
                    a->namespace_kind = binding->namespace_kind == FE_SVG_XML_NS_XLINK
                                            ? FE_SVG_XML_NS_XLINK
                                            : FE_SVG_XML_NS_OTHER;
                    break;
                }
            }
            break;
        }
    }
    return 1;
}

static int read_start(SvgXmlScanner *scanner, SvgXmlToken *token)
{
    int ended = 0;
    int svg_element;
    uint32_t binding_base = scanner->binding_count;
    if (!read_name(scanner, &token->name))
        return 0;
    token->kind = SVG_XML_START;
    while (scanner->position < scanner->length) {
        SvgXmlAttribute *attribute;
        uint32_t index;
        unsigned char quote;
        {
            uint32_t before_space = scanner->position;
            skip_space(scanner);
            if (scanner->raw_names && scanner->position == before_space &&
                scanner->position < scanner->length && scanner->bytes[scanner->position] != '>' &&
                scanner->bytes[scanner->position] != '/')
                return 0;
        }
        if (scanner->position >= scanner->length)
            return 0;
        if (scanner->bytes[scanner->position] == '>') {
            ++scanner->position;
            ended = 1;
            break;
        }
        if (scanner->bytes[scanner->position] == '/' && scanner->position + 1u < scanner->length &&
            scanner->bytes[scanner->position + 1u] == '>') {
            scanner->position += 2u;
            token->self_closing = 1;
            ended = 1;
            break;
        }
        if (token->attribute_count >= FE_SVG_XML_MAX_ATTRIBUTES)
            return 0;
        attribute = &token->attributes[token->attribute_count];
        if (!read_name(scanner, &attribute->name))
            return 0;
        for (index = 0u; index < token->attribute_count; ++index) {
            if (slice_equal(token->attributes[index].name, attribute->name))
                return 0;
        }
        skip_space(scanner);
        if (scanner->position >= scanner->length || scanner->bytes[scanner->position++] != '=')
            return 0;
        skip_space(scanner);
        if (scanner->position >= scanner->length)
            return 0;
        quote = scanner->bytes[scanner->position++];
        if (quote != '\'' && quote != '"')
            return 0;
        attribute->value.bytes = scanner->bytes + scanner->position;
        while (scanner->position < scanner->length && scanner->bytes[scanner->position] != quote) {
            if (scanner->bytes[scanner->position] == '<')
                return 0;
            ++scanner->position;
        }
        if (scanner->position >= scanner->length)
            return 0;
        attribute->value.length = scanner->position - (uint32_t)(attribute->value.bytes - scanner->bytes);
        ++scanner->position;
        ++token->attribute_count;
    }
    if (!ended || !bind_attributes(scanner, token))
        return 0;
    svg_element = fe_svg_xml_is_svg_element(scanner, token->name);
    if (!token->self_closing) {
        if (scanner->root_closed || scanner->depth >= 64u)
            return 0;
        if (scanner->depth == 0u) {
            if (scanner->root_seen)
                return 0;
            scanner->root_seen = 1;
        }
        scanner->binding_marks[scanner->depth] = binding_base;
        scanner->stack[scanner->depth++] = token->name;
    } else if (scanner->depth == 0u) {
        if (scanner->root_seen)
            return 0;
        scanner->root_seen = 1;
        scanner->root_closed = 1;
    }
    if (token->self_closing)
        scanner->binding_count = binding_base;
    if (!svg_element && !scanner->raw_names)
        token->name.length = 0u;
    return 1;
}

static int read_end(SvgXmlScanner *scanner, SvgXmlToken *token)
{
    int svg_element;
    if (!scanner->raw_names)
        skip_space(scanner);
    if (!read_name(scanner, &token->name))
        return 0;
    skip_space(scanner);
    if (scanner->position >= scanner->length || scanner->bytes[scanner->position++] != '>' ||
        scanner->depth == 0u || !slice_equal(scanner->stack[scanner->depth - 1u], token->name))
        return 0;
    svg_element = fe_svg_xml_is_svg_element(scanner, token->name);
    --scanner->depth;
    scanner->binding_count = scanner->binding_marks[scanner->depth];
    if (scanner->depth == 0u)
        scanner->root_closed = 1;
    token->kind = SVG_XML_END;
    if (!svg_element && !scanner->raw_names)
        token->name.length = 0u;
    return 1;
}

int fe_svg_xml_next(SvgXmlScanner *scanner, SvgXmlToken *token)
{
    if (scanner == 0 || token == 0 || scanner->ended)
        return 0;
    memset(token, 0, sizeof(*token));
    while (scanner->position < scanner->length) {
        unsigned char marker;
        if (scanner->raw_names && scanner->bytes[scanner->position] != '<') {
            uint32_t start = scanner->position;
            while (scanner->position < scanner->length && scanner->bytes[scanner->position] != '<')
                ++scanner->position;
            token->kind = 3u;
            token->name.bytes = scanner->bytes + start;
            token->name.length = scanner->position - start;
            return 1;
        }
        while (scanner->position < scanner->length && scanner->bytes[scanner->position] != '<') {
            if (scanner->depth == 0u && !is_space(scanner->bytes[scanner->position]))
                return -1;
            ++scanner->position;
        }
        if (scanner->position >= scanner->length)
            break;
        ++scanner->position;
        if (scanner->position >= scanner->length)
            return -1;
        marker = scanner->bytes[scanner->position++];
        if (marker == '?') {
            if (scanner->raw_names ? !raw_instruction(scanner) : !skip_until(scanner, "?>"))
                return -1;
            continue;
        }
        if (marker == '!') {
            if (scanner->position + 2u <= scanner->length &&
                memcmp(scanner->bytes + scanner->position, "--", 2u) == 0) {
                scanner->position += 2u;
                if (scanner->raw_names) {
                    while (scanner->position + 1u < scanner->length &&
                           memcmp(scanner->bytes + scanner->position, "--", 2u) != 0)
                        ++scanner->position;
                    if (scanner->position + 2u >= scanner->length ||
                        memcmp(scanner->bytes + scanner->position, "-->", 3u) != 0)
                        return -1;
                    scanner->position += 3u;
                } else if (!skip_until(scanner, "-->"))
                    return -1;
            } else if (scanner->raw_names && scanner->position + 7u <= scanner->length &&
                       memcmp(scanner->bytes + scanner->position, "[CDATA[", 7u) == 0) {
                uint32_t start;
                scanner->position += 7u;
                start = scanner->position;
                if (scanner->depth == 0u || !skip_until(scanner, "]]>"))
                    return -1;
                token->kind = 4u;
                token->name.bytes = scanner->bytes + start;
                token->name.length = scanner->position - start - 3u;
                return 1;
            } else if (scanner->raw_names) {
                return -1;
            } else if (scanner->position + 7u <= scanner->length &&
                       memcmp(scanner->bytes + scanner->position, "[CDATA[", 7u) == 0) {
                if (scanner->depth == 0u)
                    return -1;
                scanner->position += 7u;
                if (!skip_until(scanner, "]]>"))
                    return -1;
            } else if (!skip_declaration(scanner)) {
                return -1;
            }
            continue;
        }
        if (marker == '/') {
            if (!read_end(scanner, token))
                return -1;
            return 1;
        }
        --scanner->position;
        if (!read_start(scanner, token))
            return -1;
        return 1;
    }
    scanner->ended = 1;
    return scanner->depth == 0u && scanner->root_seen && scanner->root_closed ? 0 : -1;
}

int fe_svg_xml_name_equals(SvgXmlSlice name, const char *ascii_name)
{
    uint32_t index, start = 0u;
    uint32_t length = (uint32_t)strlen(ascii_name);
    for (index = 0u; index < name.length; ++index) {
        if (name.bytes[index] == ':')
            start = index + 1u;
    }
    return name.length - start == length && memcmp(name.bytes + start, ascii_name, length) == 0;
}

const SvgXmlAttribute *fe_svg_xml_attribute(const SvgXmlToken *token, const char *ascii_name)
{
    uint32_t index;
    for (index = 0u; index < token->attribute_count; ++index) {
        if (token->attributes[index].namespace_kind == 0u &&
            literal(token->attributes[index].name, ascii_name))
            return &token->attributes[index];
    }
    /* SVG 2 unqualified href takes precedence over the SVG 1.1 XLink form. */
    if (strcmp(ascii_name, "href") == 0)
        for (index = 0u; index < token->attribute_count; ++index)
            if (token->attributes[index].namespace_kind == 1u &&
                fe_svg_xml_name_equals(token->attributes[index].name, ascii_name))
                return &token->attributes[index];
    return 0;
}
