#include "fontengine/reader/SfntFontInfo.h"
#include "fontengine/reader/SfntMacCjk.h"

#define TAG(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))
#define FE_SFNT_CMAP_RECORD_LIMIT 256u

static uint16_t be16(const unsigned char *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

int fe_sfnt_cmap_select(const SfntDirectory *directory, const SfntTable *cmap,
                         SfntFontInfo *out_info)
{
    const unsigned char *bytes;
    const SfntTable *cff;
    SfntFontInfo parsed = {0};
    uint32_t cmap_count, index;
    int cmap_score = -1;
    if (directory == 0 || directory->bytes == 0 || cmap == 0 || out_info == 0 ||
        cmap->offset > directory->byte_count || cmap->length > directory->byte_count - cmap->offset)
        return 0;
    bytes = directory->bytes;
    cff = fe_sfnt_directory_find(directory, TAG('C', 'F', 'F', ' '));
    if (cmap->length < 4u)
        return 0;
    cmap_count = be16(bytes + cmap->offset + 2u);
    if (cmap_count == 0u || cmap_count > FE_SFNT_CMAP_RECORD_LIMIT || cmap_count > (cmap->length - 4u) / 8u)
        return 0;
    for (index = 0u; index < cmap_count; ++index) {
        const unsigned char *record = bytes + cmap->offset + 4u + index * 8u;
        const uint16_t platform = be16(record);
        const uint16_t encoding = be16(record + 2u);
        const uint32_t sub_offset = be32(record + 4u);
        uint16_t format;
        int score;
        if ((platform > 4u) ||
            (platform == 2u && encoding > 2u) ||
            (platform == 4u && (encoding > 255u || cff == 0 || directory->scaler != 0x4f54544fu)) ||
            (platform == 1u && !fe_sfnt_mac_cjk_encoding(encoding) &&
             encoding != 0u && encoding != 4u && encoding != 5u &&
             encoding != 6u && encoding != 7u && encoding != 9u && encoding != 10u &&
             encoding != 11u && encoding != 21u) ||
            (platform == 3u && encoding > 6u && encoding != 10u) ||
            sub_offset > cmap->length || cmap->length - sub_offset < 2u ||
            !fe_sfnt_cmap_validate(directory, cmap->offset + sub_offset, cmap->length - sub_offset, &format))
            continue;
        if (platform == 4u && format != 0u && format != 6u)
            continue;
        if (format == 0u && platform == 3u && encoding != 0u)
            continue;
        if (format == 14u) {
            if (platform == 0u && encoding == 5u && parsed.cmap_variation_length == 0u) {
                parsed.cmap_variation_offset = cmap->offset + sub_offset;
                parsed.cmap_variation_length = be32(bytes + cmap->offset + sub_offset + 2u);
            }
            continue;
        }
        score = ((format == 8u || format == 10u || format == 12u || format == 13u) ? 4
                 : format == 4u                                                    ? 2
                 : format == 0u                                                    ? 1
                                                                                   : 0) +
                (platform == 0u ? 2 : 0) + (encoding == 10u ? 1 : 0);
        /* A Unicode subtable takes precedence over a Windows symbol subtable. */
        if (platform == 2u)
            score = encoding == 1u ? 17 : 8;
        else if (platform == 4u)
            score = 9;
        else {
            if (platform != 1u)
                score += 10;
            if (platform != 1u && (platform != 3u || encoding != 0u))
                score += 10;
        }
        if (platform == 3u && encoding >= 2u && encoding <= 6u)
            score -= 5;
        if (score > cmap_score) {
            cmap_score = score;
            parsed.cmap_format = format;
            if (platform == 3u && encoding >= 2u && encoding <= 6u) {
                static const uint16_t codepages[] = {932u, 936u, 950u, 949u, 1361u};
                parsed.cmap_windows_codepage = codepages[encoding - 2u];
            } else
                parsed.cmap_windows_codepage = 0u;
            parsed.cmap_iso = (unsigned char)(platform == 2u ? encoding + 1u : 0u);
            parsed.cmap_custom = (unsigned char)(platform == 4u);
            parsed.cmap_symbol = (unsigned char)(platform == 3u && encoding == 0u);
            parsed.cmap_mac = (unsigned char)(platform == 1u);
            parsed.cmap_mac_encoding = (unsigned char)(platform == 1u ? encoding : 0u);
            parsed.cmap_offset = cmap->offset + sub_offset;
            parsed.cmap_length = (format == 8u || format == 10u || format == 12u || format == 13u)
                ? be32(bytes + cmap->offset + sub_offset + 4u)
                : be16(bytes + cmap->offset + sub_offset + 2u);
        }
    }
    if (cmap_score < 0)
        return 0;
    out_info->cmap_format = parsed.cmap_format;
    out_info->cmap_windows_codepage = parsed.cmap_windows_codepage;
    out_info->cmap_iso = parsed.cmap_iso;
    out_info->cmap_custom = parsed.cmap_custom;
    out_info->cmap_symbol = parsed.cmap_symbol;
    out_info->cmap_mac = parsed.cmap_mac;
    out_info->cmap_mac_encoding = parsed.cmap_mac_encoding;
    out_info->cmap_offset = parsed.cmap_offset;
    out_info->cmap_length = parsed.cmap_length;
    out_info->cmap_variation_offset = parsed.cmap_variation_offset;
    out_info->cmap_variation_length = parsed.cmap_variation_length;
    return 1;
}
