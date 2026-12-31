#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEngineFallback.h"
#include "fontengine/reader/SfntGasp.h"

#include <stdlib.h>
#include <string.h>

static void cache_subpixel_phase(const FontEngineFont *font,
                                 const FontEngineGlyphRenderOptions *options, double *out_subpixel_x,
                                 double *out_subpixel_y)
{
    uint32_t flags = options == 0 ? 0u : options->flags;
    *out_subpixel_x = FONT_ENGINE_RENDER_SUBPIXEL_X(options);
    *out_subpixel_y = FONT_ENGINE_RENDER_SUBPIXEL_Y(options);
    if (font != 0 && font->source_kind == FONT_ENGINE_SOURCE_SFNT && font->has_sfnt_gasp_behavior &&
        (flags & (FONT_ENGINE_RENDER_HINTED | FONT_ENGINE_RENDER_NO_HINTING |
                  FONT_ENGINE_RENDER_LCD)) == 0u &&
        (font->sfnt_gasp_behavior & FE_SFNT_GASP_GRIDFIT) != 0u) {
        *out_subpixel_x = 0.0;
        *out_subpixel_y = 0.0;
    }
}

static int cache_key_matches(const FontEngineFont *font, const FontEngineGlyphImageCacheEntry *entry,
                             uint32_t glyph_id, const FontEngineGlyphRenderOptions *options)
{
    uint32_t flags = options == 0 ? 0u : options->flags;
    uint32_t palette = options == 0 ? 0u : options->palette_index;
    uint32_t foreground = options == 0 ? 0u : options->foreground_rgba;
    uint32_t present = options == 0 ? 0u : 1u;
    double subpixel_x, subpixel_y;
    uint32_t animation_frame = FONT_ENGINE_RENDER_ANIMATION_FRAME(options);
    cache_subpixel_phase(font, options, &subpixel_x, &subpixel_y);
    return entry->valid && entry->glyph_id == glyph_id && entry->flags == flags &&
           entry->background_rgba == FONT_ENGINE_RENDER_MAC_NFNT_BACKGROUND_VALUE(options) &&
           entry->palette_index == palette && entry->foreground_rgba == foreground &&
           entry->options_present == present && entry->subpixel_x == subpixel_x &&
           entry->subpixel_y == subpixel_y && entry->animation_frame_index == animation_frame;
}

static uint32_t cache_mix_word(uint32_t word)
{
    word ^= word >> 16;
    word *= 0x7feb352du;
    word ^= word >> 15;
    word *= 0x846ca68bu;
    word ^= word >> 16;
    return word;
}

static uint32_t cache_hash_phase(uint32_t hash, double phase)
{
    uint32_t words[2];
    size_t index;
    /* Common device phases can be encoded exactly without reading doubles. */
    if (phase == 0.0)
        return hash;
    if (phase == 0.25)
        return hash ^ 0x9e3779b9u;
    if (phase == 0.5)
        return hash ^ 0x3c6ef372u;
    if (phase == 0.75)
        return hash ^ 0xdaa66d2bu;
    if (sizeof(phase) != sizeof(words)) {
        const unsigned char *bytes = (const unsigned char *)&phase;
        for (index = 0u; index < sizeof(phase); ++index)
            hash = (hash ^ bytes[index]) * 16777619u;
        return hash;
    }
    memcpy(words, &phase, sizeof(words));
    return ((hash ^ words[0]) * 16777619u) ^ words[1];
}

static uint32_t cache_key_hash(const FontEngineFont *font, uint32_t glyph_id,
                               const FontEngineGlyphRenderOptions *options)
{
    double subpixel_x, subpixel_y;
    uint32_t hash = glyph_id * 0x9e3779b1u;
    if (options != 0) {
        hash ^= options->flags * 0x85ebca6bu;
        hash ^= options->palette_index * 0xc2b2ae35u;
        hash ^= options->foreground_rgba;
        hash ^= FONT_ENGINE_RENDER_MAC_NFNT_BACKGROUND_VALUE(options) * 0x9e3779b1u;
        hash ^= FONT_ENGINE_RENDER_ANIMATION_FRAME(options) * 0x27d4eb2du;
        hash ^= 0x165667b1u;
    }
    cache_subpixel_phase(font, options, &subpixel_x, &subpixel_y);
    hash = cache_hash_phase(hash, subpixel_x);
    hash = cache_hash_phase(hash * 16777619u, subpixel_y);
    return cache_mix_word(hash);
}

static uint32_t cache_set_start(uint32_t key_hash)
{
    const uint32_t set_count =
        FONT_ENGINE_GLYPH_IMAGE_CACHE_MAX_ENTRIES / FONT_ENGINE_GLYPH_IMAGE_CACHE_SET_WAYS;
    return (key_hash % set_count) * FONT_ENGINE_GLYPH_IMAGE_CACHE_SET_WAYS;
}

