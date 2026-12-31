#include "fontengine/reader/SvgFontXml.h"

#include <string.h>

/* Accept unqualified legacy documents without a declared default namespace. */
int fe_svg_xml_is_svg_element(const SvgXmlScanner *scanner, SvgXmlSlice name)
{
    uint32_t prefix = 0u, i;
    for (i = 0u; i < name.length; ++i) {
        if (name.bytes[i] == ':') {
            if (prefix != 0u || i == 0u || i + 1u == name.length)
                return 0;
            prefix = i;
        }
    }
    for (i = scanner->binding_count; i != 0u;) {
        const SvgXmlBinding *binding = &scanner->bindings[--i];
        if (binding->prefix.length == prefix && memcmp(binding->prefix.bytes, name.bytes, prefix) == 0)
            return binding->namespace_kind == FE_SVG_XML_NS_SVG;
    }
    return prefix == 0u;
}
