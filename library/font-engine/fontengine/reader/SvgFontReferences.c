#include "fontengine/reader/SvgFontReaderInternal.h"

#include <stdlib.h>
#include <string.h>

typedef struct SvgReference {
    unsigned char *id;
    uint32_t length, offset;
    uint32_t binding_offset, binding_count;
} SvgReference;

struct SvgReferenceIndex {
    SvgReference *entries;
    uint32_t count, capacity;
    SvgXmlBinding *bindings;
    uint32_t binding_count, binding_capacity;
    uint32_t last_binding_offset, last_binding_count;
};

static int compare_id(const void *left, const void *right)
{
    const SvgReference *a = (const SvgReference *)left, *b = (const SvgReference *)right;
    uint32_t n = a->length < b->length ? a->length : b->length;
    int cmp = memcmp(a->id, b->id, n);
    return cmp ? cmp : a->length < b->length ? -1 : a->length > b->length ? 1 : 0;
}

void fe_svg_font_clear_references(FontEngineSvgFontView *view)
{
    struct SvgReferenceIndex *index;
    uint32_t i;
    if (view == 0 || view->references == 0)
        return;
    index = view->references;
    for (i = 0u; i < index->count; ++i)
        free(index->entries[i].id);
    free(index->entries);
    free(index->bindings);
    free(index);
    view->references = 0;
}

static int save_bindings(struct SvgReferenceIndex *index, const SvgXmlScanner *scanner,
                         const SvgXmlToken *token, SvgReference *entry)
{
    /* The referenced element's own declarations are parsed again on entry. */
    uint32_t n = token->self_closing ? scanner->binding_count : scanner->binding_marks[scanner->depth - 1u];
    if (n != 0u && (n != index->last_binding_count ||
                    memcmp(index->bindings + index->last_binding_offset, scanner->bindings,
                           (size_t)n * sizeof(scanner->bindings[0])) != 0)) {
        uint32_t needed, capacity;
        SvgXmlBinding *grown;
        if (n > 1000000u - index->binding_count)
            return 0;
        needed = index->binding_count + n;
        if (needed > index->binding_capacity) {
            capacity = index->binding_capacity ? index->binding_capacity : 64u;
            while (capacity < needed)
                capacity = capacity > 500000u ? 1000000u : capacity * 2u;
            grown = (SvgXmlBinding *)realloc(index->bindings, (size_t)capacity * sizeof(*grown));
            if (grown == 0)
                return 0;
            index->bindings = grown;
            index->binding_capacity = capacity;
        }
        index->last_binding_offset = index->binding_count;
        index->last_binding_count = n;
        memcpy(index->bindings + index->binding_count, scanner->bindings,
               (size_t)n * sizeof(scanner->bindings[0]));
        index->binding_count = needed;
    }
    entry->binding_offset = n ? index->last_binding_offset : 0u;
    entry->binding_count = n;
    return 1;
}

static int build_index(FontEngineSvgFontView *view, const unsigned char *document, uint32_t length)
{
    SvgXmlScanner scanner;
    SvgXmlToken token;
    struct SvgReferenceIndex *index;
    int result;
    if (view->references != 0)
        return 1;
    index = (struct SvgReferenceIndex *)calloc(1u, sizeof(*index));
    if (index == 0)
        return 0;
    view->references = index;
    memset(&scanner, 0, sizeof(scanner));
    scanner.bytes = document;
    scanner.length = length;
    if (length >= 3u && document[0] == 0xefu && document[1] == 0xbbu && document[2] == 0xbfu)
        scanner.position = 3u;
    while ((result = fe_svg_xml_next(&scanner, &token)) > 0) {
        const SvgXmlAttribute *attribute;
        SvgReference *entry;
        if (token.kind != 1u || token.name.length == 0u ||
            (attribute = fe_svg_xml_attribute(&token, "id")) == 0)
            continue;
        if (index->count == 100000u)
            return 0;
        if (index->count == index->capacity) {
            uint32_t capacity = index->capacity ? index->capacity * 2u : 64u;
            SvgReference *grown;
            if (capacity > 100000u)
                capacity = 100000u;
            grown = (SvgReference *)realloc(index->entries, (size_t)capacity * sizeof(*grown));
            if (grown == 0)
                return 0;
            index->entries = grown;
            index->capacity = capacity;
        }
        entry = &index->entries[index->count];
        entry->id = fe_svg_xml_decode(attribute->value.bytes, attribute->value.length, &entry->length);
        if (entry->id == 0 || entry->length == 0u) {
            free(entry->id);
            return 0;
        }
        entry->offset = (uint32_t)(token.name.bytes - document) - 1u;
        if (!save_bindings(index, &scanner, &token, entry)) {
            free(entry->id);
            return 0;
        }
        ++index->count;
    }
    if (result < 0)
        return 0;
    if (index->count > 1u)
        qsort(index->entries, index->count, sizeof(index->entries[0]), compare_id);
    {
        uint32_t i;
        for (i = 1u; i < index->count; ++i)
            if (compare_id(&index->entries[i - 1u], &index->entries[i]) == 0)
                return 0;
    }
    return 1;
}

