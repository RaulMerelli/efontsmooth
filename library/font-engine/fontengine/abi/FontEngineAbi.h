#ifndef FONT_ENGINE_ABI_H
#define FONT_ENGINE_ABI_H

#include "fontengine/abi/FontEngineHostAbi.h"
#include "fontengine/abi/FontEngineWoffAbi.h"
#include "fontengine/abi/FontEngineExport.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FontEngine FontEngine;
typedef struct FontEngineFont FontEngineFont;

typedef struct FontEngineAbi {
    uint32_t struct_size;
    uint32_t version;
    /* A null operation is unsupported by this provider. */
    /* Calls on one engine must be serialized; separate engines may run concurrently. */
    /* Host table/context outlive engine; release every font handle before destroy. */
    FontEngine *(*create)(const FontEngineHostAbi *host);
    void (*destroy)(FontEngine *engine);
    /* Applies/replaces caller overrides on one face; zero flags clears all overrides. */
    FontEngineStatus (*set_face_properties)(FontEngine *engine, uint64_t source_identity,
                                               uint32_t face_index,
                                               const FontEngineFaceProperties *properties);
    FontEngineStatus (*source_face_count)(FontEngine *engine, uint64_t source_identity,
                                             uint32_t *out_count);
    FontEngineStatus (*source_face_info)(FontEngine *engine, uint64_t source_identity,
                                            uint32_t face_index, FontEngineFaceInfo *out_info);
    /* UTF-16 output excludes a terminator. Null/zero queries required code units. */
    /* A provider may return UNSUPPORTED for name kinds it does not expose. */
    /* BUFFER_TOO_SMALL reports the required count and leaves buffer contents unspecified. */
    FontEngineStatus (*source_face_name)(FontEngine *engine, uint64_t source_identity,
                                            uint32_t face_index, FontEngineNameKind kind, uint16_t *buffer,
                                            uint32_t capacity, uint32_t *out_required);
    /* Request is borrowed; success returns an owned snapshot until release_font. */
    /* A snapshot remains valid if the host catalog generation later changes. */
    FontEngineStatus (*resolve_font)(FontEngine *engine, const FontEngineFontRequest *request,
                                        FontEngineFont **out_font);
    void (*release_font)(FontEngine *engine, FontEngineFont *font);
    /* Caller sets output struct_size/version; engine fills the supported prefix. */
    FontEngineStatus (*font_info)(FontEngine *engine, const FontEngineFont *font,
                                     FontEngineFontInfo *out_info);
    /* Metrics use the resolved request's units; unsupported metrics are reported as zero. */
    FontEngineStatus (*font_metrics)(FontEngine *engine, const FontEngineFont *font,
                                        FontEngineMetrics *out_metrics);
    FontEngineStatus (*supports_character)(FontEngine *engine, const FontEngineFont *font,
                                              uint32_t codepoint, int *out_supported);
    /* Input is Unicode scalars; invalid values fail the call. */
    /* Glyphs are visual-order; cluster indices address scalar positions in the input. */
    /* Positions and advances use the resolved request's client-space units. */
    /* BUFFER_TOO_SMALL sets glyph_count to the required glyph capacity. */
    FontEngineStatus (*shape_unicode)(FontEngine *engine, FontEngineFont *font, const uint32_t *text,
                                         uint32_t text_length, const FontEngineShapeRequest *request,
                                         FontEngineGlyphRun *in_out_run);
    /* Null commands with zero capacity query count; BUFFER_TOO_SMALL reports required count. */
    /* Outline coordinates use the resolved font request's client-space units. */
    FontEngineStatus (*glyph_outline)(FontEngine *engine, const FontEngineFont *font,
                                         uint64_t face_identity, uint32_t glyph_id,
                                         FontEngineOutlineCommand *commands, uint32_t capacity,
                                         uint32_t *out_count);
    /* Bounds are relative to the glyph baseline in the resolved request's units. */
    FontEngineStatus (*glyph_bounds)(FontEngine *engine, const FontEngineFont *font,
                                        uint64_t face_identity, uint32_t glyph_id, double *left, double *top,
                                        double *right, double *bottom);
    /* Caller owns 8-bit coverage storage; device_scale is positive and stride is bytes. */
    /* A null coverage pointer is valid only for a zero-sized output query. */
    /* Subpixel offsets and output origins use device pixels relative to the baseline. */
    FontEngineStatus (*rasterize_glyph)(FontEngine *engine, const FontEngineFont *font,
                                           uint64_t face_identity, uint32_t glyph_id, double device_scale,
                                           double subpixel_x, double subpixel_y,
                                           const FontEngineGlyphRenderOptions *options,
                                           unsigned char *coverage, int width, int height, int stride,
                                           int *out_origin_x, int *out_origin_y);
    /* Glyph images at the resolved em size use the pixel format reported in the output info. */
    /* RGBA8 outline glyphs use foreground_rgba with grayscale coverage as alpha. */
    /* RGBA8_COLOR preserves intrinsic color-font pixels in straight RGBA order. */
    /* RGBA8_COLOR_PHASED is the same output with the requested subpixel phase embedded. */
    /* LCD_COVERAGE_RGB8 returns interleaved channel coverage, independent of foreground color. */
    /* Caller sets struct_size/version; null rgba and zero capacity query dimensions/bytes. */
    /* A hinted construction commits its twilight contour on successful outline
     * completion. A dimensions query may construct and retain that outline.
     * Matching pending query/data and insufficient-pixel-buffer retries reuse
     * it while available. Pixel/raster failure does not rewind accepted state.
     * Cache eviction, interleaving or context reset can require a new construction;
     * there is no durable exactly-once token. See fontengine-twilight-lifetime.md. */
    FontEngineStatus (*glyph_image)(FontEngine *engine, const FontEngineFont *font,
                                       uint64_t face_identity, uint32_t glyph_id,
                                       const FontEngineGlyphRenderOptions *options,
                                       FontEngineGlyphImageInfo *in_out_info, unsigned char *rgba,
                                       uint32_t capacity);
    /* Vector commands preserve paint operations such as Type 3 glyph strokes. */
    /* Null commands with zero capacity query count; coordinates use client-space units. */
    FontEngineStatus (*glyph_vector)(FontEngine *engine, const FontEngineFont *font,
                                        uint64_t face_identity, uint32_t glyph_id,
                                        FontEngineVectorCommand *commands, uint32_t capacity,
                                        uint32_t *out_count);
    /* Metrics for a face used by a glyph in this resolved font's shaped run. */
    /* Appended to preserve the ABI v6 prefix for existing clients. */
    FontEngineStatus (*face_metrics)(FontEngine *engine, const FontEngineFont *font,
                                        uint64_t face_identity, FontEngineMetrics *out_metrics);
    /* Returns Unicode extended-grapheme boundaries in scalar indices, including 0 and text_length. */
    /* Null boundaries with zero capacity queries the required boundary count. */
    FontEngineStatus (*grapheme_boundaries)(const uint32_t *text, uint32_t text_length,
                                               uint32_t *boundaries, uint32_t capacity,
                                               uint32_t *out_boundary_count);
    /* Returns per-glyph advances, side bearings and outline bounds when available. */
    /* Metrics use the resolved request's client-space units; flags identify valid groups. */
    FontEngineStatus (*glyph_metrics)(FontEngine *engine, const FontEngineFont *font,
                                         uint64_t face_identity, uint32_t glyph_id,
                                         FontEngineGlyphMetrics *out_metrics);
    /* Maps one composed AnimFont text frame to per-glyph frame indices. */
    /* The returned indices are passed to glyph_image; HIDDEN marks a glyph with no image in that frame. */
    /* frame_indices is caller-owned and has capacity glyph_capacity; BUFFER_TOO_SMALL reports requirements.
     */
    /* Non-AnimFont faces return UNSUPPORTED. This operation is appended to the ABI v6 table. */
    FontEngineStatus (*shape_animated_text)(FontEngine *engine, FontEngineFont *font,
                                               const uint32_t *text, uint32_t text_length,
                                               const FontEngineShapeRequest *shape_request,
                                               const FontEngineAnimatedTextRequest *animation_request,
                                               FontEngineGlyphRun *in_out_run, uint32_t *frame_indices,
                                               uint32_t frame_capacity, uint32_t *out_frame_count);
    /* Returns the name of the face selected for a glyph identity in this font's shaped run. */
    /* Appended to preserve the ABI v6 prefix for existing clients. */
    FontEngineStatus (*font_face_name)(FontEngine *engine, const FontEngineFont *font,
                                          uint64_t face_identity, FontEngineNameKind kind,
                                          uint16_t *buffer, uint32_t capacity, uint32_t *out_required);
    /* Returns properties of the actual face in a shaped run, including fallback faces. */
    FontEngineStatus (*font_face_info)(FontEngine *engine, const FontEngineFont *font,
                                          uint64_t face_identity, FontEngineFaceInfo *out_info);
    /* Retain a resolved snapshot before sharing it; each reference needs release_font. */
    FontEngineStatus (*retain_font)(FontEngine *engine, FontEngineFont *font);
    /* Conservative bounds for an unhinted outline, in client-space units. May include
       off-curve control points; unlike glyph_bounds these need not be tight. */
    FontEngineStatus (*glyph_raster_bounds)(FontEngine *engine, const FontEngineFont *font,
                                               uint64_t face_identity, uint32_t glyph_id, double *left,
                                               double *top, double *right, double *bottom);
    /* Returns a borrowed image, using scratch on a miss or when it cannot be retained.
       The pointer is valid until the next call on this engine or release of the font.
       The caller owns scratch and must supply at least one byte. */
    FontEngineStatus (*glyph_image_view)(FontEngine *engine, const FontEngineFont *font,
                                            uint64_t face_identity, uint32_t glyph_id,
                                            const FontEngineGlyphRenderOptions *options,
                                            FontEngineGlyphImageInfo *info, unsigned char *scratch,
                                            uint32_t capacity, const unsigned char **out_pixels);
    /* Appended to the v6 table. Check struct_size before using this operation
       with an older provider. The resolved font owns the original source. */
    FontEngineStatus (*woff_block)(FontEngine *engine, const FontEngineFont *font,
                                      FontEngineWoffBlock block, unsigned char *buffer, uint32_t capacity,
                                      uint32_t *out_required);
    /* Map one Unicode scalar in the selected face without shaping or fallback.
       NOT_FOUND identifies an absent character; no replacement face is used.
       Appended to the v6 table. Check struct_size before calling older providers. */
    FontEngineStatus (*map_character)(FontEngine *engine, const FontEngineFont *font,
                                         uint32_t codepoint, uint32_t *out_glyph_id);
    /* Horizontal advance and conservative ink bounds at the resolved em size.
       No shaping, fallback, hinting or rasterization. Static simple TrueType
       glyphs use hmtx/glyf tables; other outlines are measured once and cached.
       Full glyph_metrics retains its exact-curve and vertical-metrics semantics.
       Appended to v6: check struct_size when using older providers. */
    FontEngineStatus (*glyph_horizontal_metrics)(FontEngine *engine, const FontEngineFont *font,
                                                   uint64_t face_identity, uint32_t glyph_id,
                                                   double *advance, double *left, double *right);
} FontEngineAbi;

FE_FONTENGINE_API const FontEngineAbi *font_engine_get_abi(uint32_t requested_version);

#ifdef __cplusplus
}
#endif

#endif
