#ifndef FE_SFN_FONT_READER_H
#define FE_SFN_FONT_READER_H

#include "fontengine/abi/FontEngineSfnReaderAbi.h"
#include "fontengine/reader/SfnFragmentReader.h"

FontEngineStatus font_engine_sfn_collection_count(const unsigned char *bytes, uint32_t byte_count,
                                                         uint32_t *out_count);
FontEngineStatus font_engine_open_sfn(const unsigned char *bytes, uint32_t byte_count,
                                             uint32_t face_index, FontEngineSfnView **out_view);
void font_engine_close_sfn(FontEngineSfnView *view);
FontEngineStatus font_engine_sfn_info(const FontEngineSfnView *view,
                                             FontEngineSfnInfo *out_info);
FontEngineStatus font_engine_sfn_glyph(const FontEngineSfnView *view, uint32_t index,
                                              FontEngineSfnGlyphInfo *out_info);
FontEngineStatus font_engine_sfn_find_glyph(const FontEngineSfnView *view, uint32_t codepoint,
                                                   uint32_t *out_index);
FontEngineStatus font_engine_sfn_layer(const FontEngineSfnView *view, uint32_t glyph_index,
                                              uint32_t layer_index, FontEngineSfnLayerInfo *out_info);
FontEngineStatus font_engine_sfn_fragment_info(const FontEngineSfnView *view, uint32_t fragment_id,
                                                      FontEngineSfnFragmentInfo *out_info);
FontEngineStatus font_engine_sfn_fragment_command(const FontEngineSfnView *view,
                                                         uint32_t fragment_id, uint32_t command_index,
                                                         FontEngineSfnContourCommand *out_command);
FontEngineStatus font_engine_sfn_fragment_pixels(const FontEngineSfnView *view,
                                                        uint32_t fragment_id, unsigned char *pixels,
                                                        uint32_t capacity, uint32_t *out_required);
FontEngineStatus font_engine_sfn_color(const FontEngineSfnView *view, uint32_t index,
                                              FontEngineSfnColor *out_color);
FontEngineStatus font_engine_sfn_ligature_match(const FontEngineSfnView *view,
                                                       const uint32_t *codepoints, uint32_t count,
                                                       uint32_t *out_codepoint, uint32_t *out_consumed);
FontEngineStatus font_engine_sfn_kerning(const FontEngineSfnView *view,
                                                uint32_t first_codepoint, uint32_t second_codepoint,
                                                uint32_t vertical, int32_t *out_adjustment);

#endif
