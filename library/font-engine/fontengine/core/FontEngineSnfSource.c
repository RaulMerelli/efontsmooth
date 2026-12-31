#include "fontengine/core/FontEngineInternal.h"

#include <string.h>

FontEngineStatus font_engine_snf_source_info(const unsigned char *bytes, uint32_t byte_count,
                                                    const FontEngineReaderAbi *reader,
                                                    FontEngineCachedFace *face)
{
    static const unsigned char fallback_name[] = "SNF v4";
    FontEngineSnfView *view = 0;
    FontEngineSnfInfo info;
    FontEngineStatus status;
    const unsigned char *name;
    uint32_t name_length, name_start, index;
    double units_per_em;

    if (bytes == 0 || reader == 0 || face == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (reader->open_snf == 0 || reader->close_snf == 0 || reader->snf_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->open_snf(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->snf_info(view, &info);
    reader->close_snf(view);
    if (status != FONT_ENGINE_OK || info.glyph_slot_count == 0u || info.glyph_count == 0u ||
        info.ascent < 0 || info.descent < 0 || (info.ascent == 0 && info.descent == 0) ||
        info.name_length > FONT_ENGINE_READER_NAME_CAPACITY)
        return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
    memset(face, 0, sizeof(*face));
    face->info.struct_size = (uint32_t)sizeof(face->info);
    face->info.version = FONT_ENGINE_ABI_VERSION;
    face->info.flags = FONT_ENGINE_FACE_INFO_BITMAP;
    face->info.weight = 400u;
    face->info.width = 1.0;
    face->info.style = FONT_ENGINE_STYLE_NORMAL;
    units_per_em = (double)info.ascent + (double)info.descent;
    face->info.units_per_em = units_per_em;
    face->info.glyph_count = info.glyph_count;
    face->info.ascent = (double)info.ascent;
    face->info.descent = -(double)info.descent;
    face->source_kind = FONT_ENGINE_SOURCE_SNF;
    name = info.name_length != 0u ? info.name : fallback_name;
    name_length = info.name_length != 0u ? info.name_length : (uint32_t)(sizeof(fallback_name) - 1u);
    name_start = 0u;
    while (name_length > name_start &&
           (name[name_length - 1u] == 0u || name[name_length - 1u] == (unsigned char)' '))
        --name_length;
    while (name_start < name_length && name[name_start] == (unsigned char)' ')
        ++name_start;
    for (index = name_start; index < name_length; ++index)
        face->family[index - name_start] = name[index];
    face->family_length = (uint16_t)(name_length - name_start);
    return FONT_ENGINE_OK;
}
