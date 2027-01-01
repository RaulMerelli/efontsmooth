#ifndef FONT_ENGINE_EOT_INTERNAL_H
#define FONT_ENGINE_EOT_INTERNAL_H

#include "fontengine/core/FontEngineInternal.h"

int font_engine_eot_face_matches_style(const FontEngineCachedFace *face,
                                           const FontEngineFontRequest *request);

int font_engine_eot_face_allows_request(const FontEngineCachedFace *face,
                                            const FontEngineFontRequest *request);
FontEngineStatus font_engine_eot_view_faces(const FontEngineEotView *view, const FontEngineReaderAbi *reader,
                                               uint32_t *out_count, FontEngineCachedFace **out_faces);
FontEngineStatus font_engine_eot_source_faces(const unsigned char *bytes, uint32_t byte_count,
                                                     const FontEngineReaderAbi *reader,
                                                     uint32_t *out_count,
                                                     FontEngineCachedFace **out_faces);
FontEngineStatus font_engine_open_eot_sfnt(FontEngine *engine, FontEngineFont *font,
                                                  const FontEngineReaderAbi *reader);

#endif
