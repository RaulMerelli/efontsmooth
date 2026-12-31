#ifndef FONT_ENGINE_SFNT_MAC_BITMAP_H
#define FONT_ENGINE_SFNT_MAC_BITMAP_H

#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/reader/SfntFontInfo.h"

typedef struct FontEngineMacBitmapGlyph {
    uint32_t width;
    uint32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    uint32_t advance;
    uint32_t ppem;
    const unsigned char *pixels;
    uint32_t pixel_offset;
    uint32_t row_bytes;
    uint32_t bit_packed;
} FontEngineMacBitmapGlyph;

typedef struct FontEngineMacBitmapSfntView {
    SfntDirectory directory;
    const SfntTable *cmap;
    const SfntTable *bloc;
    const SfntTable *bdat;
    uint32_t glyph_count;
    SfntFontInfo info;
} FontEngineMacBitmapSfntView;

FontEngineStatus font_engine_mac_bitmap_sfnt_open(const unsigned char *bytes, uint32_t byte_count,
                                                         FontEngineMacBitmapSfntView *out_view);
FontEngineStatus font_engine_mac_bitmap_sfnt_view_glyph(const FontEngineMacBitmapSfntView *view,
                                                               uint32_t glyph_id, double target_ppem,
                                                               FontEngineMacBitmapGlyph *out_glyph);
FontEngineStatus font_engine_mac_bitmap_sfnt_view_map(const FontEngineMacBitmapSfntView *view,
                                                             uint32_t codepoint, double target_ppem,
                                                             uint32_t *out_glyph, uint32_t *out_advance,
                                                             uint32_t *out_ppem);
FontEngineStatus font_engine_mac_bitmap_sfnt_source_info(const unsigned char *bytes,
                                                                uint32_t byte_count,
                                                                FontEngineCachedFace *out_face);
FontEngineStatus font_engine_shape_mac_bitmap_sfnt(const FontEngineFont *font, const uint32_t *text,
                                                          uint32_t text_length,
                                                          FontEngineTextDirection direction,
                                                          FontEngineGlyphRun *run);
FontEngineStatus font_engine_sfnt_mac_bitmap_glyph_image(
    const FontEngineFont *font, uint32_t glyph_id, const FontEngineGlyphRenderOptions *options,
    FontEngineGlyphImageInfo *in_out_info, unsigned char *rgba, uint32_t capacity);

#endif
