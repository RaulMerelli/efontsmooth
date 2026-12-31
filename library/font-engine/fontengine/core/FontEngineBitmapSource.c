#include "fontengine/core/FontEngineInternal.h"
#include "fontengine/core/FontEnginePfmCodepage.h"

#include <string.h>

static void initialize_face(FontEngineCachedFace *face, uint32_t flags, uint32_t glyph_count,
                            double units_per_em, double ascent, double descent)
{
    memset(face, 0, sizeof(*face));
    face->info.struct_size = (uint32_t)sizeof(FontEngineFaceInfo);
    face->info.version = FONT_ENGINE_ABI_VERSION;
    face->info.flags = flags | FONT_ENGINE_FACE_INFO_BITMAP;
    face->info.weight = 400u;
    face->info.width = 1.0;
    face->info.style = FONT_ENGINE_STYLE_NORMAL;
    face->info.units_per_em = units_per_em;
    face->info.glyph_count = glyph_count;
    face->info.ascent = ascent;
    face->info.descent = descent;
}

static FontEngineStatus copy_byte_name(const unsigned char *bytes, uint32_t length,
                                          FontEngineCachedFace *face)
{
    uint32_t index;

    if (length > FONT_ENGINE_READER_NAME_CAPACITY)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < length; ++index)
        face->family[index] = bytes[index];
    while (length > 0u && (face->family[length - 1u] == 0x20u || face->family[length - 1u] == 0u))
        --length;
    while (length > 0u && face->family[0] == 0x20u) {
        memmove(face->family, face->family + 1, (size_t)(length - 1u) * sizeof(uint16_t));
        --length;
    }
    face->family_length = (uint16_t)length;
    return FONT_ENGINE_OK;
}