static uint32_t cache_age(FontEngineFont *font)
{
    uint32_t index;
    ++font->glyph_image_cache_age;
    if (font->glyph_image_cache_age == 0u) {
        for (index = 0u; index < font->glyph_image_cache_size; ++index)
            font->glyph_image_cache[index].age = index + 1u;
        font->glyph_image_cache_age = font->glyph_image_cache_size + 1u;
    }
    return font->glyph_image_cache_age;
}

static void cache_touch(FontEngineFont *font, FontEngineGlyphImageCacheEntry *entry)
{
    entry->age = cache_age(font);
}

static FontEngineGlyphImageCacheEntry *cache_find(FontEngineFont *font, uint32_t glyph_id,
                                                     const FontEngineGlyphRenderOptions *options,
                                                     uint32_t key_hash)
{
    const uint32_t start = cache_set_start(key_hash);
    uint32_t way;
    if (font->glyph_image_cache == 0)
        return 0;
    for (way = 0u; way < FONT_ENGINE_GLYPH_IMAGE_CACHE_SET_WAYS; ++way) {
        FontEngineGlyphImageCacheEntry *entry = &font->glyph_image_cache[start + way];
        if (entry->key_hash == key_hash && cache_key_matches(font, entry, glyph_id, options))
            return entry;
    }
    return 0;
}

static void cache_clear_entry(FontEngineFont *font, FontEngineGlyphImageCacheEntry *entry)
{
    if (entry->rgba != 0) {
        font->glyph_image_cache_bytes -= entry->info.required_bytes;
        free(entry->rgba);
    }
    memset(entry, 0, sizeof(*entry));
}

static FontEngineGlyphImageCacheEntry *cache_slot(FontEngineFont *font, uint32_t key_hash)
{
    FontEngineGlyphImageCacheEntry *oldest = 0;
    const uint32_t start = cache_set_start(key_hash);
    uint32_t way;
    for (way = 0u; way < FONT_ENGINE_GLYPH_IMAGE_CACHE_SET_WAYS; ++way) {
        FontEngineGlyphImageCacheEntry *entry = &font->glyph_image_cache[start + way];
        if (!entry->valid)
            return entry;
        if (oldest == 0 || entry->age < oldest->age)
            oldest = entry;
    }
    if (oldest != 0)
        cache_clear_entry(font, oldest);
    return oldest;
}

static void cache_make_room(FontEngineFont *font, uint32_t required_bytes,
                            FontEngineGlyphImageCacheEntry *keep)
{
    if (required_bytes <= FONT_ENGINE_GLYPH_IMAGE_CACHE_MAX_BYTES - font->glyph_image_cache_bytes)
        return;
    while (font->glyph_image_cache_bytes > FONT_ENGINE_GLYPH_IMAGE_CACHE_MAX_BYTES - required_bytes) {
        FontEngineGlyphImageCacheEntry *oldest = 0;
        uint32_t index;
        for (index = 0u; index < font->glyph_image_cache_size; ++index) {
            FontEngineGlyphImageCacheEntry *entry = &font->glyph_image_cache[index];
            if (entry->valid && entry != keep && entry->rgba != 0 &&
                (oldest == 0 || entry->age < oldest->age))
                oldest = entry;
        }
        if (oldest == 0)
            break;
        cache_clear_entry(font, oldest);
    }
}

