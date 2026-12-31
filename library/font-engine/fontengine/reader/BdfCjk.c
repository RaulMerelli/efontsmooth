#include "fontengine/reader/BdfCjk.h"
#include "fontengine/reader/BdfFontReaderInternal.h"

#include <string.h>

uint32_t fe_bdf_xlfd_codepage(const unsigned char *name, uint32_t length)
{
    uint32_t i, fields = 0u, registry = 0u, encoding = 0u;
    uint32_t code_page = 0u;
    BdfCharsetState state;
    if (!name || !length || name[0] != '-') return 0u;
    for (i = 0u; i < length; ++i) {
        if (name[i] == '-') {
            registry = encoding;
            encoding = i + 1u;
            ++fields;
        }
    }
    if (fields != 14u || encoding <= registry + 1u || encoding == length) return 0u;
    memset(&state, 0, sizeof(state));
    if (fe_bdf_read_charset_string((const unsigned char *)"CHARSET_REGISTRY", 16u,
                                    name + registry, encoding - registry - 1u, &state) < 0 ||
        fe_bdf_read_charset_string((const unsigned char *)"CHARSET_ENCODING", 16u,
                                    name + encoding, length - encoding, &state) < 0 ||
        fe_bdf_resolve_charset(&state, &code_page) < 0) return 0u;
    return code_page;
}

int fe_bdf_is_cjk(uint32_t code_page)
{
    return code_page >= FE_BDF_JIS0201 && code_page <= FE_BDF_KSC5601;
}

uint32_t fe_bdf_cjk_unicode(uint32_t code_page, uint32_t code)
{
    const uint16_t *table;
    uint32_t high, low, value;

    if (code_page == FE_BDF_JIS0201) {
        if (code == 0x5cu) return 0xa5u;
        if (code == 0x7eu) return 0x203eu;
        if (code < 0x7fu) return code;
        if (code >= 0xa1u && code <= 0xdfu) return 0xff61u + code - 0xa1u;
        return BDF_UNMAPPED;
    }
    switch (code_page) {
    case FE_BDF_JIS0208: table = fe_bdf_jis0208; break;
    case FE_BDF_GB2312: table = fe_bdf_gb2312; break;
    case FE_BDF_KSC5601: table = fe_bdf_ksc5601; break;
    default: return BDF_UNMAPPED;
    }
    high = code >> 8;
    low = code & 0xffu;
    if (high < 0x21u || high > 0x7eu || low < 0x21u || low > 0x7eu)
        return BDF_UNMAPPED;
    value = table[(high - 0x21u) * 94u + low - 0x21u];
    return value ? value : BDF_UNMAPPED;
}