static FontEngineStatus bdf_info(const unsigned char *bytes, uint32_t byte_count,
                                    const FontEngineReaderAbi *reader, FontEngineCachedFace *face)
{
    FontEngineBdfView *view = 0;
    FontEngineBdfInfo info;
    FontEngineStatus status;

    if (reader->open_bdf == 0 || reader->close_bdf == 0 || reader->bdf_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->open_bdf(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->bdf_info(view, &info);
    reader->close_bdf(view);
    if (status != FONT_ENGINE_OK || info.cell_height <= 0 || info.glyph_count == 0u)
        return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
    initialize_face(face, 0u, info.glyph_count, info.cell_height, info.ascent, info.descent);
    face->source_kind = FONT_ENGINE_SOURCE_BDF;
    return copy_byte_name(info.name, info.name_length, face);
}

static FontEngineStatus psf_info(const unsigned char *bytes, uint32_t byte_count,
                                    const FontEngineReaderAbi *reader, FontEngineCachedFace *face)
{
    static const unsigned char family[] = {'P', 'S', 'F'};
    FontEnginePsfView *view = 0;
    FontEnginePsfInfo info;
    FontEngineStatus status;
    uint32_t flags;

    if (reader->open_psf == 0 || reader->close_psf == 0 || reader->psf_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->open_psf(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->psf_info(view, &info);
    reader->close_psf(view);
    if (status != FONT_ENGINE_OK || info.height <= 0 || info.glyph_count == 0u)
        return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
    flags = info.has_unicode_table != 0u ? FONT_ENGINE_FACE_INFO_UNICODE : 0u;
    initialize_face(face, flags, info.glyph_count, info.height, info.height, 0.0);
    face->source_kind = FONT_ENGINE_SOURCE_PSF;
    return copy_byte_name(family, (uint32_t)sizeof(family), face);
}

static FontEngineStatus pcf_info(const unsigned char *bytes, uint32_t byte_count,
                                    const FontEngineReaderAbi *reader, FontEngineCachedFace *face)
{
    FontEnginePcfView *view = 0;
    FontEnginePcfInfo info;
    FontEngineStatus status;

    if (reader->open_pcf == 0 || reader->close_pcf == 0 || reader->pcf_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->open_pcf(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->pcf_info(view, &info);
    reader->close_pcf(view);
    if (status != FONT_ENGINE_OK || info.glyph_count == 0u)
        return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
    initialize_face(face, 0u, info.glyph_count, info.ascent + info.descent, info.ascent, info.descent);
    face->source_kind = FONT_ENGINE_SOURCE_PCF;
    return copy_byte_name(info.name, info.name_length, face);
}

static FontEngineStatus vfont_info(const unsigned char *bytes, uint32_t byte_count,
                                      const FontEngineReaderAbi *reader, FontEngineCachedFace *face)
{
    static const unsigned char family[] = {'V', 'F', 'O', 'N', 'T'};
    FontEngineVfontView *view = 0;
    FontEngineVfontInfo info;
    FontEngineStatus status;

    if (reader->open_vfont == 0 || reader->close_vfont == 0 || reader->vfont_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->open_vfont(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->vfont_info(view, &info);
    reader->close_vfont(view);
    if (status != FONT_ENGINE_OK || info.maximum_height <= 0 || info.glyph_count == 0u)
        return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
    initialize_face(face, 0u, info.glyph_count, info.maximum_height, info.ascent, info.descent);
    face->source_kind = FONT_ENGINE_SOURCE_VFONT;
    return copy_byte_name(family, (uint32_t)sizeof(family), face);
}

static FontEngineStatus bmf_info(const unsigned char *bytes, uint32_t byte_count,
                                    const FontEngineReaderAbi *reader, FontEngineCachedFace *face)
{
    FontEngineBmfView *view = 0;
    FontEngineBmfInfo info;
    FontEngineStatus status;
    uint32_t flags;

    if (reader->open_bmf == 0 || reader->close_bmf == 0 || reader->bmf_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->open_bmf(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->bmf_info(view, &info);
    reader->close_bmf(view);
    if (status != FONT_ENGINE_OK || info.line_height < 0 || info.glyph_count == 0u)
        return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
    /* BMF glyph images always carry their palette, even with one entry. */
    flags = FONT_ENGINE_FACE_INFO_COLOR;
    initialize_face(face, flags, info.glyph_count, info.line_height == 0 ? 1 : info.line_height, info.ascent,
                    info.descent);
    face->source_kind = FONT_ENGINE_SOURCE_BMF;
    return copy_byte_name(info.name, info.name_length, face);
}

static FontEngineStatus fzx_info(const unsigned char *bytes, uint32_t byte_count,
                                    const FontEngineReaderAbi *reader, FontEngineCachedFace *face)
{
    static const unsigned char family[] = {'F', 'Z', 'X'};
    FontEngineFzxView *view = 0;
    FontEngineFzxInfo info;
    FontEngineStatus status;

    if (reader->open_fzx == 0 || reader->close_fzx == 0 || reader->fzx_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->open_fzx(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->fzx_info(view, &info);
    reader->close_fzx(view);
    if (status != FONT_ENGINE_OK || info.line_height <= 0 || info.glyph_count == 0u)
        return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
    initialize_face(face, 0u, info.glyph_count, info.line_height, info.line_height, 0.0);
    face->source_kind = FONT_ENGINE_SOURCE_FZX;
    return copy_byte_name(family, (uint32_t)sizeof(family), face);
}

static FontEngineStatus mac_nfnt_info(const unsigned char *bytes, uint32_t byte_count,
                                         const FontEngineReaderAbi *reader, FontEngineCachedFace *face)
{
    static const unsigned char family[] = "Macintosh NFNT";
    FontEngineMacNfntView *view = 0;
    FontEngineMacNfntInfo info;
    FontEngineStatus status;

    if (reader->mac.open_nfnt == 0 || reader->mac.close_nfnt == 0 || reader->mac.nfnt_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->mac.open_nfnt(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->mac.nfnt_info(view, &info);
    reader->mac.close_nfnt(view);
    if (status != FONT_ENGINE_OK || info.glyph_count == 0u || info.cell_height <= 0)
        return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
    initialize_face(face, info.has_color_table ? FONT_ENGINE_FACE_INFO_COLOR : 0u, info.glyph_count,
                    info.cell_height, info.ascent, info.descent);
    face->source_kind = FONT_ENGINE_SOURCE_MAC_NFNT;
    return copy_byte_name(family, (uint32_t)(sizeof(family) - 1u), face);
}

static FontEngineStatus pk_info(const unsigned char *bytes, uint32_t byte_count,
                                   const FontEngineReaderAbi *reader, FontEngineCachedFace *face)
{
    FontEnginePkView *view = 0;
    FontEnginePkInfo info;
    FontEngineStatus status;
    double units_per_em;
    if (reader->open_pk == 0 || reader->close_pk == 0 || reader->pk_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->open_pk(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->pk_info(view, &info);
    reader->close_pk(view);
    if (status != FONT_ENGINE_OK || info.glyph_count == 0u || info.design_size == 0u ||
        info.horizontal_pixels_per_point == 0u)
        return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
    units_per_em = ((double)info.design_size * (double)info.horizontal_pixels_per_point) / 4294967296.0;
    if (units_per_em <= 0.0 || units_per_em > 1000000.0)
        return FONT_ENGINE_INVALID_FONT;
    initialize_face(face, 0u, info.glyph_count, units_per_em, units_per_em * 0.8, -units_per_em * 0.2);
    face->source_kind = FONT_ENGINE_SOURCE_PK;
    if (info.comment_length != 0u)
        return copy_byte_name(info.comment, info.comment_length, face);
    {
        static const unsigned char family[] = {'T', 'e', 'X', ' ', 'P', 'K'};
        return copy_byte_name(family, (uint32_t)sizeof(family), face);
    }
}

static FontEngineStatus windows_fnt_info(const unsigned char *bytes, uint32_t byte_count,
                                            const FontEngineReaderAbi *reader,
                                            FontEngineCachedFace *face)
{
    FontEngineWindowsFntView *view = 0;
    FontEngineWindowsFntInfo info;
    FontEngineStatus status;
    uint32_t outline_count = 0u;
    int32_t outline_advance = 0;
    uint32_t flags = 0u;

    if (reader->open_windows_fnt == 0 || reader->close_windows_fnt == 0 || reader->windows_fnt_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->open_windows_fnt(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->windows_fnt_info(view, &info);
    if (status != FONT_ENGINE_OK || info.pixel_height <= 0 || info.glyph_count == 0u) {
        reader->close_windows_fnt(view);
        return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
    }
    if (reader->windows_fnt_vector_outline != 0) {
        status = reader->windows_fnt_vector_outline(view, info.default_codepoint, 0, 0u, &outline_count,
                                                    &outline_advance);
        if (status == FONT_ENGINE_OK || status == FONT_ENGINE_BUFFER_TOO_SMALL)
            flags = FONT_ENGINE_FACE_INFO_OUTLINE;
        else if (status != FONT_ENGINE_UNSUPPORTED) {
            reader->close_windows_fnt(view);
            return status;
        }
    }
    if (info.color_depth > 1u || (info.color_depth == 1u && info.has_color_table))
        flags |= FONT_ENGINE_FACE_INFO_COLOR;
    if (font_engine_windows_fnt_charset_is_unicode(info.character_set, 0u))
        flags |= FONT_ENGINE_FACE_INFO_UNICODE;
    reader->close_windows_fnt(view);
    initialize_face(face, flags, info.glyph_count, info.pixel_height, info.ascent, info.descent);
    face->source_kind = FONT_ENGINE_SOURCE_WINDOWS_FNT;
    face->info.weight = 400u;
    return copy_byte_name(info.face_name, info.face_name_length, face);
}

static FontEngineStatus os2_info(const unsigned char *bytes, uint32_t byte_count,
                                    const FontEngineReaderAbi *reader, FontEngineCachedFace *face)
{
    FontEngineOs2View *view = 0;
    FontEngineOs2Info info;
    FontEngineStatus status;
    uint32_t flags;

    if (reader->open_os2 == 0 || reader->close_os2 == 0 || reader->os2_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->open_os2(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->os2_info(view, &info);
    reader->close_os2(view);
    if (status != FONT_ENGINE_OK || info.em_units <= 0 || info.glyph_count == 0u)
        return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
    flags = (info.definition_flags & 1u) != 0u ? FONT_ENGINE_FACE_INFO_OUTLINE
                                               : FONT_ENGINE_FACE_INFO_BITMAP;
    initialize_face(face, flags, info.glyph_count, info.em_units, info.ascent, info.descent);
    face->source_kind = FONT_ENGINE_SOURCE_OS2_FNT;
    if ((flags & FONT_ENGINE_FACE_INFO_OUTLINE) != 0u)
        face->info.flags &= ~FONT_ENGINE_FACE_INFO_BITMAP;
    return copy_byte_name(info.family_raw, info.family_length, face);
}

static FontEngineStatus sun_news_info(const unsigned char *bytes, uint32_t byte_count,
                                         const FontEngineReaderAbi *reader, FontEngineCachedFace *face)
{
    FontEngineSunNewsView *view = 0;
    FontEngineSunNewsInfo info;
    FontEngineStatus status;

    if (reader->open_sun_news == 0 || reader->close_sun_news == 0 || reader->sun_news_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->open_sun_news(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->sun_news_info(view, &info);
    reader->close_sun_news(view);
    if (status != FONT_ENGINE_OK || info.font_height <= 0 || info.glyph_count == 0u)
        return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
    initialize_face(face, 0u, info.glyph_count, info.font_height, info.ascent, info.descent);
    face->source_kind = FONT_ENGINE_SOURCE_SUN_NEWS;
    return copy_byte_name(info.name, info.name_length, face);
}

static FontEngineStatus dwf_info(const unsigned char *bytes, uint32_t byte_count,
                                    const FontEngineReaderAbi *reader, FontEngineCachedFace *face)
{
    FontEngineDwfView *view = 0;
    FontEngineDwfInfo info;
    FontEngineStatus status;

    if (reader->open_dwf == 0 || reader->close_dwf == 0 || reader->dwf_info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->open_dwf(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->dwf_info(view, &info);
    reader->close_dwf(view);
    if (status != FONT_ENGINE_OK || info.font_height <= 0 || info.glyph_count == 0u)
        return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
    initialize_face(face, 0u, info.glyph_count, info.font_height, info.ascent, info.descent);
    face->source_kind = FONT_ENGINE_SOURCE_DWF;
    return copy_byte_name(info.name, info.name_length, face);
}

static FontEngineStatus amiga_strike_info(const unsigned char *bytes, uint32_t byte_count,
                                             const FontEngineReaderAbi *reader,
                                             FontEngineCachedFace *face)
{
    FontEngineAmigaStrikeView *view = 0;
    FontEngineAmigaBitmapStrikeInfo info;
    FontEngineStatus status;
    if (reader->specialized.amiga.strike.open == 0 || reader->specialized.amiga.strike.close == 0 ||
        reader->specialized.amiga.strike.info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->specialized.amiga.strike.open(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.amiga.strike.info(view, &info);
    reader->specialized.amiga.strike.close(view);
    if (status != FONT_ENGINE_OK || info.glyph_count == 0u || info.pixel_height == 0u ||
        info.first_codepoint > info.last_codepoint ||
        info.last_codepoint - info.first_codepoint + 1u != info.glyph_count || info.palette_count > 256u)
        return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
    initialize_face(face, info.palette_count != 0u ? FONT_ENGINE_FACE_INFO_COLOR : 0u, info.glyph_count,
                    info.pixel_height, info.ascent, info.descent);
    face->source_kind = FONT_ENGINE_SOURCE_AMIGA_STRIKE;
    return copy_byte_name(info.name, info.name_length, face);
}

static FontEngineStatus amiga_anim_info(const unsigned char *bytes, uint32_t byte_count,
                                           const FontEngineReaderAbi *reader,
                                           FontEngineCachedFace *face)
{
    static const unsigned char family[] = "Amiga AnimFont";
    FontEngineAmigaAnimView *view = 0;
    FontEngineAmigaAnimInfo info;
    FontEngineStatus status;
    if (reader->specialized.amiga.animation.open == 0 || reader->specialized.amiga.animation.close == 0 ||
        reader->specialized.amiga.animation.info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->specialized.amiga.animation.open(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->specialized.amiga.animation.info(view, &info);
    reader->specialized.amiga.animation.close(view);
    if (status != FONT_ENGINE_OK || info.frame_count == 0u || info.width == 0u || info.height == 0u ||
        info.depth == 0u || info.depth > 8u)
        return status == FONT_ENGINE_OUT_OF_MEMORY ? status : FONT_ENGINE_INVALID_FONT;
    initialize_face(face, FONT_ENGINE_FACE_INFO_COLOR, info.frame_count, info.height, info.height, 0.0);
    face->source_kind = FONT_ENGINE_SOURCE_AMIGA_ANIM;
    return copy_byte_name(family, (uint32_t)(sizeof(family) - 1u), face);
}

static int has_os2_marker(const unsigned char *bytes, uint32_t byte_count)
{
    uint32_t offset;

    if (byte_count < 26u)
        return 0;
    for (offset = 8u; offset <= 24u && offset + 9u <= byte_count; ++offset) {
        if (memcmp(bytes + offset, "OS/2 FONT", 9u) == 0)
            return 1;
    }
    return 0;
}

FontEngineStatus font_engine_bitmap_source_info(const unsigned char *bytes, uint32_t byte_count,
                                                       const FontEngineReaderAbi *reader,
                                                       FontEngineCachedFace *out_face)
{
    if (bytes == 0 || reader == 0 || out_face == 0 || byte_count < 2u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (byte_count >= 4u &&
        ((byte_count >= 8u && bytes[0] == 0x8cu && bytes[1] == 0x00u && bytes[2] == 0x00u &&
          bytes[3] == 0x03u && bytes[4] == 0x00u && bytes[5] == 0x01u && bytes[6] == 0x00u &&
          bytes[7] == 0x00u) ||
         (bytes[0] == 0x13u && bytes[1] == 0x7au && bytes[2] == 0x29u && bytes[3] == 0x44u) ||
         (byte_count >= 8u && bytes[0] == 0xbcu && bytes[1] == 0x00u && bytes[2] == 0x00u &&
          bytes[3] == 0x00u && bytes[4] == 0x00u && bytes[5] == 0x01u && bytes[6] == 0x00u &&
          bytes[7] == 0x00u)))
        return sun_news_info(bytes, byte_count, reader, out_face);
    if (byte_count >= 9u && memcmp(bytes, "STARTFONT", 9u) == 0)
        return bdf_info(bytes, byte_count, reader, out_face);
    if (bytes[0] == 0x36u && bytes[1] == 0x04u)
        return psf_info(bytes, byte_count, reader, out_face);
    if (byte_count >= 4u && bytes[0] == 0x72u && bytes[1] == 0xb5u && bytes[2] == 0x4au && bytes[3] == 0x86u)
        return psf_info(bytes, byte_count, reader, out_face);
    if (byte_count >= 2u && bytes[0] == 0x01u && bytes[1] == 0x66u)
        return pcf_info(bytes, byte_count, reader, out_face);
    if ((bytes[0] == 0x01u && bytes[1] == 0x1eu) || (bytes[0] == 0x1eu && bytes[1] == 0x01u))
        return vfont_info(bytes, byte_count, reader, out_face);
    if (bytes[0] == 0xe1u)
        return bmf_info(bytes, byte_count, reader, out_face);
    if (byte_count >= 108u &&
        ((bytes[0] == 4u && bytes[1] == 0u && bytes[2] == 0u && bytes[3] == 0u) ||
         (bytes[0] == 0u && bytes[1] == 0u && bytes[2] == 0u && bytes[3] == 4u)) &&
        ((bytes[104] == 4u && bytes[105] == 0u && bytes[106] == 0u && bytes[107] == 0u) ||
         (bytes[104] == 0u && bytes[105] == 0u && bytes[106] == 0u && bytes[107] == 4u)))
        return font_engine_snf_source_info(bytes, byte_count, reader, out_face);
    if (bytes[0] == 0x90u || bytes[0] == 0xb0u)
        return mac_nfnt_info(bytes, byte_count, reader, out_face);
    if (byte_count >= 4u &&
        (memcmp(bytes, "\000\001\000\000", 4u) == 0 || memcmp(bytes, "wOFF", 4u) == 0 ||
         memcmp(bytes, "wOF2", 4u) == 0 || memcmp(bytes, "ttcf", 4u) == 0 || memcmp(bytes, "OTTO", 4u) == 0 ||
         memcmp(bytes, "true", 4u) == 0 || memcmp(bytes, "typ1", 4u) == 0))
        return FONT_ENGINE_UNSUPPORTED;
    if (byte_count >= 2u && bytes[0] == 0u && (bytes[1] == 1u || bytes[1] == 2u || bytes[1] == 3u))
        return windows_fnt_info(bytes, byte_count, reader, out_face);
    if (has_os2_marker(bytes, byte_count))
        return os2_info(bytes, byte_count, reader, out_face);
    if (byte_count >= 4u && bytes[0] == 0u && bytes[1] == 0u && bytes[2] == 0x03u && bytes[3] == 0xf3u)
        return amiga_strike_info(bytes, byte_count, reader, out_face);
    if (byte_count >= 12u && memcmp(bytes, "FORM", 4u) == 0 &&
        (memcmp(bytes + 8u, "ANIM", 4u) == 0 || memcmp(bytes + 8u, "ILBM", 4u) == 0))
        return amiga_anim_info(bytes, byte_count, reader, out_face);
    if (byte_count >= 2u && bytes[0] == 247u && bytes[1] == 89u)
        return pk_info(bytes, byte_count, reader, out_face);
    if (byte_count >= 4u && bytes[0] == 0x76u && bytes[1] == 0x5eu && bytes[2] == 0xdfu && bytes[3] == 0x01u)
        return dwf_info(bytes, byte_count, reader, out_face);
    if (bytes[0] != 0u)
        return fzx_info(bytes, byte_count, reader, out_face);
    return FONT_ENGINE_UNSUPPORTED;
}
