#include "fontengine/core/FontEngineSfntSvg.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

struct SvgCssValue {
    char *name, *value;
    uint32_t specificity[3];
    int important;
    SvgCssValue *next;
};

struct SvgCssRule {
    char *selector, *declarations;
    SvgCssRule *next;
};

static char *copy_text(const char *text, size_t length)
{
    char *copy = (char *)malloc(length + 1u);
    if (copy) {
        memcpy(copy, text, length);
        copy[length] = 0;
    }
    return copy;
}

static int specificity_compare(const uint32_t a[3], const uint32_t b[3])
{
    uint32_t i;
    for (i = 0u; i < 3u; ++i)
        if (a[i] != b[i])
            return a[i] > b[i] ? 1 : -1;
    return 0;
}

void fe_svg_css_values_release(SvgCssValue *value)
{
    while (value) {
        SvgCssValue *next = value->next;
        free(value->name);
        free(value->value);
        free(value);
        value = next;
    }
}

void fe_svg_css_release(SvgCssRule *rule)
{
    while (rule) {
        SvgCssRule *next = rule->next;
        free(rule->selector);
        free(rule->declarations);
        free(rule);
        rule = next;
    }
}

/* CSS declaration values may contain quoted strings and parenthesized URLs. */
static const char *separator(const char *p, const char *end, char delimiter)
{
    char quote = 0;
    unsigned int depth = 0u;
    while (p < end) {
        char c = *p;
        if (c == '\\' && p + 1 < end) {
            p += 2;
            continue;
        }
        if (quote) {
            if (c == quote)
                quote = 0;
        } else if (c == '\'' || c == '"')
            quote = c;
        else if (c == '(' || c == '[')
            ++depth;
        else if ((c == ')' || c == ']') && depth)
            --depth;
        else if (!depth && c == delimiter)
            break;
        ++p;
    }
    return p;
}

static void trim(const char **begin, const char **end)
{
    while (*begin < *end && isspace((unsigned char)**begin))
        ++*begin;
    while (*end > *begin && isspace((unsigned char)(*end)[-1]))
        --*end;
}

static int equal_property(const char *a, const char *b, size_t length)
{
    size_t i;
    if (strlen(b) != length)
        return 0;
    if (length >= 2u && a[0] == '-' && a[1] == '-')
        return memcmp(a, b, length) == 0;
    for (i = 0u; i < length; ++i)
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i]))
            return 0;
    return 1;
}

static int strip_comments(char *css, size_t length)
{
    size_t i = 0u;
    while (i < length) {
        if (i + 2u <= length && css[i] == '/' && css[i + 1u] == '*') {
            size_t start = i;
            i += 2u;
            while (i + 2u <= length && !(css[i] == '*' && css[i + 1u] == '/'))
                ++i;
            if (i + 2u > length)
                return 0;
            i += 2u;
            memset(css + start, ' ', i - start);
        } else if (css[i] == '\'' || css[i] == '"') {
            char quote = css[i++];
            while (i < length && css[i] != quote) {
                if (css[i] == '\\' && i + 1u < length)
                    ++i;
                ++i;
            }
            if (i < length)
                ++i;
        } else
            ++i;
    }
    return 1;
}

static const char *block_end(const char *p, const char *end)
{
    unsigned int depth = 1u;
    while (p < end) {
        const char *next = separator(p, end, '}');
        const char *open = separator(p, next, '{');
        if (open < next) {
            ++depth;
            p = open + 1;
        } else {
            if (next == end || --depth == 0u)
                return next;
            p = next + 1;
        }
    }
    return end;
}

static int media_matches(const char *p, const char *end)
{
    while (p < end) {
        const char *next = separator(p, end, ','), *first = p, *last = next;
        trim(&first, &last);
        if ((last - first == 3 && memcmp(first, "all", 3u) == 0) ||
            (last - first == 6 && memcmp(first, "screen", 6u) == 0))
            return 1;
        p = next < end ? next + 1 : end;
    }
    return 0;
}

