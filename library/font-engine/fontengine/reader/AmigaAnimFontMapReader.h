#ifndef FE_AMIGA_ANIMFONT_MAP_READER_H
#define FE_AMIGA_ANIMFONT_MAP_READER_H

#include "fontengine/abi/FontEngineAmigaReaderAbi.h"

FontEngineStatus font_engine_open_amiga_animfont_map(const unsigned char *bytes, uint32_t byte_count,
                                                            FontEngineAmigaAnimFontMapView **out_view);
void font_engine_close_amiga_animfont_map(FontEngineAmigaAnimFontMapView *view);
FontEngineStatus font_engine_amiga_animfont_map_info(const FontEngineAmigaAnimFontMapView *view,
                                                            FontEngineAmigaAnimFontMapInfo *out_info);
FontEngineStatus
font_engine_amiga_animfont_map_glyph_at(const FontEngineAmigaAnimFontMapView *view, uint32_t index,
                                            FontEngineAmigaAnimFontMapGlyph *out_glyph);
FontEngineStatus
font_engine_amiga_animfont_map_find_glyph(const FontEngineAmigaAnimFontMapView *view,
                                              uint32_t codepoint,
                                              FontEngineAmigaAnimFontMapGlyph *out_glyph);

#endif