static void cache_store(FontEngineFont *font, uint32_t glyph_id, uint32_t key_hash,
                        const FontEngineGlyphRenderOptions *options,
                        const FontEngineGlyphImageInfo *info, const unsigned char *rgba)
{
    FontEngineGlyphImageCacheEntry *entry;
    uint32_t flags = options == 0 ? 0u : options->flags;
    uint32_t palette = options == 0 ? 0u : options->palette_index;
    uint32_t foreground = options == 0 ? 0u : options->foreground_rgba;
    uint32_t present = options == 0 ? 0u : 1u;
    double subpixel_x, subpixel_y;
    uint32_t animation_frame = FONT_ENGINE_RENDER_ANIMATION_FRAME(options);
    unsigned char *copy = 0;
    cache_subpixel_phase(font, options, &subpixel_x, &subpixel_y);
    if (!font->glyph_image_cache) {
        font->glyph_image_cache = (FontEngineGlyphImageCacheEntry *)calloc(
            FONT_ENGINE_GLYPH_IMAGE_CACHE_MAX_ENTRIES, sizeof(*font->glyph_image_cache));
        if (!font->glyph_image_cache)
            return;
        font->glyph_image_cache_size = FONT_ENGINE_GLYPH_IMAGE_CACHE_MAX_ENTRIES;
    }
    if (rgba != 0 && info->required_bytes <= FONT_ENGINE_GLYPH_IMAGE_CACHE_MAX_BYTES) {
        copy = (unsigned char *)malloc(info->required_bytes ? info->required_bytes : 1u);
        if (copy != 0 && info->required_bytes != 0u)
            memcpy(copy, rgba, info->required_bytes);
    }
    entry = cache_find(font, glyph_id, options, key_hash);
    if (entry == 0)
        entry = cache_slot(font, key_hash);
    if (entry == 0) {
        free(copy);
        return;
    }
    cache_clear_entry(font, entry);
    entry->key_hash = key_hash;
    entry->glyph_id = glyph_id;
    entry->flags = flags;
    entry->palette_index = palette;
    entry->foreground_rgba = foreground;
    entry->background_rgba = FONT_ENGINE_RENDER_MAC_NFNT_BACKGROUND_VALUE(options);
    entry->options_present = present;
    entry->subpixel_x = subpixel_x;
    entry->subpixel_y = subpixel_y;
    entry->animation_frame_index = animation_frame;
    entry->info = *info;
    entry->valid = 1;
    entry->age = cache_age(font);
    if (copy != 0) {
        cache_make_room(font, info->required_bytes, entry);
        if (info->required_bytes <=
            FONT_ENGINE_GLYPH_IMAGE_CACHE_MAX_BYTES - font->glyph_image_cache_bytes) {
            entry->rgba = copy;
            font->glyph_image_cache_bytes += info->required_bytes;
        } else
            free(copy);
    }
}

static int pending_outline_matches(const FontEngineFont *font, const FontEnginePendingOutline *pending,
                                   uint32_t glyph_id, const FontEngineGlyphRenderOptions *options)
{
    uint32_t flags = options == 0 ? 0u : options->flags;
    uint32_t palette = options == 0 ? 0u : options->palette_index;
    uint32_t foreground = options == 0 ? 0u : options->foreground_rgba;
    uint32_t present = options == 0 ? 0u : 1u;
    double subpixel_x, subpixel_y;
    cache_subpixel_phase(font, options, &subpixel_x, &subpixel_y);
    return pending->valid && pending->glyph_id == glyph_id && pending->flags == flags &&
           pending->palette_index == palette && pending->foreground_rgba == foreground &&
           pending->options_present == present && pending->subpixel_x == subpixel_x &&
           pending->subpixel_y == subpixel_y &&
           pending->animation_frame_index == FONT_ENGINE_RENDER_ANIMATION_FRAME(options);
}

int font_engine_pending_outline_take(FontEngineFont *font, uint32_t glyph_id,
                                         const FontEngineGlyphRenderOptions *options,
                                         FontEngineOutlineCommand **out_commands,
                                         uint32_t *out_command_count, uint16_t *out_scan_control,
                                         uint16_t *out_scan_type)
{
    FontEnginePendingOutline *pending;
    if (font == 0 || out_commands == 0 || out_command_count == 0 || out_scan_control == 0 ||
        out_scan_type == 0)
        return 0;
    pending = &font->pending_outline;
    if (!pending_outline_matches(font, pending, glyph_id, options)) {
        free(pending->commands);
        memset(pending, 0, sizeof(*pending));
        return 0;
    }
    *out_commands = pending->commands;
    *out_command_count = pending->command_count;
    *out_scan_control = pending->scan_control;
    *out_scan_type = pending->scan_type;
    memset(pending, 0, sizeof(*pending));
    return 1;
}

void font_engine_pending_outline_store(FontEngineFont *font, uint32_t glyph_id,
                                           const FontEngineGlyphRenderOptions *options,
                                           FontEngineOutlineCommand **commands, uint32_t command_count,
                                           uint16_t scan_control, uint16_t scan_type)
{
    FontEnginePendingOutline *pending;
    if (font == 0 || commands == 0 || *commands == 0)
        return;
    pending = &font->pending_outline;
    free(pending->commands);
    memset(pending, 0, sizeof(*pending));
    pending->glyph_id = glyph_id;
    pending->flags = options == 0 ? 0u : options->flags;
    pending->palette_index = options == 0 ? 0u : options->palette_index;
    pending->foreground_rgba = options == 0 ? 0u : options->foreground_rgba;
    pending->options_present = options == 0 ? 0u : 1u;
    cache_subpixel_phase(font, options, &pending->subpixel_x, &pending->subpixel_y);
    pending->animation_frame_index = FONT_ENGINE_RENDER_ANIMATION_FRAME(options);
    pending->scan_control = scan_control;
    pending->scan_type = scan_type;
    pending->commands = *commands;
    pending->command_count = command_count;
    pending->valid = 1;
    *commands = 0;
}