static int parse_rules(SvgCssRule ***tail, const char *p, const char *end, unsigned int depth)
{
    if (depth > 16u)
        return 0;
    while (p < end) {
        const char *open = separator(p, end, '{'), *statement = separator(p, open, ';');
        const char *close, *selector, *selector_end, *next;
        if (statement < open) {
            p = statement + 1;
            continue;
        }
        if (open == end)
            break;
        close = block_end(open + 1, end);
        if (close == end)
            break;
        selector = p;
        selector_end = open;
        trim(&selector, &selector_end);
        if (selector_end - selector >= 6 && memcmp(selector, "@media", 6u) == 0 &&
            (selector + 6 == selector_end || isspace((unsigned char)selector[6]))) {
            if (media_matches(selector + 6, selector_end) && !parse_rules(tail, open + 1, close, depth + 1u))
                return 0;
        } else
            while (selector < selector_end && *selector != '@') {
                const char *split = separator(selector, selector_end, ',');
                const char *first = selector, *last = split;
                SvgCssRule *rule;
                trim(&first, &last);
                next = split < selector_end ? split + 1 : selector_end;
                if (first < last) {
                    rule = (SvgCssRule *)calloc(1u, sizeof(*rule));
                    if (!rule)
                        return 0;
                    rule->selector = copy_text(first, (size_t)(last - first));
                    rule->declarations = copy_text(open + 1, (size_t)(close - open - 1));
                    if (!rule->selector || !rule->declarations) {
                        fe_svg_css_release(rule);
                        return 0;
                    }
                    **tail = rule;
                    *tail = &rule->next;
                }
                selector = next;
            }
        p = close + 1;
    }
    return 1;
}

static int declaration(const char **cursor, const char *end, const char **key, size_t *key_length,
                       const char **value, size_t *value_length, int *important)
{
    const char *p = *cursor, *stop, *colon, *key_end, *value_end, *bang;
    while (p < end) {
        stop = separator(p, end, ';');
        colon = separator(p, stop, ':');
        *cursor = stop < end ? stop + 1 : end;
        if (colon < stop) {
            *key = p;
            key_end = colon;
            trim(key, &key_end);
            *value = colon + 1;
            value_end = stop;
            trim(value, &value_end);
            *important = 0;
            bang = value_end;
            while (bang > *value && bang[-1] != '!')
                --bang;
            if (bang > *value) {
                const char *word = bang, *word_end = value_end;
                trim(&word, &word_end);
                if (!equal_property(word, "important", (size_t)(word_end - word)))
                    bang = *value;
            }
            if (bang > *value) {
                --bang;
                value_end = bang;
                trim(value, &value_end);
                *important = 1;
            }
            *key_length = (size_t)(key_end - *key);
            *value_length = (size_t)(value_end - *value);
            if (*key_length && *value_length)
                return 1;
        }
        p = *cursor;
    }
    return 0;
}

/* Strip XML CDATA and comments while preserving CSS source order. */
int fe_svg_css_add_xml(SvgCssRule **rules, const unsigned char *text, uint32_t length)
{
    char *css;
    size_t used = 0u, i = 0u;
    SvgCssRule **tail = rules;
    while (*tail)
        tail = &(*tail)->next;
    css = (char *)malloc((size_t)length + 1u);
    if (!css)
        return 0;
    while (i < length) {
        const unsigned char *part;
        unsigned char *decoded;
        uint32_t n;
        size_t start;
        if (i + 9u <= length && memcmp(text + i, "<![CDATA[", 9u) == 0) {
            i += 9u;
            start = i;
            while (i + 3u <= length && memcmp(text + i, "]]>", 3u) != 0)
                ++i;
            if (i + 3u > length)
                goto fail;
            memcpy(css + used, text + start, i - start);
            used += i - start;
            i += 3u;
        } else if (i + 4u <= length && memcmp(text + i, "<!--", 4u) == 0) {
            i += 4u;
            while (i + 3u <= length && memcmp(text + i, "-->", 3u) != 0)
                ++i;
            if (i + 3u > length)
                goto fail;
            i += 3u;
        } else {
            start = i;
            while (i < length && text[i] != '<')
                ++i;
            if (start == i)
                goto fail;
            part = text + start;
            decoded = fe_svg_xml_decode(part, (uint32_t)(i - start), &n);
            if (!decoded)
                goto fail;
            memcpy(css + used, decoded, n);
            used += n;
            free(decoded);
        }
    }
    if (!strip_comments(css, used))
        goto fail;
    css[used] = 0;
    if (!parse_rules(&tail, css, css + used, 0u))
        goto fail;
    free(css);
    return 1;
fail:
    free(css);
    return 0;
}

