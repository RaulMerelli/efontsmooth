#ifndef FONT_ENGINE_GLYPH_IMAGE_CACHE_H
#define FONT_ENGINE_GLYPH_IMAGE_CACHE_H

#include "fontengine/abi/FontEngineTypes.h"

#define FONT_ENGINE_GLYPH_IMAGE_CACHE_MAX_ENTRIES 512u
#define FONT_ENGINE_GLYPH_IMAGE_CACHE_MAX_BYTES 1048576u
#define FONT_ENGINE_GLYPH_IMAGE_CACHE_SET_WAYS 4u

typedef struct FontEngineGlyphImageCacheEntry {
    uint32_t key_hash;
    uint32_t glyph_id;
    uint32_t flags;
    uint32_t palette_index;
    uint32_t foreground_rgba;
    uint32_t background_rgba;
    uint32_t options_present;
    double subpixel_x;
    double subpixel_y;
    uint32_t animation_frame_index;
    FontEngineGlyphImageInfo info;
    unsigned char *rgba;
    uint32_t age;
    int valid;
} FontEngineGlyphImageCacheEntry;

typedef struct FontEnginePendingOutline {
    FontEngineOutlineCommand *commands;
    uint32_t command_count;
    uint32_t glyph_id;
    uint32_t flags;
    uint32_t palette_index;
    uint32_t foreground_rgba;
    uint32_t options_present;
    uint32_t animation_frame_index;
    uint16_t scan_control;
    uint16_t scan_type;
    double subpixel_x;
    double subpixel_y;
    int valid;
} FontEnginePendingOutline;

int font_engine_pending_outline_take(FontEngineFont *font, uint32_t glyph_id,
                                         const FontEngineGlyphRenderOptions *options,
                                         FontEngineOutlineCommand **out_commands,
                                         uint32_t *out_command_count, uint16_t *out_scan_control,
                                         uint16_t *out_scan_type);
void font_engine_pending_outline_store(FontEngineFont *font, uint32_t glyph_id,
                                           const FontEngineGlyphRenderOptions *options,
                                           FontEngineOutlineCommand **commands, uint32_t command_count,
                                           uint16_t scan_control, uint16_t scan_type);

#endif
