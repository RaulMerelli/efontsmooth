#ifndef FONT_ENGINE_FALLBACK_H
#define FONT_ENGINE_FALLBACK_H

#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_resolve_font_abi(FontEngine *engine,
                                                     const FontEngineFontRequest *request,
                                                     FontEngineFont **out_font);
FontEngineStatus font_engine_shape_unicode_abi(FontEngine *engine, FontEngineFont *font,
                                                      const uint32_t *text, uint32_t text_length,
                                                      const FontEngineShapeRequest *request,
                                                      FontEngineGlyphRun *in_out_run);
FontEngineStatus font_engine_fallback_select_cluster(FontEngine *engine, FontEngineFont *font,
                                                            const uint32_t *text, uint32_t start,
                                                            uint32_t end, FontEngineFont **out_selected);
const FontEngineFont *font_engine_font_for_face(const FontEngineFont *font, uint64_t face_identity);
FontEngineStatus font_engine_font_face_name(FontEngine *engine,
                                                   const FontEngineFont *font,
                                                   uint64_t face_identity,
                                                   FontEngineNameKind kind,
                                                   uint16_t *buffer, uint32_t capacity,
                                                   uint32_t *out_required);
FontEngineStatus font_engine_font_face_info(FontEngine *engine, const FontEngineFont *font,
                                                   uint64_t face_identity, FontEngineFaceInfo *out_info);
void font_engine_fallback_release(FontEngine *engine, FontEngineFont *font);

#endif
