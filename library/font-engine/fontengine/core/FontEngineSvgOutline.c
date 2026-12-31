#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/abi/FontEngineSvgMetricsAbi.h"

#include <string.h>

FontEngineStatus font_engine_svg_glyph_outline(const FontEngineFont *font,
                                                      const FontEngineReaderAbi *reader, uint32_t glyph_id,
                                                      FontEngineOutlineCommand *commands,
                                                      uint32_t capacity, uint32_t *out_count)
{
    FontEngineSvgFontInfo font_info;
    FontEngineSvgGlyphInfo glyph_info;
    FontEngineSvgPathCommand path;
    FontEngineOutlineCommand outline;
    uint32_t command_count;
    uint32_t index;
    double scale;
    double origin_x, origin_y, advance, vertical_x, vertical_y;
    const FontEngineSvgMetricsAbi *metrics;
    FontEngineStatus status;

    if (font == 0 || font->svg_font_view == 0 || reader == 0 || out_count == 0 ||
        (commands == 0 && capacity != 0u) || reader->specialized.svg_font.info == 0 ||
        reader->specialized.svg_font.glyph_command == 0 || reader->specialized.svg_font.missing_command == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(&font_info, 0, sizeof(font_info));
    font_info.struct_size = (uint32_t)sizeof(font_info);
    font_info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.svg_font.info(font->svg_font_view, &font_info);
    if (status != FONT_ENGINE_OK || !(font_info.units_per_em > 0.0))
        return FONT_ENGINE_INVALID_FONT;
    command_count = font_info.missing_command_count;
    if (glyph_id != 0u) {
        if (glyph_id - 1u >= font_info.glyph_count || reader->specialized.svg_font.glyph == 0)
            return FONT_ENGINE_NOT_FOUND;
        memset(&glyph_info, 0, sizeof(glyph_info));
        glyph_info.struct_size = (uint32_t)sizeof(glyph_info);
        glyph_info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->specialized.svg_font.glyph(font->svg_font_view, glyph_id - 1u, &glyph_info);
        if (status != FONT_ENGINE_OK)
            return status;
        command_count = glyph_info.command_count;
    }
    *out_count = command_count;
    if (command_count == 0u)
        return FONT_ENGINE_OK;
    if (capacity < command_count)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    scale = font->em_size / font_info.units_per_em;
    if (!(scale > 0.0) || scale > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    metrics = font_engine_svg_metrics_get_abi(FONT_ENGINE_SVG_METRICS_ABI_VERSION);
    if (metrics == 0 ||
        metrics->metrics(font->svg_font_view, glyph_id ? glyph_id - 1u : 0xffffffffu, &origin_x, &origin_y,
                         &advance, &vertical_x, &vertical_y) != FONT_ENGINE_OK)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < command_count; ++index) {
        if (glyph_id == 0u)
            status = reader->specialized.svg_font.missing_command(font->svg_font_view, index, &path);
        else
            status =
                reader->specialized.svg_font.glyph_command(font->svg_font_view, glyph_id - 1u, index, &path);
        if (status != FONT_ENGINE_OK)
            return status;
        memset(&outline, 0, sizeof(outline));
        switch (path.type) {
        case FONT_ENGINE_SVG_PATH_MOVE:
            outline.opcode = FONT_ENGINE_OUTLINE_MOVE;
            outline.x1 = path.end_x;
            outline.y1 = path.end_y;
            break;
        case FONT_ENGINE_SVG_PATH_LINE:
            outline.opcode = FONT_ENGINE_OUTLINE_LINE;
            outline.x1 = path.end_x;
            outline.y1 = path.end_y;
            break;
        case FONT_ENGINE_SVG_PATH_QUADRATIC:
            outline.opcode = FONT_ENGINE_OUTLINE_QUADRATIC;
            outline.x1 = path.control1_x;
            outline.y1 = path.control1_y;
            outline.x2 = path.end_x;
            outline.y2 = path.end_y;
            break;
        case FONT_ENGINE_SVG_PATH_CUBIC:
            outline.opcode = FONT_ENGINE_OUTLINE_CUBIC;
            outline.x1 = path.control1_x;
            outline.y1 = path.control1_y;
            outline.x2 = path.control2_x;
            outline.y2 = path.control2_y;
            outline.x3 = path.end_x;
            outline.y3 = path.end_y;
            break;
        case FONT_ENGINE_SVG_PATH_CLOSE:
            outline.opcode = FONT_ENGINE_OUTLINE_CLOSE;
            break;
        default:
            return FONT_ENGINE_INVALID_FONT;
        }
        if (path.type != FONT_ENGINE_SVG_PATH_CLOSE) {
            outline.x1 -= origin_x;
            outline.y1 -= origin_y;
            if (path.type == FONT_ENGINE_SVG_PATH_QUADRATIC ||
                path.type == FONT_ENGINE_SVG_PATH_CUBIC) {
                outline.x2 -= origin_x;
                outline.y2 -= origin_y;
            }
            if (path.type == FONT_ENGINE_SVG_PATH_CUBIC) {
                outline.x3 -= origin_x;
                outline.y3 -= origin_y;
            }
        }
        outline.x1 *= scale;
        outline.y1 *= scale;
        outline.x2 *= scale;
        outline.y2 *= scale;
        outline.x3 *= scale;
        outline.y3 *= scale;
        commands[index] = outline;
    }
    return FONT_ENGINE_OK;
}
