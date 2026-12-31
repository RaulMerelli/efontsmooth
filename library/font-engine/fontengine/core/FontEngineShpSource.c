#include "fontengine/core/FontEngineInternal.h"

#include "fontengine/abi/FontEngineCharsetHost.h"

#include <stdlib.h>
#include <string.h>

static int compare_shp_map(const void *left, const void *right)
{
    const FontEngineShpMapEntry *a = (const FontEngineShpMapEntry *)left;
    const FontEngineShpMapEntry *b = (const FontEngineShpMapEntry *)right;
    if (a->codepoint < b->codepoint)
        return -1;
    if (a->codepoint > b->codepoint)
        return 1;
    return 0;
}

static unsigned int codepage_name(unsigned char *buffer, unsigned int capacity, const char *prefix,
                                  uint32_t code_page)
{
    unsigned char digits[10];
    unsigned int prefix_length, digit_count, index;
    unsigned long value = (unsigned long)code_page;
    if (buffer == 0 || prefix == 0)
        return 0u;
    prefix_length = (unsigned int)strlen(prefix);
    digit_count = 0u;
    do {
        digits[digit_count++] = (unsigned char)('0' + value % 10u);
        value /= 10u;
    } while (value != 0u && digit_count < (unsigned int)sizeof(digits));
    if (prefix_length + digit_count > capacity)
        return 0u;
    memcpy(buffer, prefix, prefix_length);
    for (index = 0u; index < digit_count; ++index)
        buffer[prefix_length + index] = digits[digit_count - index - 1u];
    return prefix_length + digit_count;
}

