#include "fontengine/core/FontEngineInternal.h"

#include <string.h>

static FontEngineStatus sfn_outline_count(const FontEngineFont *font,
                                             const FontEngineReaderAbi *reader, uint32_t glyph_id,
                                             uint32_t *out_count)
{
    FontEngineSfnGlyphInfo glyph;
    uint64_t count = 0u;
    uint32_t layer_index;
    FontEngineStatus status;
    memset(&glyph, 0, sizeof(glyph));
    glyph.struct_size = (uint32_t)sizeof(glyph);
    glyph.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.sfn.glyph(font->sfn_view, glyph_id, &glyph);
    if (status != FONT_ENGINE_OK)
        return status;
    for (layer_index = 0u; layer_index < glyph.layer_count; ++layer_index) {
        FontEngineSfnLayerInfo layer;
        FontEngineSfnFragmentInfo fragment;
        memset(&layer, 0, sizeof(layer));
        layer.struct_size = (uint32_t)sizeof(layer);
        layer.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->specialized.sfn.layer(font->sfn_view, glyph_id, layer_index, &layer);
        if (status != FONT_ENGINE_OK)
            return status;
        memset(&fragment, 0, sizeof(fragment));
        fragment.struct_size = (uint32_t)sizeof(fragment);
        fragment.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->specialized.sfn.fragment_info(font->sfn_view, layer.fragment_id, &fragment);
        if (status != FONT_ENGINE_OK)
            return status;
        if (fragment.type == FONT_ENGINE_SFN_FRAGMENT_CONTOUR && fragment.command_count != 0u) {
            count += (uint64_t)fragment.command_count + 1u;
            if (count > 1048576u)
                return FONT_ENGINE_INVALID_FONT;
        }
    }
    *out_count = (uint32_t)count;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_sfn_glyph_outline(const FontEngineFont *font,
                                                      const FontEngineReaderAbi *reader, uint32_t glyph_id,
                                                      FontEngineOutlineCommand *commands,
                                                      uint32_t capacity, uint32_t *out_count)
{
    FontEngineSfnGlyphInfo glyph;
    FontEngineStatus status;
    uint32_t required, layer_index, output = 0u;
    double scale;
    if (font == 0 || reader == 0 || out_count == 0 || font->sfn_view == 0 ||
        reader->specialized.sfn.glyph == 0 || reader->specialized.sfn.layer == 0 ||
        reader->specialized.sfn.fragment_info == 0 || reader->specialized.sfn.fragment_command == 0 ||
        (commands == 0 && capacity != 0u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    if (font->face_info.units_per_em <= 0.0 || font->em_size <= 0.0 || font->em_size > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    scale = font->em_size / font->face_info.units_per_em;
    if (!(scale > 0.0) || scale > 1000000.0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    status = sfn_outline_count(font, reader, glyph_id, &required);
    if (status != FONT_ENGINE_OK)
        return status;
    *out_count = required;
    if (required == 0u)
        return FONT_ENGINE_OK;
    if (capacity < required)
        return FONT_ENGINE_BUFFER_TOO_SMALL;
    memset(&glyph, 0, sizeof(glyph));
    glyph.struct_size = (uint32_t)sizeof(glyph);
    glyph.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.sfn.glyph(font->sfn_view, glyph_id, &glyph);
    if (status != FONT_ENGINE_OK)
        return status;
    for (layer_index = 0u; layer_index < glyph.layer_count; ++layer_index) {
        FontEngineSfnLayerInfo layer;
        FontEngineSfnFragmentInfo fragment;
        uint32_t command_index;
        memset(&layer, 0, sizeof(layer));
        layer.struct_size = (uint32_t)sizeof(layer);
        layer.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->specialized.sfn.layer(font->sfn_view, glyph_id, layer_index, &layer);
        if (status != FONT_ENGINE_OK)
            return status;
        memset(&fragment, 0, sizeof(fragment));
        fragment.struct_size = (uint32_t)sizeof(fragment);
        fragment.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->specialized.sfn.fragment_info(font->sfn_view, layer.fragment_id, &fragment);
        if (status != FONT_ENGINE_OK)
            return status;
        if (fragment.type != FONT_ENGINE_SFN_FRAGMENT_CONTOUR || fragment.command_count == 0u)
            continue;
        for (command_index = 0u; command_index < fragment.command_count; ++command_index) {
            FontEngineSfnContourCommand source;
            FontEngineOutlineCommand *target = &commands[output++];
            memset(&source, 0, sizeof(source));
            status = reader->specialized.sfn.fragment_command(font->sfn_view, layer.fragment_id,
                                                              command_index, &source);
            if (status != FONT_ENGINE_OK)
                return status;
            memset(target, 0, sizeof(*target));
            switch (source.type) {
            case FONT_ENGINE_SFN_CONTOUR_MOVE:
                target->opcode = FONT_ENGINE_OUTLINE_MOVE;
                target->x1 = ((double)source.end_x + layer.x) * scale;
                target->y1 = ((double)source.end_y + layer.y) * scale;
                break;
            case FONT_ENGINE_SFN_CONTOUR_LINE:
                target->opcode = FONT_ENGINE_OUTLINE_LINE;
                target->x1 = ((double)source.end_x + layer.x) * scale;
                target->y1 = ((double)source.end_y + layer.y) * scale;
                break;
            case FONT_ENGINE_SFN_CONTOUR_QUADRATIC:
                target->opcode = FONT_ENGINE_OUTLINE_QUADRATIC;
                target->x1 = ((double)source.control1_x + layer.x) * scale;
                target->y1 = ((double)source.control1_y + layer.y) * scale;
                target->x2 = ((double)source.end_x + layer.x) * scale;
                target->y2 = ((double)source.end_y + layer.y) * scale;
                break;
            case FONT_ENGINE_SFN_CONTOUR_CUBIC:
                target->opcode = FONT_ENGINE_OUTLINE_CUBIC;
                target->x1 = ((double)source.control1_x + layer.x) * scale;
                target->y1 = ((double)source.control1_y + layer.y) * scale;
                target->x2 = ((double)source.control2_x + layer.x) * scale;
                target->y2 = ((double)source.control2_y + layer.y) * scale;
                target->x3 = ((double)source.end_x + layer.x) * scale;
                target->y3 = ((double)source.end_y + layer.y) * scale;
                break;
            default:
                return FONT_ENGINE_INVALID_FONT;
            }
        }
        memset(&commands[output], 0, sizeof(commands[output]));
        commands[output++].opcode = FONT_ENGINE_OUTLINE_CLOSE;
    }
    *out_count = output;
    return FONT_ENGINE_OK;
}
