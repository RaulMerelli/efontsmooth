#include "fontengine/reader/SfntFontInfo.h"
#include "fontengine/reader/SfntCompositeMetrics.h"
#include "fontengine/reader/SfntLegacyCodepage.h"
#include "fontengine/reader/SfntMacCjk.h"
#include "fontengine/core/FontEnginePfmCodepage.h"

#include <string.h>

#define TAG(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))
#define FE_SFNT_NAME_RECORD_LIMIT 4096u

static uint16_t be16(const unsigned char *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static int16_t bes16(const unsigned char *p)
{
    return (int16_t)be16(p);
}

static uint32_t be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static int has_range(uint32_t table_length, uint32_t offset, uint32_t length)
{
    return offset <= table_length && length <= table_length - offset;
}

static int is_name_space(uint16_t value)
{
    return (value >= 0x0009u && value <= 0x000du) || (value >= 0x001cu && value <= 0x0020u) ||
           value == 0x0085u || value == 0x00a0u || value == 0x1680u ||
           (value >= 0x2000u && value <= 0x200au) || value == 0x2028u || value == 0x2029u ||
           value == 0x202fu || value == 0x205fu || value == 0x3000u;
}

static uint32_t decode_name(const unsigned char *bytes, uint32_t length, uint16_t platform,
                            uint16_t encoding, uint16_t name_id, uint16_t *out)
{
    uint32_t index, count;
    if (platform == 1u && fe_sfnt_mac_cjk_encoding(encoding)) {
        uint32_t position = 0u;
        count = 0u;
        while (position < length && count < FE_SFNT_NAME_CAPACITY) {
            uint32_t code = bytes[position++];
            uint32_t units;
            if (code < 0x20u || code == 0x7fu) {
                out[count++] = (uint16_t)code;
                continue;
            }
            units = fe_sfnt_mac_cjk_decode(encoding, code, out + count, FE_SFNT_NAME_CAPACITY - count);
            if (units == 0u && position < length) {
                code = (code << 8) | bytes[position++];
                units = fe_sfnt_mac_cjk_decode(encoding, code, out + count, FE_SFNT_NAME_CAPACITY - count);
            }
            if (units == 0u)
                return 0u;
            count += units;
        }
        return count;
    }
    if (platform == 3u && encoding >= 3u && encoding <= 5u) {
        static const uint16_t codepages[] = {936u, 950u, 949u};
        const uint32_t codepage = codepages[encoding - 3u];
        uint32_t position = 0u;
        count = 0u;
        /* Some older Big5 fonts store the subfamily in UTF-16BE. */
        if (encoding == 4u && name_id == 2u && (length & 1u) == 0u &&
            length >= 2u && bytes[0] == 0u) {
            count = length / 2u;
            if (count > FE_SFNT_NAME_CAPACITY)
                count = FE_SFNT_NAME_CAPACITY;
            for (index = 0u; index < count; ++index)
                out[index] = be16(bytes + index * 2u);
            return count;
        }
        while (position < length && count < FE_SFNT_NAME_CAPACITY) {
            uint32_t value = fe_sfnt_legacy_decode(codepage, bytes[position++]);
            if (value == 0xffffffffu) {
                if (position == length)
                    return 0u;
                value = fe_sfnt_legacy_decode(codepage, ((uint32_t)bytes[position - 1u] << 8) | bytes[position]);
                ++position;
            }
            if (value > 0xffffu)
                return 0u;
            out[count++] = (uint16_t)value;
        }
        return count;
    }
    if (platform == 0u || platform == 3u) {
        if ((length & 1u) != 0u)
            return 0u;
        count = length / 2u;
        if (count > FE_SFNT_NAME_CAPACITY)
            count = FE_SFNT_NAME_CAPACITY;
        for (index = 0u; index < count; ++index)
            out[index] = be16(bytes + index * 2u);
        return count;
    }
    if (platform != 1u || (encoding != 0u && encoding != 4u && encoding != 5u &&
        encoding != 6u && encoding != 7u && encoding != 9u && encoding != 10u &&
        encoding != 11u && encoding != 21u))
        return 0u;
    count = length > FE_SFNT_NAME_CAPACITY ? FE_SFNT_NAME_CAPACITY : length;
    for (index = 0u; index < count; ++index) {
        uint32_t value = encoding == 0u ? font_engine_pfm_codepage(77u, bytes[index])
                                       : font_engine_mac_script_codepoint(encoding, bytes[index]);
        if (value > 0xffffu)
            return 0u;
        out[index] = (uint16_t)value;
    }
    return count;
}

static int parse_names(const SfntDirectory *directory, const SfntTable *table, SfntFontInfo *info)
{
    const unsigned char *bytes = directory->bytes + table->offset;
    const uint32_t length = table->length;
    uint32_t count;
    uint32_t strings;
    uint32_t index;
    int family_preferred = 0;
    int style_preferred = 0;
    int family_fallback = 0;
    int style_fallback = 0;
    int full_seen = 0;
    int postscript_seen = 0;

    if (length < 6u)
        return 0;
    count = be16(bytes + 2u);
    strings = be16(bytes + 4u);
    if (count > FE_SFNT_NAME_RECORD_LIMIT || count > (length - 6u) / 12u || strings > length)
        return 0;
    for (index = 0u; index < count; ++index) {
        const unsigned char *record = bytes + 6u + index * 12u;
        const uint16_t platform = be16(record);
        const uint16_t encoding = be16(record + 2u);
        const uint16_t name_id = be16(record + 6u);
        const uint16_t byte_length = be16(record + 8u);
        const uint16_t relative_offset = be16(record + 10u);
        const uint32_t target_offset = strings + relative_offset;
        uint16_t *target = 0;
        uint16_t *target_length = 0;
        uint32_t units;
        uint16_t decoded[FE_SFNT_NAME_CAPACITY];
        int preferred = 0;
        int *preferred_seen = 0;
        int *fallback_seen = 0;

        if (!has_range(length, target_offset, byte_length))
            return 0;
        if ((name_id != 1u && name_id != 2u && name_id != 4u && name_id != 6u && name_id != 16u &&
             name_id != 17u) ||
            ((platform == 0u || (platform == 3u && (encoding < 3u || encoding > 5u))) &&
             (byte_length & 1u) != 0u))
            continue;
        if (name_id == 4u || name_id == 6u) {
            int *seen = name_id == 4u ? &full_seen : &postscript_seen;
            if (*seen != 0)
                continue;
            target = name_id == 4u ? info->full_name : info->postscript_name;
            target_length = name_id == 4u ? &info->full_name_length : &info->postscript_name_length;
        } else {
            preferred = name_id == 16u || name_id == 17u;
            if (preferred && name_id == 16u) {
                target = info->family;
                target_length = &info->family_length;
                preferred_seen = &family_preferred;
                fallback_seen = &family_fallback;
            } else if (preferred) {
                target = info->style;
                target_length = &info->style_length;
                preferred_seen = &style_preferred;
                fallback_seen = &style_fallback;
            } else if (name_id == 1u) {
                target = info->family;
                target_length = &info->family_length;
                preferred_seen = &family_preferred;
                fallback_seen = &family_fallback;
            } else {
                target = info->style;
                target_length = &info->style_length;
                preferred_seen = &style_preferred;
                fallback_seen = &style_fallback;
            }
            if (!preferred && (*preferred_seen != 0 || *fallback_seen != 0))
                continue;
        }
        units = decode_name(bytes + target_offset, byte_length, platform, encoding, name_id, decoded);
        while (units > 0u && is_name_space(decoded[units - 1u]))
            --units;
        while (units > 0u && is_name_space(decoded[0])) {
            memmove(decoded, decoded + 1, (units - 1u) * sizeof(uint16_t));
            --units;
        }
        /* A mislabeled Macintosh record can decode to a leading NUL.
           Keep looking for a usable name in the other platform records. */
        if (units == 0u || decoded[0] == 0u)
            continue;
        memcpy(target, decoded, (size_t)units * sizeof(*target));
        *target_length = (uint16_t)units;
        if (name_id == 4u)
            full_seen = 1;
        else if (name_id == 6u)
            postscript_seen = 1;
        else if (preferred)
            *preferred_seen = 1;
        else
            *fallback_seen = 1;
    }
    return 1;
}

int fe_sfnt_catalog_info(const SfntDirectory *directory, const SfntDirectory *layout,
                         int measure_advances, SfntFontInfo *out_info)
{
    const SfntTable *head;
    const SfntTable *maxp;
    const SfntTable *hhea;
    const SfntTable *hmtx;
    const SfntTable *name;
    const SfntTable *cmap;
    const SfntTable *os2;
    const SfntTable *post;
    const SfntTable *glyf;
    const SfntTable *loca;
    const SfntTable *cff;
    const SfntTable *cff2;
    const SfntTable *fvar;
    const SfntTable *colr;
    const SfntTable *cpal;
    const SfntTable *svg;
    const SfntTable *cbdt;
    const SfntTable *cblc;
    const SfntTable *sbix;
    const SfntTable *ebdt;
    const SfntTable *eblc;
    const SfntTable *bloc;
    const SfntTable *bdat;
    SfntFontInfo parsed;
    const unsigned char *bytes;

    if (directory == 0 || layout == 0 || out_info == 0 || directory->bytes == 0)
        return 0;
    head = fe_sfnt_directory_find(directory, TAG('h', 'e', 'a', 'd'));
    maxp = fe_sfnt_directory_find(directory, TAG('m', 'a', 'x', 'p'));
    hhea = fe_sfnt_directory_find(directory, TAG('h', 'h', 'e', 'a'));
    hmtx = fe_sfnt_directory_find(measure_advances ? directory : layout, TAG('h', 'm', 't', 'x'));
    name = fe_sfnt_directory_find(directory, TAG('n', 'a', 'm', 'e'));
    cmap = fe_sfnt_directory_find(directory, TAG('c', 'm', 'a', 'p'));
    os2 = fe_sfnt_directory_find(directory, TAG('O', 'S', '/', '2'));
    post = fe_sfnt_directory_find(directory, TAG('p', 'o', 's', 't'));
    glyf = fe_sfnt_directory_find(layout, TAG('g', 'l', 'y', 'f'));
    loca = fe_sfnt_directory_find(layout, TAG('l', 'o', 'c', 'a'));
    cff = fe_sfnt_directory_find(layout, TAG('C', 'F', 'F', ' '));
    cff2 = fe_sfnt_directory_find(layout, TAG('C', 'F', 'F', '2'));
    fvar = fe_sfnt_directory_find(layout, TAG('f', 'v', 'a', 'r'));
    colr = fe_sfnt_directory_find(layout, TAG('C', 'O', 'L', 'R'));
    cpal = fe_sfnt_directory_find(layout, TAG('C', 'P', 'A', 'L'));
    svg = fe_sfnt_directory_find(layout, TAG('S', 'V', 'G', ' '));
    cbdt = fe_sfnt_directory_find(layout, TAG('C', 'B', 'D', 'T'));
    cblc = fe_sfnt_directory_find(layout, TAG('C', 'B', 'L', 'C'));
    sbix = fe_sfnt_directory_find(layout, TAG('s', 'b', 'i', 'x'));
    ebdt = fe_sfnt_directory_find(layout, TAG('E', 'B', 'D', 'T'));
    eblc = fe_sfnt_directory_find(layout, TAG('E', 'B', 'L', 'C'));
    bloc = fe_sfnt_directory_find(layout, TAG('b', 'l', 'o', 'c'));
    bdat = fe_sfnt_directory_find(layout, TAG('b', 'd', 'a', 't'));
    if (head == 0 || maxp == 0 || hhea == 0 || hmtx == 0 || name == 0 || cmap == 0 || head->length < 54u ||
        maxp->length < 6u || hhea->length < 36u || name->length < 6u || cmap->length < 4u)
        return 0;

    memset(&parsed, 0, sizeof(parsed));
    bytes = directory->bytes;
    parsed.units_per_em = be16(bytes + head->offset + 18u);
    parsed.glyph_count = be16(bytes + maxp->offset + 4u);
    parsed.ascent = bes16(bytes + hhea->offset + 4u);
    parsed.descent = bes16(bytes + hhea->offset + 6u);
    parsed.line_gap = bes16(bytes + hhea->offset + 8u);
    parsed.mac_style = be16(bytes + head->offset + 44u);
    parsed.weight_class = (parsed.mac_style & 1u) != 0u ? 700u : 400u;
    parsed.width_class = 5u;
    parsed.horizontal_metric_count = be16(bytes + hhea->offset + 34u);
    parsed.hmtx_offset = hmtx->offset;
    parsed.hmtx_length = hmtx->length;
    if ((glyf == 0) != (loca == 0))
        return 0;
    if (glyf != 0) {
        parsed.glyf_offset = glyf->offset;
        parsed.glyf_length = glyf->length;
        parsed.loca_offset = loca->offset;
        parsed.loca_length = loca->length;
        parsed.loca_format = be16(bytes + head->offset + 50u);
        parsed.has_glyf = 1u;
    }
    if (be32(bytes + head->offset + 12u) != 0x5f0f3cf5u || parsed.units_per_em < 16u ||
        parsed.units_per_em > 16384u || parsed.glyph_count == 0u || parsed.horizontal_metric_count == 0u ||
        parsed.horizontal_metric_count > parsed.glyph_count ||
        hmtx->length < (uint32_t)parsed.horizontal_metric_count * 4u +
                           (uint32_t)(parsed.glyph_count - parsed.horizontal_metric_count) * 2u)
        return 0;

    if (measure_advances) {
        uint32_t metric;
        uint32_t advance_sum = 0u;
        for (metric = 0u; metric < parsed.horizontal_metric_count; ++metric) {
            const uint16_t advance = be16(bytes + hmtx->offset + metric * 4u);
            advance_sum += advance;
            if (advance > parsed.maximum_advance)
                parsed.maximum_advance = advance;
        }
        parsed.average_advance = (uint16_t)(advance_sum / parsed.horizontal_metric_count);
    } else {
        /* Catalog consumers use hhea and OS/2 for font-wide widths. Validate
           the size of hmtx above without reading each individual advance. */
        parsed.maximum_advance = be16(bytes + hhea->offset + 10u);
    }
    if (os2 != 0 && os2->length >= 30u) {
        const uint16_t version = be16(bytes + os2->offset);
        const int16_t average = bes16(bytes + os2->offset + 2u);
        const uint16_t weight = be16(bytes + os2->offset + 4u);
        const uint16_t width = be16(bytes + os2->offset + 6u);
        if (weight >= 1u && weight <= 1000u)
            parsed.weight_class = weight;
        if (width >= 1u && width <= 9u)
            parsed.width_class = width;
        parsed.strike_thickness = be16(bytes + os2->offset + 26u);
        parsed.strike_position = bes16(bytes + os2->offset + 28u);
        if (os2->length >= 64u)
            parsed.selection_flags = be16(bytes + os2->offset + 62u);
        if (os2->length >= 74u) {
            parsed.typographic_ascent = bes16(bytes + os2->offset + 68u);
            parsed.typographic_descent = bes16(bytes + os2->offset + 70u);
            parsed.typographic_line_gap = bes16(bytes + os2->offset + 72u);
            parsed.has_typographic_metrics = 1u;
        }
        if (os2->length >= 78u) {
            parsed.windows_ascent = be16(bytes + os2->offset + 74u);
            parsed.windows_descent = be16(bytes + os2->offset + 76u);
            parsed.has_windows_metrics = 1u;
        }
        if (average > 0)
            parsed.average_advance = (uint16_t)average;
        if (version >= 2u && os2->length >= 90u) {
            const int16_t x_height = bes16(bytes + os2->offset + 86u);
            const int16_t cap_height = bes16(bytes + os2->offset + 88u);
            if (x_height > 0)
                parsed.x_height = (uint16_t)x_height;
            if (cap_height > 0)
                parsed.cap_height = (uint16_t)cap_height;
        }
    }
    if (post != 0 && post->length >= 12u) {
        parsed.underline_position = bes16(bytes + post->offset + 8u);
        parsed.underline_thickness = be16(bytes + post->offset + 10u);
    }

    if (!fe_sfnt_cmap_select(directory, cmap, &parsed) || !parse_names(directory, name, &parsed))
        return 0;
    parsed.flags = parsed.cmap_symbol ? 0u : FE_SFNT_INFO_UNICODE;
    if (directory->scaler == 0x00010000u && glyf != 0 && loca != 0) {
        const int16_t location_format = bes16(bytes + head->offset + 50u);
        const uint32_t location_bytes = ((uint32_t)parsed.glyph_count + 1u) * (location_format == 0   ? 2u
                                                                               : location_format == 1 ? 4u
                                                                                                      : 0u);
        if ((location_format == 0 || location_format == 1) && location_bytes != 0u &&
            loca->length >= location_bytes && glyf->length != 0u)
            parsed.flags |= FE_SFNT_INFO_OUTLINE;
    }
    if (directory->scaler == 0x4f54544fu && (cff != 0 || cff2 != 0))
        parsed.flags |= FE_SFNT_INFO_OUTLINE;
    if (fvar != 0)
        parsed.flags |= FE_SFNT_INFO_VARIABLE;
    if ((colr != 0 && cpal != 0) || (cbdt != 0 && cblc != 0) || sbix != 0 || svg != 0)
        parsed.flags |= FE_SFNT_INFO_COLOR;
    if ((ebdt != 0 && eblc != 0) || (cbdt != 0 && cblc != 0) || sbix != 0 || (bloc != 0 && bdat != 0))
        parsed.flags |= FE_SFNT_INFO_BITMAP;
    if ((parsed.flags & (FE_SFNT_INFO_OUTLINE | FE_SFNT_INFO_BITMAP)) == 0u)
        parsed.flags |= FE_SFNT_INFO_METADATA_ONLY;
    *out_info = parsed;
    return 1;
}

int fe_sfnt_font_info_parse(const SfntDirectory *directory, SfntFontInfo *out_info)
{
    return fe_sfnt_catalog_info(directory, directory, 1, out_info);
}

int fe_sfnt_advance_for_glyph(const SfntDirectory *directory, const SfntFontInfo *info, uint32_t glyph,
                               uint16_t *out_advance)
{
    return fe_sfnt_composite_advance(directory, info, glyph, out_advance);
}
