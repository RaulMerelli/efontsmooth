#ifndef FE_AFM_FONT_READER_H
#define FE_AFM_FONT_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_afm(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineAfmView **out_view);
void font_engine_close_afm(FontEngineAfmView *view);
FontEngineStatus font_engine_afm_info(const FontEngineAfmView *view,
                                             FontEngineAfmInfo *out_info);
FontEngineStatus font_engine_afm_glyph_at(const FontEngineAfmView *view, uint32_t index,
                                                 FontEngineAfmGlyphInfo *out_info);
FontEngineStatus font_engine_afm_ligature_at(const FontEngineAfmView *view, uint32_t glyph_index,
                                                    uint32_t ligature_index,
                                                    FontEngineAfmLigatureInfo *out_info);
FontEngineStatus font_engine_afm_track_kern_count(const FontEngineAfmView *view,
                                                         uint32_t *out_count);
FontEngineStatus font_engine_afm_track_kern_at(const FontEngineAfmView *view, uint32_t index,
                                                      FontEngineAfmTrackKernInfo *out_info);
FontEngineStatus font_engine_afm_track_kern_value(const FontEngineAfmView *view, int32_t degree,
                                                         double point_size, double *out_value);
FontEngineStatus font_engine_afm_composite_count(const FontEngineAfmView *view,
                                                        uint32_t *out_count);
FontEngineStatus font_engine_afm_composite_at(const FontEngineAfmView *view, uint32_t index,
                                                     FontEngineAfmCompositeInfo *out_info);
FontEngineStatus font_engine_afm_composite_part_at(
    const FontEngineAfmView *view, uint32_t composite_index, uint32_t part_index,
    FontEngineAfmCompositePartInfo *out_info);
FontEngineStatus font_engine_afm_find_glyph(const FontEngineAfmView *view, uint32_t codepoint,
                                                   FontEngineAfmGlyphInfo *out_info);
FontEngineStatus font_engine_afm_kerning(const FontEngineAfmView *view, uint32_t left_glyph,
                                                uint32_t right_glyph, uint32_t direction, double *out_x,
                                                double *out_y);

#endif