static int set_value(SvgCssValue **values, const char *key, size_t key_length, const char *value,
                     size_t value_length, const uint32_t specificity[3], int important)
{
    SvgCssValue *entry;
    for (entry = *values; entry; entry = entry->next) {
        if (equal_property(key, entry->name, key_length)) {
            char *replacement;
            if (entry->important > important ||
                (entry->important == important && specificity_compare(entry->specificity, specificity) > 0))
                return 1;
            replacement = copy_text(value, value_length);
            if (!replacement)
                return 0;
            free(entry->value);
            entry->value = replacement;
            entry->important = important;
            memcpy(entry->specificity, specificity, sizeof(entry->specificity));
            return 1;
        }
    }
    entry = (SvgCssValue *)calloc(1u, sizeof(*entry));
    if (!entry)
        return 0;
    entry->name = copy_text(key, key_length);
    entry->value = copy_text(value, value_length);
    if (!entry->name || !entry->value) {
        fe_svg_css_values_release(entry);
        return 0;
    }
    entry->important = important;
    memcpy(entry->specificity, specificity, sizeof(entry->specificity));
    entry->next = *values;
    *values = entry;
    return 1;
}

int fe_svg_css_apply(OtSvgDocument *doc, SvgCssRule *rules)
{
    SvgCssRule *rule;
    uint32_t i;
    for (rule = rules; rule; rule = rule->next) {
        for (i = 0u; i < doc->count; ++i) {
            uint32_t specificity[3] = {0u, 0u, 0u};
            const char *p, *end, *key, *value;
            size_t key_length, value_length;
            int important;
            if (!fe_svg_css_selector(doc, i, rule->selector, (uint32_t)strlen(rule->selector), specificity))
                continue;
            p = rule->declarations;
            end = p + strlen(p);
            while (declaration(&p, end, &key, &key_length, &value, &value_length, &important))
                if (!set_value(&doc->nodes[i].css, key, key_length, value, value_length, specificity,
                               important))
                    return 0;
        }
    }
    for (i = 0u; i < doc->count; ++i) {
        const SvgXmlAttribute *attribute = fe_svg_xml_attribute(&doc->nodes[i].token, "style");
        const char *p, *end, *key, *value;
        uint32_t length, specificity[3] = {UINT32_MAX, 0u, 0u};
        size_t key_length, value_length;
        unsigned char *decoded;
        int important, ok = 1;
        if (!attribute)
            continue;
        decoded = fe_svg_xml_decode(attribute->value.bytes, attribute->value.length, &length);
        if (!decoded)
            return 0;
        if (strip_comments((char *)decoded, length)) {
            p = (const char *)decoded;
            end = p + length;
            while (declaration(&p, end, &key, &key_length, &value, &value_length, &important)) {
                if (!set_value(&doc->nodes[i].css, key, key_length, value, value_length, specificity,
                               important)) {
                    ok = 0;
                    break;
                }
            }
        }
        free(decoded);
        if (!ok)
            return 0;
    }
    return 1;
}

int fe_svg_css_property(const OtSvgDocument *doc, uint32_t node, const char *name, char *out,
                         uint32_t capacity)
{
    SvgCssValue *entry;
    if (!doc || node >= doc->count)
        return 0;
    for (entry = doc->nodes[node].css; entry; entry = entry->next) {
        size_t n;
        if (!equal_property(entry->name, name, strlen(entry->name)))
            continue;
        n = strlen(entry->value);
        if (n >= capacity)
            return -1;
        memcpy(out, entry->value, n + 1u);
        return entry->important ? 2 : 1;
    }
    return 0;
}
