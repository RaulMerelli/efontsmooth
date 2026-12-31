#ifndef FONT_ENGINE_AMIGA_ANIMFONT_H
#define FONT_ENGINE_AMIGA_ANIMFONT_H

#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_amiga_animfont_source_face(FontEngine *engine, uint64_t identity,
                                                               const unsigned char *bytes,
                                                               uint32_t byte_count,
                                                               const FontEngineReaderAbi *reader,
                                                               FontEngineCachedFace *out_face);
FontEngineStatus font_engine_amiga_animfont_open_resolved_font(FontEngineFont *font,
                                                                      const FontEngineReaderAbi *reader);
FontEngineStatus font_engine_amiga_animfont_glyph_metrics(FontEngine *engine,
                                                                 const FontEngineFont *font,
                                                                 uint32_t glyph_id,
                                                                 FontEngineGlyphMetrics *out_metrics);
FontEngineStatus font_engine_amiga_animfont_glyph_image(FontEngine *engine,
                                                               const FontEngineFont *font,
                                                               uint32_t glyph_id,
                                                               const FontEngineGlyphRenderOptions *options,
                                                               FontEngineGlyphImageInfo *in_out_info,
                                                               unsigned char *rgba, uint32_t capacity);
FontEngineStatus font_engine_amiga_animfont_supports_character(const FontEngineFont *font,
                                                                      const FontEngineReaderAbi *reader,
                                                                      uint32_t codepoint, int *out_supported);
FontEngineStatus font_engine_shape_amiga_animfont(const FontEngineFont *font, const uint32_t *text,
                                                         uint32_t text_length,
                                                         FontEngineTextDirection direction,
                                                         FontEngineGlyphRun *run);
FontEngineStatus font_engine_shape_amiga_animfont_request(const FontEngineFont *font,
                                                                 const uint32_t *text, uint32_t text_length,
                                                                 const FontEngineShapeRequest *request,
                                                                 FontEngineGlyphRun *run);
FontEngineStatus font_engine_amiga_animfont_read_brush(
    FontEngine *engine, uint64_t identity, const FontEngineReaderAbi *reader,
    const FontEngineAmigaAnimFontMapInfo *map_info, const FontEngineAmigaAnimFontMapGlyph *glyph,
    unsigned char **out_bytes, uint32_t *out_byte_count, FontEngineAmigaAnimView **out_view,
    FontEngineAmigaAnimInfo *out_info);
void font_engine_amiga_animfont_close_brush(const FontEngineReaderAbi *reader, unsigned char *bytes,
                                                FontEngineAmigaAnimView *view);
FontEngineStatus font_engine_amiga_animfont_map_glyph(const FontEngineFont *font, uint32_t glyph_id,
                                                             FontEngineAmigaAnimFontMapGlyph *out_glyph);
FontEngineStatus font_engine_amiga_animfont_shape_animated_text(
    FontEngine *engine, FontEngineFont *font, const uint32_t *text, uint32_t text_length,
    const FontEngineShapeRequest *shape_request, const FontEngineAnimatedTextRequest *animation_request,
    FontEngineGlyphRun *in_out_run, uint32_t *frame_indices, uint32_t frame_capacity,
    uint32_t *out_frame_count);

#endif
