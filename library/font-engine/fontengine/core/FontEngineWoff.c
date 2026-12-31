#include "fontengine/core/FontEngineWoff.h"
#include "fontengine/reader/WoffMetadata.h"

FontEngineStatus font_engine_woff_block(FontEngine *engine, const FontEngineFont *font,
                                               FontEngineWoffBlock block, unsigned char *buffer,
                                               uint32_t capacity, uint32_t *out_required)
{
    if (out_required == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_required = 0u;
    if (engine == 0 || font == 0 || (buffer == 0 && capacity != 0u) ||
        (block != FONT_ENGINE_WOFF_METADATA_XML && block != FONT_ENGINE_WOFF_PRIVATE_DATA))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (font->source_kind != FONT_ENGINE_SOURCE_SFNT)
        return FONT_ENGINE_UNSUPPORTED;
    return fe_woff_read_block(font->source_bytes, font->source_byte_count, block, buffer, capacity,
                               out_required);
}
