#include "fontengine/reader/SfntLangSys.h"

static uint16_t read_be16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static uint32_t read_be32(const unsigned char *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

FontEngineStatus fe_sfnt_langsys_select(const unsigned char *bytes, uint32_t length, uint32_t script_table,
                                            uint32_t requested_tag, uint32_t *out_langsys)
{
    uint32_t count, index, language_offset = 0u;
    uint16_t default_offset;
    if (bytes == 0 || out_langsys == 0 || script_table > length || length - script_table < 4u)
        return FONT_ENGINE_INVALID_FONT;
    default_offset = read_be16(bytes + script_table);
    count = read_be16(bytes + script_table + 2u);
    if (count > (length - script_table - 4u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    if (requested_tag != 0u) {
        for (index = 0u; index < count; ++index) {
            const unsigned char *record = bytes + script_table + 4u + index * 6u;
            if (read_be32(record) == requested_tag) {
                language_offset = read_be16(record + 4u);
                if (language_offset == 0u)
                    return FONT_ENGINE_INVALID_FONT;
                break;
            }
        }
    }
    if (language_offset == 0u)
        language_offset = default_offset;
    if (language_offset == 0u)
        return FONT_ENGINE_NOT_FOUND;
    if (language_offset > length - script_table || length - script_table - language_offset < 6u)
        return FONT_ENGINE_INVALID_FONT;
    *out_langsys = script_table + language_offset;
    return FONT_ENGINE_OK;
}

static uint16_t langsys_u16(const unsigned char *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t langsys_tag(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static int langsys_has_bytes(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

FontEngineStatus fe_sfnt_langsys_select_script(const unsigned char *bytes, uint32_t length, uint32_t script_list,
                                       uint32_t requested_tag, uint32_t *out_script)
{
    uint32_t count, index, fallback = 0xffffffffu, legacy = 0xffffffffu;
    if (!langsys_has_bytes(length, script_list, 2u))
        return FONT_ENGINE_INVALID_FONT;
    count = langsys_u16(bytes + script_list);
    if (count > (length - script_list - 2u) / 6u)
        return FONT_ENGINE_INVALID_FONT;
    for (index = 0u; index < count; ++index) {
        const unsigned char *record = bytes + script_list + 2u + index * 6u;
        uint32_t tag = langsys_tag(record);
        uint32_t offset = langsys_u16(record + 4u);
        if (tag == requested_tag)
            return langsys_has_bytes(length, script_list + offset, 4u)
                       ? (*out_script = script_list + offset, FONT_ENGINE_OK)
                       : FONT_ENGINE_INVALID_FONT;
        if (tag == 0x44464c54u)
            fallback = offset;
        if (requested_tag == 0x64657632u && tag == 0x64657661u)
            legacy = offset;
        if (requested_tag == 0x626e6732u && tag == 0x62656e67u)
            legacy = offset;
        if (requested_tag == 0x676a7232u && tag == 0x67756a72u)
            legacy = offset;
        if ((requested_tag == 0x67757232u && tag == 0x67757275u) ||
            (requested_tag == 0x6f727932u && tag == 0x6f727961u) ||
            (requested_tag == 0x746d6c32u && tag == 0x74616d6cu) ||
            (requested_tag == 0x74656c32u && tag == 0x74656c75u) ||
            (requested_tag == 0x6b6e6432u && tag == 0x6b6e6461u) ||
            (requested_tag == 0x6d6c6d32u && tag == 0x6d6c796du))
            legacy = offset;
    }
    if (legacy != 0xffffffffu)
        fallback = legacy;
    if (fallback == 0xffffffffu)
        return FONT_ENGINE_NOT_FOUND;
    if (!langsys_has_bytes(length, script_list + fallback, 4u))
        return FONT_ENGINE_INVALID_FONT;
    *out_script = script_list + fallback;
    return FONT_ENGINE_OK;
}

