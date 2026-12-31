#include "fontengine/core/FontEngineSfntSvg.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

typedef struct SelectorPart {
    const char *start, *end;
    char relation;
} SelectorPart;

static int name_char(unsigned char c)
{
    return isalnum(c) || c == '_' || c == '-' || c >= 128u;
}

static const char *name_end(const char *p, const char *end)
{
    while (p < end && name_char((unsigned char)*p))
        ++p;
    return p;
}

static const char *spaces(const char *p, const char *end)
{
    while (p < end && isspace((unsigned char)*p))
        ++p;
    return p;
}

static int equal_slice(SvgXmlSlice slice, const char *s, size_t n)
{
    return slice.length == n && (!n || memcmp(slice.bytes, s, n) == 0);
}

static unsigned char *attribute_value(const SvgXmlToken *t, const char *name, size_t n, uint32_t *length)
{
    uint32_t i;
    for (i = 0u; i < t->attribute_count; ++i) {
        const SvgXmlAttribute *a = &t->attributes[i];
        if (a->namespace_kind == 0u && equal_slice(a->name, name, n))
            return fe_svg_xml_decode(a->value.bytes, a->value.length, length);
    }
    return 0;
}

static int word_matches(const unsigned char *s, uint32_t n, const char *word, size_t length)
{
    uint32_t i = 0u;
    while (i < n) {
        uint32_t start;
        while (i < n && isspace(s[i]))
            ++i;
        start = i;
        while (i < n && !isspace(s[i]))
            ++i;
        if (i - start == length && memcmp(s + start, word, length) == 0)
            return 1;
    }
    return 0;
}

static int attribute_match(const SvgXmlToken *t, const char *p, const char *end)
{
    const char *name = spaces(p, end), *last = name_end(name, end), *value, *value_end;
    unsigned char *actual;
    uint32_t length;
    char op = 0;
    int result = 0;
    if (name == last)
        return 0;
    p = spaces(last, end);
    actual = attribute_value(t, name, (size_t)(last - name), &length);
    if (!actual)
        return 0;
    if (p == end) {
        free(actual);
        return 1;
    }
    if (*p != '=')
        op = *p++;
    if (p >= end || *p++ != '=') {
        free(actual);
        return 0;
    }
    p = spaces(p, end);
    if (p < end && (*p == '\'' || *p == '"')) {
        char quote = *p++;
        value = p;
        while (p < end && *p != quote)
            ++p;
        value_end = p;
        if (p == end)
            goto done;
        ++p;
    } else {
        value = p;
        p = name_end(p, end);
        value_end = p;
    }
    if (spaces(p, end) != end || value == value_end)
        goto done;
    {
        size_t n = (size_t)(value_end - value);
        if (!op)
            result = length == n && memcmp(actual, value, n) == 0;
        else if (op == '~')
            result = word_matches(actual, length, value, n);
        else if (op == '|')
            result = length >= n && memcmp(actual, value, n) == 0 && (length == n || actual[n] == '-');
        else if (op == '^')
            result = length >= n && memcmp(actual, value, n) == 0;
        else if (op == '$')
            result = length >= n && memcmp(actual + length - n, value, n) == 0;
        else if (op == '*') {
            uint32_t i;
            for (i = 0u; i + n <= length; ++i)
                if (memcmp(actual + i, value, n) == 0) {
                    result = 1;
                    break;
                }
        }
    }
done:
    free(actual);
    return result;
}

static uint32_t previous_sibling(const OtSvgDocument *doc, uint32_t node)
{
    return doc->nodes[node].previous;
}

static int compound(const OtSvgDocument *doc, uint32_t node, const char *p, const char *end,
                    uint32_t specificity[3], int negation);

static int pseudo(const OtSvgDocument *doc, uint32_t node, const char *name, size_t length,
                  const char **cursor, const char *end, uint32_t specificity[3], int negation)
{
    uint32_t previous = previous_sibling(doc, node), parent = doc->nodes[node].parent;
    int first = previous == 0xffffffffu;
    int last = parent == 0xffffffffu || doc->nodes[node].end >= doc->nodes[parent].end;
    if (length == 3u && memcmp(name, "not", 3u) == 0) {
        const char *p = *cursor, *start;
        uint32_t nested[3] = {0u, 0u, 0u};
        int match;
        if (negation || p >= end || *p++ != '(')
            return -1;
        start = p;
        while (p < end && *p != ')')
            ++p;
        if (p == end || start == p)
            return -1;
        match = compound(doc, node, start, p, nested, 1);
        if (match < 0)
            return -1;
        specificity[0] += nested[0];
        specificity[1] += nested[1];
        specificity[2] += nested[2];
        *cursor = p + 1;
        return !match;
    }
    ++specificity[1];
    if (length == 4u && memcmp(name, "root", 4u) == 0)
        return parent == 0xffffffffu;
    if (length == 11u && memcmp(name, "first-child", 11u) == 0)
        return first && parent != 0xffffffffu;
    if (length == 10u && memcmp(name, "last-child", 10u) == 0)
        return last && parent != 0xffffffffu;
    if (length == 10u && memcmp(name, "only-child", 10u) == 0)
        return first && last && parent != 0xffffffffu;
    return -1;
}

