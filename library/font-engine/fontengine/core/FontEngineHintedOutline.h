#ifndef FONT_ENGINE_HINTED_OUTLINE_H
#define FONT_ENGINE_HINTED_OUTLINE_H

#include "fontengine/core/FontEngineInternal.h"

/* Default horizontal LCD only. Explicit hint and raster modes keep their
 * existing contracts. Version 0 does not specify symmetric smoothing. */
int font_engine_lcd_smoothing_mode(const FontEngineFont *font, uint32_t flags);
uint32_t font_engine_gasp_lcd_flags(const FontEngineFont *font, uint32_t flags);

FontEngineStatus font_engine_hinted_outline(const FontEngineFont *font, uint32_t glyph_id,
                                                   double ppem, uint32_t flags,
                                                   FontEngineOutlineCommand *commands, uint32_t capacity,
                                                   uint32_t *count, uint16_t *scan_control,
                                                   uint16_t *scan_type);

#endif
