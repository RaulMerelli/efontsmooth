#include "fontengine/reader/WoffMetadata.h"
#include "fontengine/reader/SvgFontXml.h"

#include <stdlib.h>
#include <string.h>

typedef enum WoffNode {
    W_ROOT,
    W_UNIQUE,
    W_VENDOR,
    W_CREDITS,
    W_CREDIT,
    W_DESCRIPTION,
    W_LICENSE,
    W_COPYRIGHT,
    W_TRADEMARK,
    W_LICENSEE,
    W_EXTENSION,
    W_ITEM,
    W_NAME,
    W_VALUE,
    W_TEXT,
    W_DIV,
    W_SPAN,
    W_UNKNOWN
} WoffNode;

static const char *const names[] = {"metadata",    "uniqueid", "vendor",    "credits",   "credit",
                                    "description", "license",  "copyright", "trademark", "licensee",
                                    "extension",   "item",     "name",      "value",     "text",
                                    "div",         "span"};

static int equals(SvgXmlSlice s, const char *name)
{
    size_t n = strlen(name);
    return s.length == n && memcmp(s.bytes, name, n) == 0;
}

static WoffNode node_kind(SvgXmlSlice name)
{
    unsigned i;
    for (i = 0u; i < W_UNKNOWN; ++i)
        if (equals(name, names[i]))
            return (WoffNode)i;
    return W_UNKNOWN;
}

static int child_allowed(WoffNode parent, WoffNode child)
{
    switch (parent) {
    case W_ROOT:
        return child >= W_UNIQUE && child <= W_EXTENSION;
    case W_CREDITS:
        return child == W_CREDIT;
    case W_DESCRIPTION:
    case W_LICENSE:
    case W_COPYRIGHT:
    case W_TRADEMARK:
        return child == W_TEXT;
    case W_EXTENSION:
        return child == W_NAME || child == W_ITEM;
    case W_ITEM:
        return child == W_NAME || child == W_VALUE;
    case W_TEXT:
    case W_DIV:
        return child == W_DIV || child == W_SPAN;
    case W_SPAN:
        return child == W_SPAN;
    default:
        return 0;
    }
}

static int attribute_allowed(WoffNode node, SvgXmlSlice name)
{
    if (node == W_ROOT)
        return equals(name, "version");
    if (node == W_UNIQUE)
        return equals(name, "id");
    if (node == W_VENDOR || node == W_LICENSEE)
        return equals(name, "name") || equals(name, "dir") || equals(name, "class") ||
               (node == W_VENDOR && equals(name, "url"));
    if (node == W_CREDIT)
        return equals(name, "name") || equals(name, "url") || equals(name, "role") || equals(name, "dir") ||
               equals(name, "class");
    if (node == W_DESCRIPTION)
        return equals(name, "url");
    if (node == W_LICENSE)
        return equals(name, "id") || equals(name, "url");
    if (node == W_EXTENSION || node == W_ITEM)
        return equals(name, "id");
    if (node == W_NAME || node == W_VALUE || node == W_TEXT)
        return equals(name, "xml:lang") || equals(name, "lang") || equals(name, "dir") ||
               equals(name, "class");
    if (node == W_DIV || node == W_SPAN)
        return equals(name, "dir") || equals(name, "class");
    return 0;
}

static int valid_attributes(WoffNode node, const SvgXmlToken *t)
{
    uint32_t i;
    int required =
        node == W_ROOT || node == W_UNIQUE || node == W_VENDOR || node == W_CREDIT || node == W_LICENSEE;
    int found = 0;
    for (i = 0u; i < t->attribute_count; ++i) {
        const SvgXmlAttribute *a = &t->attributes[i];
        uint32_t n = 0u;
        unsigned char *value;
        value = fe_svg_xml_decode(a->value.bytes, a->value.length, &n);
        if (value == 0)
            return 0;
        if (equals(a->name, "xmlns")) {
            free(value);
            if (n != 0u)
                return 0;
            continue;
        }
        if (a->name.length > 6u && memcmp(a->name.bytes, "xmlns:", 6u) == 0) {
            uint32_t j;
            int xml_prefix = a->name.length == 9u && memcmp(a->name.bytes + 6u, "xml", 3u) == 0;
            int xml_uri = n == 36u && memcmp(value,
                                             "http:"
                                             "/"
                                             "/www.w3.org/XML/1998/namespace",
                                             36u) == 0;
            int xmlns_uri = n == 29u && memcmp(value,
                                               "http:"
                                               "/"
                                               "/www.w3.org/2000/xmlns/",
                                               29u) == 0;
            if ((a->name.bytes[6] >= '0' && a->name.bytes[6] <= '9') || a->name.bytes[6] == '-' ||
                a->name.bytes[6] == '.') {
                free(value);
                return 0;
            }
            for (j = 6u; j < a->name.length; ++j)
                if (a->name.bytes[j] == ':') {
                    free(value);
                    return 0;
                }
            free(value);
            if (n == 0u || xml_prefix != xml_uri || xmlns_uri ||
                (a->name.length == 11u && memcmp(a->name.bytes + 6u, "xmlns", 5u) == 0))
                return 0;
            continue;
        }
        if (!attribute_allowed(node, a->name) ||
            (equals(a->name, "dir") &&
             !(n == 3u && (memcmp(value, "ltr", 3u) == 0 || memcmp(value, "rtl", 3u) == 0)))) {
            free(value);
            return 0;
        }
        if (node == W_ROOT && equals(a->name, "version")) {
            if (n != 3u || memcmp(value, "1.0", 3u) != 0) {
                free(value);
                return 0;
            }
            found = 1;
        } else if (node == W_UNIQUE && equals(a->name, "id"))
            found = 1;
        else if ((node == W_VENDOR || node == W_CREDIT || node == W_LICENSEE) && equals(a->name, "name"))
            found = 1;
        free(value);
    }
    return !required || found;
}

