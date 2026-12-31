#ifndef FE_SVG_FONT_XML_H
#define FE_SVG_FONT_XML_H

#include <stdint.h>

#define FE_SVG_XML_MAX_ATTRIBUTES 64u
#define FE_SVG_XML_MAX_BINDINGS 256u
#define FE_SVG_XML_MAX_VALUE_BYTES (64u * 1024u * 1024u)
#define FE_SVG_XML_NS_NONE 0u
#define FE_SVG_XML_NS_XLINK 1u
#define FE_SVG_XML_NS_OTHER 2u
#define FE_SVG_XML_NS_SVG 3u

typedef struct SvgXmlSlice {
    const unsigned char *bytes;
    uint32_t length;
} SvgXmlSlice;

typedef struct SvgXmlAttribute {
    SvgXmlSlice name;
    SvgXmlSlice value;
    unsigned int namespace_kind;
} SvgXmlAttribute;

typedef struct SvgXmlBinding {
    SvgXmlSlice prefix;
    unsigned int namespace_kind;
} SvgXmlBinding;

typedef struct SvgXmlToken {
    uint32_t kind;
    SvgXmlSlice name;
    SvgXmlAttribute attributes[FE_SVG_XML_MAX_ATTRIBUTES];
    uint32_t attribute_count;
    int self_closing;
} SvgXmlToken;

typedef struct SvgXmlScanner {
    const unsigned char *bytes;
    uint32_t length;
    uint32_t position;
    uint32_t depth;
    SvgXmlSlice stack[64];
    SvgXmlBinding bindings[FE_SVG_XML_MAX_BINDINGS];
    uint32_t binding_count, binding_marks[64];
    int root_seen;
    int root_closed;
    int ended;
    int raw_names;
} SvgXmlScanner;

int fe_svg_xml_next(SvgXmlScanner *scanner, SvgXmlToken *token);
int fe_xml_utf8_valid(const unsigned char *bytes, uint32_t length);
int fe_svg_xml_is_svg_element(const SvgXmlScanner *scanner, SvgXmlSlice name);
int fe_svg_xml_name_equals(SvgXmlSlice name, const char *ascii_name);
const SvgXmlAttribute *fe_svg_xml_attribute(const SvgXmlToken *token, const char *ascii_name);
unsigned char *fe_svg_xml_decode(const unsigned char *bytes, uint32_t length, uint32_t *out_length);
/* Returns 1 on success, 0 for invalid encoding and -1 on allocation failure.
   The caller frees owned; UTF-8 input is borrowed. */
int fe_svg_xml_utf8(const unsigned char *bytes, uint32_t length, const unsigned char **out_bytes,
                     uint32_t *out_length, unsigned char **owned);

#endif