static int compound(const OtSvgDocument *doc, uint32_t node, const char *p, const char *end,
                    uint32_t specificity[3], int negation)
{
    const SvgXmlToken *t = &doc->nodes[node].token;
    int matched = 1, any = 0;
    if (p < end && (*p == '*' || name_char((unsigned char)*p))) {
        if (*p == '*')
            ++p;
        else {
            const char *start = p;
            p = name_end(p, end);
            ++specificity[2];
            if (!fe_svg_xml_name_equals(t->name, "")) {
                uint32_t i = t->name.length;
                while (i && t->name.bytes[i - 1u] != ':')
                    --i;
                matched = t->name.length - i == (size_t)(p - start) &&
                          memcmp(t->name.bytes + i, start, (size_t)(p - start)) == 0;
            } else
                matched = 0;
        }
        any = 1;
    }
    while (p < end) {
        char kind = *p++;
        const char *start = p, *stop;
        any = 1;
        if (kind == '#' || kind == '.') {
            unsigned char *value;
            uint32_t length;
            stop = name_end(p, end);
            if (stop == p)
                return -1;
            if (kind == '#')
                ++specificity[0];
            else
                ++specificity[1];
            value = attribute_value(t, kind == '#' ? "id" : "class", kind == '#' ? 2u : 5u, &length);
            if (!value)
                matched = 0;
            else {
                if (kind == '#' ? !(length == (size_t)(stop - p) && memcmp(value, p, length) == 0)
                                : !word_matches(value, length, p, (size_t)(stop - p)))
                    matched = 0;
                free(value);
            }
            p = stop;
        } else if (kind == '[') {
            char quote = 0;
            while (p < end && (quote || *p != ']')) {
                if (quote && *p == quote)
                    quote = 0;
                else if (!quote && (*p == '\'' || *p == '"'))
                    quote = *p;
                ++p;
            }
            if (p == end)
                return -1;
            ++specificity[1];
            if (!attribute_match(t, start, p))
                matched = 0;
            ++p;
        } else if (kind == ':') {
            int result;
            stop = name_end(p, end);
            if (stop == p)
                return -1;
            result = pseudo(doc, node, p, (size_t)(stop - p), &stop, end, specificity, negation);
            if (result < 0)
                return -1;
            if (!result)
                matched = 0;
            p = stop;
        } else
            return -1;
    }
    return any ? matched : -1;
}

static int match_parts(const OtSvgDocument *doc, uint32_t node, const SelectorPart *parts, uint32_t index,
                       uint32_t specificity[3], uint32_t *visits)
{
    uint32_t local[3] = {0u, 0u, 0u}, candidate;
    char relation = parts[index].relation;
    if (++*visits > FE_SVG_NODE_LIMIT * 8u ||
        compound(doc, node, parts[index].start, parts[index].end, local, 0) <= 0)
        return 0;
    if (index) {
        candidate =
            relation == '+' || relation == '~' ? previous_sibling(doc, node) : doc->nodes[node].parent;
        while (candidate != 0xffffffffu) {
            uint32_t preceding[3] = {0u, 0u, 0u};
            if (match_parts(doc, candidate, parts, index - 1u, preceding, visits)) {
                local[0] += preceding[0];
                local[1] += preceding[1];
                local[2] += preceding[2];
                break;
            }
            if (relation == '>' || relation == '+')
                return 0;
            candidate = relation == '~' ? previous_sibling(doc, candidate) : doc->nodes[candidate].parent;
        }
        if (candidate == 0xffffffffu)
            return 0;
    }
    memcpy(specificity, local, sizeof(local));
    return 1;
}

int fe_svg_css_selector(const OtSvgDocument *doc, uint32_t node, const char *selector, uint32_t length,
                         uint32_t specificity[3])
{
    SelectorPart parts[64];
    const char *p = selector, *end = selector + length;
    uint32_t count = 0u, visits = 0u;
    char relation = 0;
    while (p < end) {
        const char *start = p;
        unsigned int brackets = 0u, parens = 0u;
        char quote = 0;
        while (p < end) {
            char c = *p;
            if (quote) {
                if (c == quote)
                    quote = 0;
            } else if (c == '\'' || c == '"')
                quote = c;
            else if (c == '[')
                ++brackets;
            else if (c == ']' && brackets)
                --brackets;
            else if (c == '(')
                ++parens;
            else if (c == ')' && parens)
                --parens;
            else if (!brackets && !parens && (isspace((unsigned char)c) || c == '>' || c == '+' || c == '~'))
                break;
            ++p;
        }
        if (p == start || count == 64u || quote || brackets || parens)
            return 0;
        parts[count].start = start;
        parts[count].end = p;
        parts[count++].relation = relation;
        p = spaces(p, end);
        if (p == end)
            break;
        if (*p == '>' || *p == '+' || *p == '~') {
            relation = *p++;
            p = spaces(p, end);
        } else
            relation = ' ';
        if (p == end)
            return 0;
    }
    return count && match_parts(doc, node, parts, count - 1u, specificity, &visits);
}
