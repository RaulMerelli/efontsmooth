#include "fontengine/core/FontEngineHintedOutline.h"
#include "fontengine/core/FontEngineGlyphImageTransform.h"
#include "fontengine/reader/SfntOutline.h"
#include "fontengine/reader/SfntGasp.h"

int font_engine_lcd_smoothing_mode(const FontEngineFont *font, uint32_t flags)
{
    if (font->source_kind != FONT_ENGINE_SOURCE_SFNT || !font->has_sfnt_gasp_behavior ||
        font->sfnt_gasp_version != 1u || (flags & FONT_ENGINE_RENDER_LCD) == 0u ||
        (flags & (FONT_ENGINE_RENDER_LCD_VERTICAL | FONT_ENGINE_RENDER_CLEARTYPE |
                  FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING | FONT_ENGINE_RENDER_HINTED |
                  FONT_ENGINE_RENDER_NO_HINTING)) != 0u)
        return 0;
    return (font->sfnt_gasp_behavior & FE_SFNT_GASP_SYMMETRIC_SMOOTHING) != 0u ? 2 : 1;
}

uint32_t font_engine_gasp_lcd_flags(const FontEngineFont *font, uint32_t flags)
{
    if (font->source_kind != FONT_ENGINE_SOURCE_SFNT || !font->has_sfnt_gasp_behavior ||
        (flags & FONT_ENGINE_RENDER_LCD) == 0u ||
        (flags & (FONT_ENGINE_RENDER_NO_HINTING | FONT_ENGINE_RENDER_HINTED)) != 0u)
        return flags;
    if ((font->sfnt_gasp_behavior & FE_SFNT_GASP_SYMMETRIC_GRIDFIT) != 0u ||
        (font->sfnt_gasp_version == 0u &&
         (flags & (FONT_ENGINE_RENDER_LCD_VERTICAL | FONT_ENGINE_RENDER_CLEARTYPE |
                   FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING)) == 0u &&
         (font->sfnt_gasp_behavior & FE_SFNT_GASP_GRIDFIT) != 0u))
        flags |= FONT_ENGINE_RENDER_HINTED | FONT_ENGINE_RENDER_LCD_COMPATIBLE_HINTING;
    return flags;
}

FontEngineStatus font_engine_hinted_outline(const FontEngineFont *font, uint32_t glyph_id, double ppem, uint32_t flags,
    FontEngineOutlineCommand *commands, uint32_t capacity, uint32_t *count,
    uint16_t *scan_control, uint16_t *scan_type)
{
    if (font->source_kind == FONT_ENGINE_SOURCE_TYPE1) {
        const FontEngineReaderAbi *reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
        FontEngineStatus status;
        *scan_control = *scan_type = 0u;
        if (reader == 0 || reader->type1.glyph_outline_hinted == 0 || font->type1_paint_type != 0u)
            return FONT_ENGINE_UNSUPPORTED;
        status = reader->type1.glyph_outline_hinted(font->type1_view, glyph_id, ppem, flags, commands, capacity, count);
        /* The Type 1 reader reports a successful size query. The shared outline
         * path uses BUFFER_TOO_SMALL to request storage for nonempty outlines. */
        if (status == FONT_ENGINE_OK && commands == 0 && *count != 0u)
            return FONT_ENGINE_BUFFER_TOO_SMALL;
        if (status == FONT_ENGINE_OK && font->synthetic_bold)
            status = font_engine_outline_embolden(commands, *count, font->face_info.units_per_em / 24.0);
        if (status == FONT_ENGINE_OK)
            font_engine_outline_slant(commands, *count, font->synthetic_slant);
        return status;
    }
    if (font->source_kind != FONT_ENGINE_SOURCE_SFNT)
        return FONT_ENGINE_UNSUPPORTED;
    {
        FontEngineStatus status = font_engine_sfnt_view_glyph_outline_hinted(
            font->sfnt_view, glyph_id, ppem, font->point_size, flags, commands, capacity, count, scan_control, scan_type);
        if (status == FONT_ENGINE_OK && font->synthetic_bold)
            status = font_engine_outline_embolden(commands, *count, font->face_info.units_per_em / 24.0);
        if (status == FONT_ENGINE_OK)
            font_engine_outline_slant(commands, *count, font->synthetic_slant);
        return status;
    }
}
