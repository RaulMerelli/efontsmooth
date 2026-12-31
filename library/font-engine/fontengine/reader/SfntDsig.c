#include "fontengine/reader/SfntDsig.h"

static uint32_t dsig_u16(const unsigned char *p)
{
    return ((uint32_t)p[0] << 8) | p[1];
}

static uint32_t dsig_u32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

int fe_sfnt_dsig_validate(const unsigned char *bytes, uint32_t length)
{
    uint32_t count, records_end, index;
    if (bytes == 0 || length < 8u || dsig_u32(bytes) != 1u || (dsig_u16(bytes + 6u) & 0xfffeu) != 0u)
        return 0;
    count = dsig_u16(bytes + 4u);
    if (count > (length - 8u) / 12u)
        return 0;
    records_end = 8u + count * 12u;
    for (index = 0u; index < count; ++index) {
        const unsigned char *record = bytes + 8u + index * 12u;
        uint32_t block_length = dsig_u32(record + 4u);
        uint32_t offset = dsig_u32(record + 8u);
        if (dsig_u32(record) != 1u || offset < records_end || offset > length ||
            block_length < 8u || block_length > length - offset)
            return 0;
        if (dsig_u16(bytes + offset) != 0u || dsig_u16(bytes + offset + 2u) != 0u ||
            dsig_u32(bytes + offset + 4u) == 0u || dsig_u32(bytes + offset + 4u) != block_length - 8u)
            return 0;
    }
    return 1;
}
