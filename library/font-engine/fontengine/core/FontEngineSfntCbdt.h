#ifndef FONT_ENGINE_SFNT_CBDT_H
#define FONT_ENGINE_SFNT_CBDT_H

#include "fontengine/core/FontEngineInternal.h"

typedef struct SbitGlyph {
    uint32_t image_offset, image_length, image_format, metric_offset, metric_size;
    uint32_t ppem_x, ppem_y, bitmap_width, bitmap_height, bit_depth, flags;
} SbitGlyph;

/* Shared EBLC/CBLC index reader; version is the fixed 16.16 table version. */
FontEngineStatus font_engine_sfnt_sbit_find(const unsigned char *location, uint32_t length,
                                                   uint32_t glyph_id, double em_size, uint32_t version,
                                                   SbitGlyph *out_glyph);
/* Find a specific strike, including non-square strikes referenced by EBSC. */
FontEngineStatus font_engine_sfnt_sbit_find_at(const unsigned char *location, uint32_t length,
                                                      uint32_t glyph_id, uint32_t ppem_x, uint32_t ppem_y,
                                                      uint32_t version, SbitGlyph *out_glyph);
/* Convert small vertical bitmap bearings to the horizontal outline origin, in strike pixels. */
FontEngineStatus font_engine_sfnt_sbit_bearings(const FontEngineFont *font, uint32_t glyph_id,
                                                       const SbitGlyph *glyph, double *x, double *y);
FontEngineStatus font_engine_sfnt_ebdt_glyph_image(
    const FontEngineFont *font, uint32_t glyph_id, const FontEngineGlyphRenderOptions *options,
    FontEngineGlyphImageInfo *info, unsigned char *rgba, uint32_t capacity);

FontEngineStatus font_engine_sfnt_cbdt_glyph_image(
    const FontEngineFont *font, uint64_t face_identity, uint32_t glyph_id,
    FontEngineGlyphImageInfo *in_out_info, unsigned char *rgba, uint32_t capacity);

#endif