static int required_children(WoffNode node, uint32_t children)
{
    if (node == W_CREDITS)
        return (children & (1u << W_CREDIT)) != 0u;
    if (node == W_DESCRIPTION || node == W_COPYRIGHT || node == W_TRADEMARK)
        return (children & (1u << W_TEXT)) != 0u;
    if (node == W_EXTENSION)
        return (children & (1u << W_ITEM)) != 0u;
    if (node == W_ITEM)
        return (children & (1u << W_NAME)) != 0u && (children & (1u << W_VALUE)) != 0u;
    return 1;
}

int fe_woff_metadata_xml_valid(const unsigned char *bytes, uint32_t length)
{
    SvgXmlScanner scanner;
    SvgXmlToken token;
    WoffNode stack[64];
    uint32_t children[64], depth = 0u;
    int result;
    if (!fe_xml_utf8_valid(bytes, length))
        return 0;
    memset(&scanner, 0, sizeof(scanner));
    memset(children, 0, sizeof(children));
    scanner.bytes = bytes;
    scanner.length = length;
    scanner.raw_names = 1;
    if (length >= 3u && memcmp(bytes, "\xef\xbb\xbf", 3u) == 0)
        scanner.position = 3u;
    while ((result = fe_svg_xml_next(&scanner, &token)) > 0) {
        if (token.kind == 1u) {
            WoffNode node = node_kind(token.name);
            if (node == W_UNKNOWN ||
                (depth == 0u ? node != W_ROOT : !child_allowed(stack[depth - 1u], node)) ||
                !valid_attributes(node, &token))
                return 0;
            if (depth != 0u) {
                uint32_t bit = 1u << node;
                if (stack[depth - 1u] == W_ROOT && node != W_EXTENSION && (children[depth - 1u] & bit))
                    return 0;
                children[depth - 1u] |= bit;
            }
            if (token.self_closing) {
                if (!required_children(node, 0u))
                    return 0;
            } else {
                if (depth >= 64u)
                    return 0;
                stack[depth] = node;
                children[depth++] = 0u;
            }
        } else if (token.kind == 2u) {
            if (depth == 0u || node_kind(token.name) != stack[depth - 1u] ||
                !required_children(stack[depth - 1u], children[depth - 1u]))
                return 0;
            --depth;
        } else if (token.kind == 3u || token.kind == 4u) {
            uint32_t i, n;
            int text_allowed = depth != 0u && (stack[depth - 1u] == W_TEXT || stack[depth - 1u] == W_DIV ||
                                               stack[depth - 1u] == W_SPAN || stack[depth - 1u] == W_NAME ||
                                               stack[depth - 1u] == W_VALUE);
            if (token.kind == 3u) {
                unsigned char *decoded = fe_svg_xml_decode(token.name.bytes, token.name.length, &n);
                if (decoded == 0)
                    return 0;
                free(decoded);
                for (i = 2u; i < token.name.length; ++i)
                    if (memcmp(token.name.bytes + i - 2u, "]]>", 3u) == 0)
                        return 0;
            }
            if (!text_allowed)
                for (i = 0u; i < token.name.length; ++i)
                    if (token.name.bytes[i] != ' ' && token.name.bytes[i] != '\t' &&
                        token.name.bytes[i] != '\n' && token.name.bytes[i] != '\r')
                        return 0;
        }
    }
    return result == 0 && depth == 0u;
}