static FontEngineStatus glyph_image(FontEngine *engine, const FontEngineFont *font,
                                       uint64_t face_identity, uint32_t glyph_id,
                                       const FontEngineGlyphRenderOptions *options,
                                       FontEngineGlyphImageInfo *in_out_info, unsigned char *rgba,
                                       uint32_t capacity, const unsigned char **out_pixels)
{
    FontEngineGlyphImageCacheEntry *entry;
    FontEngineGlyphImageInfo cached_info;
    FontEngineStatus status;
    const FontEngineFont *selected_font;
    uint32_t size, version, key_hash;
    if (!engine || !font || !in_out_info || in_out_info->struct_size < sizeof(*in_out_info) ||
        in_out_info->version != FONT_ENGINE_ABI_VERSION || (rgba == 0 && capacity != 0u))
        return font_engine_glyph_image_uncached(engine, font, face_identity, glyph_id, options,
                                                    in_out_info, rgba, capacity);
    selected_font = font_engine_font_for_face(font, face_identity);
    if (selected_font == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (selected_font != font)
        return glyph_image(engine, selected_font, face_identity, glyph_id, options, in_out_info, rgba,
                           capacity, out_pixels);
    if (face_identity == 0u || face_identity != font->face_identity || font->em_size <= 0.0 ||
        font->em_size > 1000000.0 ||
        (options != 0 && (options->struct_size < FONT_ENGINE_GLYPH_RENDER_OPTIONS_BASE_SIZE ||
                          options->version != FONT_ENGINE_ABI_VERSION ||
                          ((options->flags & FONT_ENGINE_RENDER_MAC_NFNT_BACKGROUND) != 0u &&
                           options->struct_size < FONT_ENGINE_GLYPH_RENDER_OPTIONS_BACKGROUND_SIZE))))
        return font_engine_glyph_image_uncached(engine, font, face_identity, glyph_id, options,
                                                    in_out_info, rgba, capacity);
    key_hash = cache_key_hash(font, glyph_id, options);
    entry = cache_find((FontEngineFont *)font, glyph_id, options, key_hash);
    if (entry == 0 || (rgba != 0 && entry->rgba == 0)) {
        size = in_out_info->struct_size;
        version = in_out_info->version;
        status = font_engine_glyph_image_uncached(engine, font, face_identity, glyph_id, options,
                                                      in_out_info, rgba, capacity);
        if (status == FONT_ENGINE_OK)
            cache_store((FontEngineFont *)font, glyph_id, key_hash, options, in_out_info, rgba);
        if (status == FONT_ENGINE_OK && out_pixels != 0)
            *out_pixels = rgba;
        in_out_info->struct_size = size;
        in_out_info->version = version;
        return status;
    }
    cache_touch((FontEngineFont *)font, entry);
    cached_info = entry->info;
    size = in_out_info->struct_size;
    version = in_out_info->version;
    *in_out_info = cached_info;
    in_out_info->struct_size = size;
    in_out_info->version = version;
    if (out_pixels != 0 && entry->rgba != 0) {
        *out_pixels = entry->rgba;
        return FONT_ENGINE_OK;
    }
    if (rgba == 0)
        return FONT_ENGINE_OK;
    if (capacity < entry->info.required_bytes)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    if (entry->info.required_bytes != 0u)
        memcpy(rgba, entry->rgba, entry->info.required_bytes);
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_glyph_image(FontEngine *engine, const FontEngineFont *font,
                                                uint64_t face_identity, uint32_t glyph_id,
                                                const FontEngineGlyphRenderOptions *options,
                                                FontEngineGlyphImageInfo *info, unsigned char *rgba,
                                                uint32_t capacity)
{
    return glyph_image(engine, font, face_identity, glyph_id, options, info, rgba, capacity, 0);
}

FontEngineStatus font_engine_glyph_image_view(FontEngine *engine, const FontEngineFont *font,
                                                     uint64_t face_identity, uint32_t glyph_id,
                                                     const FontEngineGlyphRenderOptions *options,
                                                     FontEngineGlyphImageInfo *info,
                                                     unsigned char *scratch, uint32_t capacity,
                                                     const unsigned char **out_pixels)
{
    FontEngineStatus status;
    if (out_pixels == 0 || scratch == 0 || capacity == 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_pixels = 0;
    status = glyph_image(engine, font, face_identity, glyph_id, options, info, scratch, capacity, out_pixels);
    if (status == FONT_ENGINE_OK && *out_pixels == 0)
        *out_pixels = scratch;
    return status;
}
