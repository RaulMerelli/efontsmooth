#include "fontengine/reader/SfntLegacyCodepage.h"

static const SfntLegacyCodepage *codepage_table(uint32_t codepage)
{
    switch (codepage) {
    case 932u: return &fe_sfnt_cp932;
    case 936u: return &fe_sfnt_cp936;
    case 949u: return &fe_sfnt_cp949;
    case 950u: return &fe_sfnt_cp950;
    case 1361u: return &fe_sfnt_cp1361;
    default: return 0;
    }
}

static uint32_t lookup(const uint32_t *table, uint32_t count, uint32_t key)
{
    uint32_t low = 0u, high = count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        uint32_t entry = table[middle];
        if (key < (entry >> 16))
            high = middle;
        else if (key > (entry >> 16))
            low = middle + 1u;
        else
            return entry & 0xffffu;
    }
    return 0xffffffffu;
}

uint32_t fe_sfnt_legacy_decode(uint32_t codepage, uint32_t code)
{
    const SfntLegacyCodepage *table = codepage_table(codepage);
    return table == 0 || code > 0xffffu ? 0xffffffffu : lookup(table->decode, table->decode_count, code);
}

uint32_t fe_sfnt_legacy_encode(uint32_t codepage, uint32_t scalar)
{
    const SfntLegacyCodepage *table = codepage_table(codepage);
    return table == 0 || scalar > 0xffffu ? 0xffffffffu : lookup(table->encode, table->encode_count, scalar);
}
