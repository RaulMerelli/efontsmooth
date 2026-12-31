#ifndef FE_SUN_NEWS_READER_H
#define FE_SUN_NEWS_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_sun_news_11(const unsigned char *bytes, uint32_t byte_count,
                                                     FontEngineSunNewsView **out_view);
FontEngineStatus font_engine_open_sun_news(const unsigned char *bytes, uint32_t byte_count,
                                                  FontEngineSunNewsView **out_view);
void font_engine_close_sun_news(FontEngineSunNewsView *view);
FontEngineStatus font_engine_sun_news_info(const FontEngineSunNewsView *view,
                                                  FontEngineSunNewsInfo *out_info);
FontEngineStatus font_engine_sun_news_glyph(const FontEngineSunNewsView *view, uint32_t index,
                                                   FontEngineSunNewsGlyphInfo *out_info,
                                                   unsigned char *coverage, uint32_t capacity,
                                                   uint32_t *out_required);

#endif