static FontEngineStatus decode_shp_codepage(void *context, uint32_t code_page,
                                               const unsigned char *bytes, uint32_t byte_count,
                                               uint32_t *out_codepoint)
{
    unsigned char encoding[24];
    static const char *cjk_aliases[4][2] = {
        {"Shift_JIS", "SJIS"}, {"GBK", 0}, {"EUC-KR", 0}, {"Big5", 0}};
    const char *aliases[5];
    unsigned short *decoded = 0;
    unsigned int decoded_length = 0u;
    unsigned int encoding_length, candidate_count, index;
    uint32_t alias_index;
    int result;
    uint32_t codepoint;
    (void)context;
    if (code_page == 0u || bytes == 0 || byte_count == 0u || byte_count > 2u || out_codepoint == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    aliases[0] = "Windows-";
    aliases[1] = "CP";
    aliases[2] = "IBM ";
    candidate_count = 3u;
    if (code_page == 932u || code_page == 936u || code_page == 949u || code_page == 950u) {
        alias_index = code_page == 932u ? 0u : code_page == 936u ? 1u : code_page == 949u ? 2u : 3u;
        aliases[candidate_count++] = cjk_aliases[alias_index][0];
        if (cjk_aliases[alias_index][1] != 0)
            aliases[candidate_count++] = cjk_aliases[alias_index][1];
    }
    result = -1;
    for (index = 0u; index < candidate_count; ++index) {
        if (index < 3u)
            encoding_length = codepage_name(encoding, (unsigned int)sizeof(encoding), aliases[index],
                                           code_page);
        else {
            encoding_length = (unsigned int)strlen(aliases[index]);
            if (encoding_length > sizeof(encoding))
                return FONT_ENGINE_UNSUPPORTED;
            memcpy(encoding, aliases[index], encoding_length);
        }
        if (encoding_length == 0u)
            return FONT_ENGINE_UNSUPPORTED;
        result = fe_pal_decode_host_charset(bytes, byte_count, encoding, encoding_length,
                                             code_page, 1, &decoded, &decoded_length);
        if (result >= 0)
            break;
    }
    if (result < 0)
        return FONT_ENGINE_UNSUPPORTED;
    if (result == 0)
        return FONT_ENGINE_INVALID_FONT;
    if (decoded_length == 1u)
        codepoint = decoded[0];
    else if (decoded_length == 2u && decoded[0] >= 0xd800u && decoded[0] <= 0xdbffu &&
             decoded[1] >= 0xdc00u && decoded[1] <= 0xdfffu)
        codepoint = 0x10000u + (((uint32_t)decoded[0] - 0xd800u) << 10) +
                    ((uint32_t)decoded[1] - 0xdc00u);
    else {
        free(decoded);
        return FONT_ENGINE_INVALID_FONT;
    }
    free(decoded);
    *out_codepoint = codepoint;
    return FONT_ENGINE_OK;
}

static int copy_shp_name(const unsigned char *source, uint32_t source_length, uint16_t *destination,
                         uint16_t *out_length)
{
    uint32_t index;
    if (source == 0 || source_length == 0u || source_length > FONT_ENGINE_READER_NAME_CAPACITY)
        return 0;
    for (index = 0u; index < source_length; ++index) {
        if (source[index] < 0x20u || source[index] > 0x7eu)
            return 0;
        destination[index] = source[index];
    }
    *out_length = (uint16_t)source_length;
    return 1;
}

static int is_shp_candidate(const unsigned char *bytes, uint32_t byte_count)
{
    static const char shx_prefix[] = "AutoCAD-86 ";
    if (bytes == 0 || byte_count == 0u)
        return 0;
    return bytes[0] == '*' ||
           (byte_count >= sizeof(shx_prefix) - 1u &&
            memcmp(bytes, shx_prefix, sizeof(shx_prefix) - 1u) == 0);
}

FontEngineStatus font_engine_shp_source_faces(const unsigned char *bytes, uint32_t byte_count,
                                                     const FontEngineReaderAbi *reader,
                                                     uint32_t *out_count,
                                                     FontEngineCachedFace **out_faces)
{
    static const uint16_t regular[] = {'R', 'e', 'g', 'u', 'l', 'a', 'r'};
    FontEngineShpView *view = 0;
    FontEngineShpInfo info;
    FontEngineCachedFace *face;
    FontEngineStatus status;
    uint32_t units_per_em;
    if (out_count == 0 || out_faces == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_count = 0u;
    *out_faces = 0;
    if (!is_shp_candidate(bytes, byte_count))
        return FONT_ENGINE_UNSUPPORTED;
    if (reader == 0 || reader->shp.open == 0 || reader->shp.close == 0 || reader->shp.info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->shp.open(bytes, byte_count, &view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->shp.info(view, &info);
    reader->shp.close(view);
    if (status != FONT_ENGINE_OK)
        return status;
    if (info.above > 0xffffffffu - info.below)
        return FONT_ENGINE_INVALID_FONT;
    units_per_em = info.above + info.below;
    if (info.glyph_count == 0u || units_per_em == 0u || info.name_length == 0u ||
        info.name_length > sizeof(info.name))
        return FONT_ENGINE_INVALID_FONT;
    face = (FontEngineCachedFace *)calloc(1u, sizeof(*face));
    if (face == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    if (!copy_shp_name(info.name, info.name_length, face->family, &face->family_length)) {
        free(face);
        return FONT_ENGINE_UNSUPPORTED;
    }
    memcpy(face->style, regular, sizeof(regular));
    face->style_length = (uint16_t)(sizeof(regular) / sizeof(regular[0]));
    memcpy(face->full_name, face->family, face->family_length * sizeof(uint16_t));
    face->full_name_length = face->family_length;
    memcpy(face->postscript_name, face->family, face->family_length * sizeof(uint16_t));
    face->postscript_name_length = face->family_length;
    face->source_kind = FONT_ENGINE_SOURCE_SHP;
    face->info.struct_size = (uint32_t)sizeof(face->info);
    face->info.version = FONT_ENGINE_ABI_VERSION;
    face->info.flags = FONT_ENGINE_FACE_INFO_OUTLINE;
    if ((info.flags & FONT_ENGINE_SHP_FLAG_UNICODE) != 0u && info.encoding != 2u)
        face->info.flags |= FONT_ENGINE_FACE_INFO_UNICODE;
    face->info.weight = 400u;
    face->info.width = 1.0;
    face->info.style = FONT_ENGINE_STYLE_NORMAL;
    face->info.units_per_em = (double)units_per_em;
    face->info.glyph_count = info.glyph_count;
    face->info.ascent = (double)info.above;
    face->info.descent = -(double)info.below;
    *out_count = 1u;
    *out_faces = face;
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_shp_open_resolved_font(FontEngineFont *font,
                                                           const FontEngineReaderAbi *reader)
{
    FontEngineStatus status;
    if (font == 0 || reader == 0 || reader->shp.open == 0 || reader->shp.info == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->shp.open(font->source_bytes, font->source_byte_count, &font->shp_view);
    if (status != FONT_ENGINE_OK)
        return status;
    memset(&font->shp_info, 0, sizeof(font->shp_info));
    font->shp_info.struct_size = (uint32_t)sizeof(font->shp_info);
    font->shp_info.version = FONT_ENGINE_READER_ABI_VERSION;
    status = reader->shp.info(font->shp_view, &font->shp_info);
    if (status != FONT_ENGINE_OK) {
        reader->shp.close(font->shp_view);
        font->shp_view = 0;
    }
    return status;
}

static FontEngineStatus glyph_advance(const FontEngineReaderAbi *reader,
                                         const FontEngineFont *font, uint32_t glyph_index,
                                         double *out_advance)
{
    uint32_t required = 0u;
    FontEngineStatus status;
    if (reader->shp.glyph_vector == 0 || out_advance == 0)
        return FONT_ENGINE_UNSUPPORTED;
    status = reader->shp.glyph_vector(font->shp_view, glyph_index, 0, 0u, &required, out_advance);
    if (status == FONT_ENGINE_BUFFER_TOO_SMALL && required != 0u)
        return FONT_ENGINE_OK;
    return status;
}

FontEngineStatus font_engine_shp_prepare_map(FontEngineFont *font,
                                                    const FontEngineReaderAbi *reader)
{
    FontEngineShpUnicodeMapping *unicode_items = 0;
    FontEngineShpGlyphInfo glyph;
    FontEngineStatus status;
    uint32_t index, count, glyph_index;
    uint32_t symbol_indices[3] = {0xffffffffu, 0xffffffffu, 0xffffffffu};
    int packed_unicode;
    if (font == 0 || font->shp_view == 0 || reader == 0 || reader->shp.glyph == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    font->shp_notdef_index = 0u;
    font->shp_notdef_advance = 0.0;
    /* UNIFONT encoding 2 contains shape numbers, not character codes. */
    if ((font->shp_info.flags & FONT_ENGINE_SHP_FLAG_UNICODE) != 0u &&
        font->shp_info.encoding == 2u)
        return FONT_ENGINE_OK;
    packed_unicode = (font->shp_info.flags & FONT_ENGINE_SHP_FLAG_BIGFONT) != 0u
        ? font->code_page != 0u
        : (font->shp_info.flags & FONT_ENGINE_SHP_FLAG_UNICODE) != 0u &&
          font->shp_info.encoding == 1u;
    if (packed_unicode && font->code_page == 0u)
        return FONT_ENGINE_OK;
    count = font->shp_info.glyph_count;
    if (count == 0u || count > 65536u || count > (uint32_t)(((size_t)-1) / sizeof(*font->shp_map)))
        return FONT_ENGINE_INVALID_FONT;
    font->shp_map = (FontEngineShpMapEntry *)calloc(count, sizeof(*font->shp_map));
    if (font->shp_map == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    if (packed_unicode) {
        if (reader->shp.map_packed_unicode == 0)
            return FONT_ENGINE_UNSUPPORTED;
        unicode_items = (FontEngineShpUnicodeMapping *)malloc((size_t)count * sizeof(*unicode_items));
        if (unicode_items == 0)
            return FONT_ENGINE_OUT_OF_MEMORY;
        status = reader->shp.map_packed_unicode(font->shp_view, font->code_page,
                                               decode_shp_codepage, 0, unicode_items, count, &count);
        if (status != FONT_ENGINE_OK) {
            free(unicode_items);
            return status;
        }
        if (count > font->shp_info.glyph_count) {
            free(unicode_items);
            return FONT_ENGINE_INVALID_FONT;
        }
    }
    status = glyph_advance(reader, font, 0u, &font->shp_notdef_advance);
    if (status != FONT_ENGINE_OK) {
        free(unicode_items);
        return status;
    }
    for (index = 0u; index < (packed_unicode ? count : font->shp_info.glyph_count); ++index) {
        uint32_t codepoint;
        if (packed_unicode) {
            codepoint = unicode_items[index].codepoint;
            glyph_index = unicode_items[index].glyph_index;
        } else {
            memset(&glyph, 0, sizeof(glyph));
            glyph.struct_size = (uint32_t)sizeof(glyph);
            glyph.version = FONT_ENGINE_READER_ABI_VERSION;
            status = reader->shp.glyph(font->shp_view, index, &glyph);
            if (status != FONT_ENGINE_OK) {
                free(unicode_items);
                return status;
            }
            codepoint = glyph.code;
            glyph_index = index;
            /* Legacy SHP/SHX reserves these shape numbers for dimension symbols. */
            if ((font->shp_info.flags & (FONT_ENGINE_SHP_FLAG_UNICODE | FONT_ENGINE_SHP_FLAG_BIGFONT)) == 0u &&
                glyph.code >= 256u && glyph.code <= 258u) {
                static const uint32_t symbols[3] = {0x00b0u, 0x00b1u, 0x2205u};
                uint32_t symbol = glyph.code - 256u;
                symbol_indices[symbol] = index;
                codepoint = symbols[symbol];
            }
        }
        if (glyph_index >= font->shp_info.glyph_count || codepoint > 0x10ffffu ||
            (codepoint >= 0xd800u && codepoint <= 0xdfffu)) {
            free(unicode_items);
            return FONT_ENGINE_INVALID_FONT;
        }
        font->shp_map[font->shp_map_count].codepoint = codepoint;
        font->shp_map[font->shp_map_count].glyph_index = glyph_index;
        ++font->shp_map_count;
    }
    free(unicode_items);
    qsort(font->shp_map, font->shp_map_count, sizeof(*font->shp_map), compare_shp_map);
    {
        uint32_t written = 0u;
        for (index = 0u; index < font->shp_map_count; ++index) {
            FontEngineShpMapEntry entry = font->shp_map[index];
            if (written != 0u && font->shp_map[written - 1u].codepoint == entry.codepoint) {
                uint32_t symbol;
                for (symbol = 0u; symbol < 3u; ++symbol)
                    if (symbol_indices[symbol] == entry.glyph_index ||
                        symbol_indices[symbol] == font->shp_map[written - 1u].glyph_index)
                        break;
                if (symbol == 3u)
                    return FONT_ENGINE_INVALID_FONT;
                if (symbol_indices[symbol] == entry.glyph_index)
                    font->shp_map[written - 1u] = entry;
            } else {
                font->shp_map[written++] = entry;
            }
        }
        font->shp_map_count = written;
    }
    return FONT_ENGINE_OK;
}
