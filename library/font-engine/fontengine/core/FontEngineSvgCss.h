#ifndef FONT_ENGINE_SVG_CSS_H
#define FONT_ENGINE_SVG_CSS_H

#include <stdint.h>

struct OtSvgDocument;
struct SvgXmlToken;
typedef struct SvgCssRule SvgCssRule;
typedef struct SvgCssValue SvgCssValue;

int fe_svg_css_selector(const struct OtSvgDocument *doc, uint32_t node, const char *selector,
                         uint32_t length, uint32_t specificity[3]);
int fe_svg_css_add_xml(SvgCssRule **rules, const unsigned char *text, uint32_t length);
void fe_svg_css_release(SvgCssRule *rules);
int fe_svg_css_apply(struct OtSvgDocument *doc, SvgCssRule *rules);
void fe_svg_css_values_release(SvgCssValue *values);
int fe_svg_css_property(const struct OtSvgDocument *doc, uint32_t node, const char *name, char *out,
                         uint32_t capacity);
int fe_svg_css_variables(const struct OtSvgDocument *doc, uint32_t node, const char *value, char *out,
                          uint32_t capacity);

#endif
