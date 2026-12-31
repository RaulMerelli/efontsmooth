#ifndef FE_PFM_FONT_READER_H
#define FE_PFM_FONT_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_pfm(const unsigned char *bytes, uint32_t byte_count,
                                             FontEnginePfmView **out_view);
void font_engine_close_pfm(FontEnginePfmView *view);
FontEngineStatus font_engine_pfm_info(const FontEnginePfmView *view,
                                             FontEnginePfmInfo *out_info);
FontEngineStatus font_engine_pfm_glyph_at(const FontEnginePfmView *view, uint32_t index,
                                                 FontEnginePfmGlyphInfo *out_info);
FontEngineStatus font_engine_pfm_kerning(const FontEnginePfmView *view, uint32_t left_glyph,
                                                uint32_t right_glyph, double *out_adjustment);

FontEngineStatus font_engine_pfm_extended_metrics(const FontEnginePfmView *view,
                                                         FontEnginePfmExtendedMetrics *out_metrics);
FontEngineStatus font_engine_pfm_origin(const FontEnginePfmView *view, uint32_t glyph,
                                               int32_t *out_origin);
FontEngineStatus font_engine_pfm_track(const FontEnginePfmView *view, uint32_t index,
                                              FontEnginePfmTrack *out_track);
FontEngineStatus font_engine_pfm_track_value(const FontEnginePfmView *view, int32_t degree,
                                                    double size_device, double *out_value);

#endif
