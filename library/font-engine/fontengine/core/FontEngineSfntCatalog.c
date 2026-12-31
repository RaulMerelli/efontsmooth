#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/reader/Woff2Reader.h"

#include <stdlib.h>
#include <string.h>

#define FONT_ENGINE_MAX_TTC_FACES 4096u

static uint32_t read_u32_be(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) |
           (uint32_t)bytes[3];
}

FontEngineStatus font_engine_count_sfnt_faces(const unsigned char *bytes, uint32_t byte_count,
                                                     uint32_t *out_count, FontEngineCachedFace **out_faces)
{
    const FontEngineReaderAbi *reader;
    FontEngineSfntView *view;
    FontEngineCachedFace *faces;
    FontEngineSfntInfo info;
    uint32_t count;
    uint32_t index;
    FontEngineStatus status;

    if (out_count == 0 || out_faces == 0 || byte_count < 4)
        return FONT_ENGINE_INVALID_FONT;
    *out_count = 0u;
    *out_faces = 0;
    if (memcmp(bytes, "wOFF", 4) == 0) {
        count = 1u;
    } else if (memcmp(bytes, "wOF2", 4) == 0) {
        Woff2Result woff2_status = fe_woff2_face_count(bytes, byte_count, &count);
        if (woff2_status == FE_WOFF2_OUT_OF_MEMORY)
            return FONT_ENGINE_OUT_OF_MEMORY;
        if (woff2_status == FE_WOFF2_UNSUPPORTED)
            return FONT_ENGINE_UNSUPPORTED;
        if (woff2_status != FE_WOFF2_OK)
            return FONT_ENGINE_INVALID_FONT;
    } else if (memcmp(bytes, "ttcf", 4) == 0) {
        if (byte_count < 12)
            return FONT_ENGINE_INVALID_FONT;
        if (read_u32_be(bytes + 4) != 0x00010000u && read_u32_be(bytes + 4) != 0x00020000u)
            return FONT_ENGINE_INVALID_FONT;
        count = read_u32_be(bytes + 8);
        if (count == 0 || count > FONT_ENGINE_MAX_TTC_FACES)
            return FONT_ENGINE_INVALID_FONT;
    } else {
        if (memcmp(bytes, "\000\001\000\000", 4) != 0 && memcmp(bytes, "OTTO", 4) != 0 &&
            memcmp(bytes, "true", 4) != 0 && memcmp(bytes, "typ1", 4) != 0)
            return FONT_ENGINE_UNSUPPORTED;
        count = 1;
    }

    reader = font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    if (reader == 0 || reader->open_sfnt == 0 || reader->close_sfnt == 0 || reader->sfnt_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    faces = (FontEngineCachedFace *)calloc(count, sizeof(FontEngineCachedFace));
    if (faces == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (index = 0; index < count; ++index) {
        view = 0;
        status = reader->open_sfnt(bytes, byte_count, index, &view);
        if (status != FONT_ENGINE_OK) {
            free(faces);
            return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
        }
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        info.version = FONT_ENGINE_READER_ABI_VERSION;
        status = reader->sfnt_info(view, &info);
        if (status == FONT_ENGINE_OK)
            font_engine_read_axis_ranges(view, &faces[index].axes);
        reader->close_sfnt(view);
        if (status != FONT_ENGINE_OK || info.family_length > FONT_ENGINE_READER_NAME_CAPACITY ||
            info.style_length > FONT_ENGINE_READER_NAME_CAPACITY ||
            info.full_name_length > FONT_ENGINE_READER_NAME_CAPACITY ||
            info.postscript_name_length > FONT_ENGINE_READER_NAME_CAPACITY) {
            free(faces);
            return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
        }
        faces[index].family_length = info.family_length;
        faces[index].style_length = info.style_length;
        faces[index].full_name_length = info.full_name_length;
        faces[index].postscript_name_length = info.postscript_name_length;
        memcpy(faces[index].family, info.family, (size_t)info.family_length * sizeof(uint16_t));
        memcpy(faces[index].style, info.style, (size_t)info.style_length * sizeof(uint16_t));
        memcpy(faces[index].full_name, info.full_name, (size_t)info.full_name_length * sizeof(uint16_t));
        memcpy(faces[index].postscript_name, info.postscript_name,
               (size_t)info.postscript_name_length * sizeof(uint16_t));
        faces[index].info.struct_size = (uint32_t)sizeof(FontEngineFaceInfo);
        faces[index].info.version = FONT_ENGINE_ABI_VERSION;
        faces[index].info.face_index = index;
        faces[index].info.flags = 0u;
        if ((info.flags & FONT_ENGINE_SFNT_INFO_UNICODE) != 0u)
            faces[index].info.flags |= FONT_ENGINE_FACE_INFO_UNICODE;
        if ((info.flags & FONT_ENGINE_SFNT_INFO_BITMAP) != 0u)
            faces[index].info.flags |= FONT_ENGINE_FACE_INFO_BITMAP;
        if ((info.flags & FONT_ENGINE_SFNT_INFO_OUTLINE) != 0u)
            faces[index].info.flags |= FONT_ENGINE_FACE_INFO_OUTLINE;
        if ((info.flags & FONT_ENGINE_SFNT_INFO_COLOR) != 0u)
            faces[index].info.flags |= FONT_ENGINE_FACE_INFO_COLOR;
        if ((info.flags & FONT_ENGINE_SFNT_INFO_VARIABLE) != 0u)
            faces[index].info.flags |= FONT_ENGINE_FACE_INFO_VARIABLE;
        if ((info.flags & FONT_ENGINE_SFNT_INFO_METADATA_ONLY) != 0u)
            faces[index].info.flags |= FONT_ENGINE_FACE_INFO_METADATA_ONLY;
        faces[index].info.weight = info.weight_class;
        switch (info.width_class) {
        case 1u:
            faces[index].info.width = 0.5;
            break;
        case 2u:
            faces[index].info.width = 0.625;
            break;
        case 3u:
            faces[index].info.width = 0.75;
            break;
        case 4u:
            faces[index].info.width = 0.875;
            break;
        case 6u:
            faces[index].info.width = 1.125;
            break;
        case 7u:
            faces[index].info.width = 1.25;
            break;
        case 8u:
            faces[index].info.width = 1.5;
            break;
        case 9u:
            faces[index].info.width = 2.0;
            break;
        default:
            faces[index].info.width = 1.0;
            break;
        }
        if ((info.selection_flags & 0x0200u) != 0u)
            faces[index].info.style = FONT_ENGINE_STYLE_OBLIQUE;
        else if ((info.selection_flags & 1u) != 0u || (info.mac_style & 2u) != 0u)
            faces[index].info.style = FONT_ENGINE_STYLE_ITALIC;
        else
            faces[index].info.style = FONT_ENGINE_STYLE_NORMAL;
        faces[index].info.units_per_em = info.units_per_em;
        faces[index].info.glyph_count = info.glyph_count;
        faces[index].info.ascent = info.ascent;
        faces[index].info.descent = info.descent;
        faces[index].info.line_gap = info.line_gap;
        if ((info.selection_flags & 0x0080u) != 0u && info.has_typographic_metrics != 0u) {
            faces[index].info.ascent = info.typographic_ascent;
            faces[index].info.descent = info.typographic_descent;
            faces[index].info.line_gap = info.typographic_line_gap;
            faces[index].info.flags |= FONT_ENGINE_FACE_INFO_TYPOGRAPHIC_METRICS;
        } else if (info.has_windows_metrics != 0u &&
                   (info.windows_ascent != 0u || info.windows_descent != 0u)) {
            faces[index].info.ascent = info.windows_ascent;
            faces[index].info.descent = info.windows_descent;
        }
        faces[index].sfnt_metrics.struct_size = (uint32_t)sizeof(FontEngineMetrics);
        faces[index].sfnt_metrics.version = FONT_ENGINE_ABI_VERSION;
        faces[index].sfnt_metrics.x_height = info.x_height;
        faces[index].sfnt_metrics.cap_height = info.cap_height;
        faces[index].sfnt_metrics.underline_position = info.underline_position;
        faces[index].sfnt_metrics.underline_thickness = info.underline_thickness;
        faces[index].sfnt_metrics.strike_position = info.strike_position;
        faces[index].sfnt_metrics.strike_thickness = info.strike_thickness;
        faces[index].has_sfnt_metrics = 1;
    }
    *out_count = count;
    *out_faces = faces;
    return FONT_ENGINE_OK;
}
