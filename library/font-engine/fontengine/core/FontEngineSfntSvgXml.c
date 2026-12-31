#include "fontengine/core/FontEngineSfntSvg.h"

#include <stdlib.h>
#include <string.h>

int fe_ot_svg_read_document(const unsigned char *bytes, uint32_t size, OtSvgDocument *doc)
{
    SvgXmlScanner scanner;
    SvgXmlToken token;
    uint32_t stack[64], last_child[66], capacity = 0u;
    SvgCssRule *rules = 0;
    uint32_t i;
    int result, ok = 0;
    memset(&scanner, 0, sizeof(scanner));
    memset(last_child, 0xff, sizeof(last_child));
    scanner.bytes = bytes;
    scanner.length = size;
    if (size >= 3u && memcmp(bytes, "\xef\xbb\xbf", 3u) == 0)
        scanner.position = 3u;
    while ((result = fe_svg_xml_next(&scanner, &token)) > 0) {
        if (token.kind == 1u) {
            OtSvgNode *node;
            uint32_t index = doc->count;
            uint32_t depth = scanner.depth - (token.self_closing ? 0u : 1u);
            if (index >= FE_SVG_NODE_LIMIT)
                return 0;
            if (index == capacity) {
                OtSvgNode *grown;
                capacity = capacity == 0u ? 32u : capacity * 2u;
                if (capacity > FE_SVG_NODE_LIMIT)
                    capacity = FE_SVG_NODE_LIMIT;
                grown = (OtSvgNode *)realloc(doc->nodes, (size_t)capacity * sizeof(*grown));
                if (grown == 0)
                    return 0;
                doc->nodes = grown;
            }
            node = &doc->nodes[doc->count++];
            node->token = token;
            node->end = doc->count;
            node->previous = last_child[depth];
            last_child[depth] = index;
            last_child[depth + 1u] = 0xffffffffu;
            node->css = 0;
            node->text_start = node->text_end = 0u;
            if (!token.self_closing && fe_svg_xml_name_equals(token.name, "style"))
                node->text_start = scanner.position;
            node->parent = scanner.depth > (token.self_closing ? 0u : 1u)
                               ? stack[scanner.depth - (token.self_closing ? 1u : 2u)]
                               : 0xffffffffu;
            if (!token.self_closing)
                stack[scanner.depth - 1u] = index;
        } else {
            OtSvgNode *node = &doc->nodes[stack[scanner.depth]];
            node->end = doc->count;
            if (node->text_start) {
                uint32_t end = scanner.position;
                while (end > node->text_start && bytes[end - 1u] != '<')
                    --end;
                if (end <= node->text_start)
                    goto done;
                node->text_end = end - 1u;
            }
        }
    }
    if (result != 0 || !doc->count || !fe_svg_xml_name_equals(doc->nodes[0].token.name, "svg"))
        goto done;
    for (i = 0u; i < doc->count; ++i) {
        OtSvgNode *node = &doc->nodes[i];
        char type[64], media[128];
        int t, m;
        if (!node->text_start)
            continue;
        t = fe_ot_svg_attribute(&node->token, "type", type, sizeof(type));
        m = fe_ot_svg_attribute(&node->token, "media", media, sizeof(media));
        if (t < 0 || m < 0)
            goto done;
        if ((t && strcmp(type, "text/css")) || (m && strcmp(media, "all") && strcmp(media, "screen")))
            continue;
        if (!fe_svg_css_add_xml(&rules, bytes + node->text_start, node->text_end - node->text_start))
            goto done;
    }
    ok = fe_svg_css_apply(doc, rules);
done:
    fe_svg_css_release(rules);
    return ok;
}

void fe_ot_svg_release_document(OtSvgDocument *doc)
{
    uint32_t i;
    for (i = 0u; i < doc->count; ++i)
        fe_svg_css_values_release(doc->nodes[i].css);
    free(doc->nodes);
    doc->nodes = 0;
    doc->count = 0u;
}
