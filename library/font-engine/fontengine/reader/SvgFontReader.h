#ifndef FE_SVG_FONT_READER_H
#define FE_SVG_FONT_READER_H

#include "fontengine/abi/FontEngineSvgFontReaderAbi.h"

FontEngineStatus font_engine_open_svg_font(const unsigned char *bytes, uint32_t byte_count,
                                                  FontEngineSvgFontView **out_view);
void font_engine_close_svg_font(FontEngineSvgFontView *view);
FontEngineStatus font_engine_svg_font_info(const FontEngineSvgFontView *view,
                                                  FontEngineSvgFontInfo *out_info);
FontEngineStatus font_engine_svg_font_glyph(const FontEngineSvgFontView *view, uint32_t index,
                                                   FontEngineSvgGlyphInfo *out_info);
FontEngineStatus font_engine_svg_font_find_glyph(const FontEngineSvgFontView *view,
                                                        const unsigned char *unicode_utf8,
                                                        uint32_t unicode_length, uint32_t *out_index);
FontEngineStatus font_engine_svg_font_glyph_command(const FontEngineSvgFontView *view,
                                                           uint32_t glyph_index, uint32_t command_index,
                                                           FontEngineSvgPathCommand *out_command);
FontEngineStatus font_engine_svg_font_missing_command(const FontEngineSvgFontView *view,
                                                             uint32_t command_index,
                                                             FontEngineSvgPathCommand *out_command);

#endif