static int number_attribute(const SvgXmlToken *token, const char *name, double *value)
{
    const SvgXmlAttribute *attribute = fe_svg_xml_attribute(token, name);
    unsigned char *text;
    uint32_t length, pos = 0u;
    int ok;
    *value = 0.0;
    if (attribute == 0)
        return 1;
    text = fe_svg_xml_decode(attribute->value.bytes, attribute->value.length, &length);
    if (text == 0)
        return 0;
    ok = fe_svg_font_parse_number(text, length, &pos, value, 0);
    while (pos < length && text[pos] <= 32u)
        ++pos;
    free(text);
    return ok && pos == length && *value >= -1.0e12 && *value <= 1.0e12;
}

static int append_path(const SvgXmlToken *token, const SvgTransform *transform,
                       FontEngineSvgPathCommand **commands, uint32_t *count, uint32_t *capacity,
                       uint32_t *total)
{
    const SvgXmlAttribute *attribute = fe_svg_xml_attribute(token, "d");
    unsigned char *text;
    uint32_t length, start = *count;
    int ok;
    if (attribute == 0)
        return 1;
    text = fe_svg_xml_decode(attribute->value.bytes, attribute->value.length, &length);
    if (text == 0)
        return 0;
    ok = length == 0u || fe_svg_font_parse_path(text, length, commands, count, capacity,
                                                 start + SVG_FONT_MAX_PATH_COMMANDS - *total);
    free(text);
    if (!ok || *count - start > SVG_FONT_MAX_PATH_COMMANDS - *total ||
        !fe_svg_transform_commands(transform, *commands, start, *count))
        return 0;
    *total += *count - start;
    return 1;
}

static int is_shape(SvgXmlSlice name)
{
    return fe_svg_xml_name_equals(name, "rect") || fe_svg_xml_name_equals(name, "circle") ||
           fe_svg_xml_name_equals(name, "ellipse") || fe_svg_xml_name_equals(name, "line") ||
           fe_svg_xml_name_equals(name, "polygon") || fe_svg_xml_name_equals(name, "polyline");
}

