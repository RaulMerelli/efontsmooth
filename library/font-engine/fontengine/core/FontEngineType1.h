#ifndef FONT_ENGINE_TYPE1_H
#define FONT_ENGINE_TYPE1_H

#include "fontengine/abi/FontEngineAbi.h"
#include "fontengine/abi/FontEngineReaderAbi.h"
#include "fontengine/core/FontEngineFaceCatalog.h"

FontEngineStatus font_engine_type1_source_faces(const unsigned char *bytes, uint32_t byte_count,
                                                       const FontEngineReaderAbi *reader,
                                                       uint32_t *out_count,
                                                       FontEngineCachedFace **out_faces);
FontEngineStatus font_engine_type1_open_resolved_font(FontEngineFont *font,
                                                             const FontEngineReaderAbi *reader);
FontEngineStatus font_engine_type1_prepare_map(FontEngine *engine, FontEngineFont *font,
                                                      const FontEngineReaderAbi *reader);
FontEngineStatus font_engine_type1_prepare_kerning(FontEngine *engine, FontEngineFont *font,
                                                          const FontEngineReaderAbi *reader);
FontEngineStatus font_engine_type1_supports_character(const FontEngineFont *font,
                                                             const FontEngineReaderAbi *reader,
                                                             uint32_t codepoint, int *out_supported);
FontEngineStatus font_engine_type1_shape(const FontEngineFont *font,
                                                const FontEngineReaderAbi *reader, const uint32_t *text,
                                                uint32_t text_length, FontEngineTextDirection direction,
                                                int kerning_enabled, int ligatures, FontEngineGlyphRun *run);
FontEngineStatus font_engine_type1_scale_glyph_outline(const FontEngineFont *font,
                                                              const FontEngineReaderAbi *reader,
                                                              uint32_t glyph_id,
                                                              FontEngineOutlineCommand *commands,
                                                              uint32_t capacity, uint32_t *out_count);
#endif