static int append_reference(FontEngineSvgFontView *view, const unsigned char *document, uint32_t length,
                            const SvgXmlToken *use, const SvgTransform *parent, int inherited_hidden,
                            FontEngineSvgPathCommand **commands, uint32_t *count, uint32_t *capacity,
                            uint32_t *total, uint32_t *chain, uint32_t chain_count)
{
    const SvgXmlAttribute *href = fe_svg_xml_attribute(use, "href");
    unsigned char *text;
    uint32_t n, low = 0u, high, offset, i, root_depth = 0u;
    SvgReference key;
    SvgXmlScanner scanner;
    SvgXmlToken token;
    SvgTransform transforms[65], translated = *parent, move;
    int visibility[65];
    double x, y;
    int result, skip = 0;
    if (href == 0 || chain_count >= 32u || !number_attribute(use, "x", &x) ||
        !number_attribute(use, "y", &y) || !build_index(view, document, length))
        return 0;
    text = fe_svg_xml_decode(href->value.bytes, href->value.length, &n);
    if (text == 0)
        return 0;
    if (n < 2u || text[0] != '#') {
        free(text);
        return 0;
    }
    key.id = text + 1u;
    key.length = n - 1u;
    high = view->references->count;
    while (low < high) {
        uint32_t mid = low + (high - low) / 2u;
        if (compare_id(&view->references->entries[mid], &key) < 0)
            low = mid + 1u;
        else
            high = mid;
    }
    if (low == view->references->count || compare_id(&view->references->entries[low], &key) != 0) {
        free(text);
        return 0;
    }
    free(text);
    offset = view->references->entries[low].offset;
    for (i = 0u; i < chain_count; ++i)
        if (chain[i] == offset)
            return 0;
    chain[chain_count++] = offset;
    fe_svg_transform_identity(&move);
    move.v[4] = x;
    move.v[5] = y;
    if (!fe_svg_transform_multiply(&translated, parent, &move))
        return 0;
    memset(&scanner, 0, sizeof(scanner));
    scanner.bytes = document + offset;
    scanner.length = length - offset;
    scanner.binding_count = view->references->entries[low].binding_count;
    if (scanner.binding_count != 0u)
        memcpy(scanner.bindings, view->references->bindings + view->references->entries[low].binding_offset,
               (size_t)scanner.binding_count * sizeof(scanner.bindings[0]));
    while ((result = fe_svg_xml_next(&scanner, &token)) > 0) {
        if (++view->reference_steps > SVG_FONT_MAX_PATH_COMMANDS)
            return 0;
        if (skip) {
            if (token.kind == 2u && scanner.depth < (uint32_t)skip)
                skip = 0;
        } else if (token.kind == 1u) {
            uint32_t depth = scanner.depth - (token.self_closing ? 0u : 1u);
            const SvgTransform *previous = depth ? &transforms[depth - 1u] : &translated;
            if (token.name.length == 0u) {
                if (!token.self_closing)
                    skip = (int)scanner.depth;
                else if (depth == 0u)
                    return 0;
                continue;
            }
            {
                int hidden = depth == 0u && fe_svg_xml_name_equals(token.name, "symbol")
                                 ? 0
                                 : fe_svg_font_display_none(&token);
                if (hidden < 0)
                    return 0;
                if (hidden) {
                    if (!token.self_closing)
                        skip = (int)scanner.depth;
                    continue;
                }
            }
            if (depth != 0u && fe_svg_font_nonrendering(token.name)) {
                if (!token.self_closing)
                    skip = (int)scanner.depth;
                continue;
            }
            if (depth >= 64u || !fe_svg_transform_parse(&token, previous, &transforms[depth]))
                return 0;
            visibility[depth] =
                fe_svg_font_visibility_hidden(&token, depth ? visibility[depth - 1u] : inherited_hidden);
            if (visibility[depth] < 0)
                return 0;
            if (depth == 0u && fe_svg_xml_name_equals(token.name, "symbol")) {
                int empty;
                if (!fe_svg_symbol_transform(&token, use, &transforms[depth], &transforms[depth], &empty))
                    return 0;
                if (empty && !token.self_closing)
                    skip = (int)scanner.depth;
            } else if (depth == 0u && fe_svg_xml_name_equals(token.name, "svg")) {
                int empty;
                if (!fe_svg_reference_svg_transform(&token, use, &transforms[depth], &transforms[depth],
                                                     &empty))
                    return 0;
                if (empty && !token.self_closing)
                    skip = (int)scanner.depth;
            } else if (fe_svg_xml_name_equals(token.name, "use")) {
                if (!append_reference(view, document, length, &token, &transforms[depth], visibility[depth],
                                      commands, count, capacity, total, chain, chain_count))
                    return 0;
                if (!token.self_closing)
                    skip = (int)scanner.depth;
            } else if (fe_svg_xml_name_equals(token.name, "path")) {
                if (!visibility[depth] &&
                    !append_path(&token, &transforms[depth], commands, count, capacity, total))
                    return 0;
            } else if (is_shape(token.name)) {
                if (!visibility[depth] &&
                    !fe_svg_font_append_shape(&token, commands, count, capacity, total, &transforms[depth]))
                    return 0;
            } else if (!fe_svg_xml_name_equals(token.name, "g") &&
                       !fe_svg_xml_name_equals(token.name, "a")) {
                if (depth == 0u)
                    return 0;
                if (!token.self_closing)
                    skip = (int)scanner.depth;
            }
        }
        if (scanner.root_closed) {
            root_depth = 1u;
            break;
        }
    }
    return result >= 0 && root_depth != 0u;
}

int fe_svg_font_append_use(FontEngineSvgFontView *view, const unsigned char *document, uint32_t length,
                            const SvgXmlToken *token, const SvgTransform *parent, int hidden,
                            FontEngineSvgPathCommand **commands, uint32_t *count, uint32_t *capacity,
                            uint32_t *total)
{
    uint32_t chain[32];
    return append_reference(view, document, length, token, parent, hidden, commands, count, capacity, total,
                            chain, 0u);
}
