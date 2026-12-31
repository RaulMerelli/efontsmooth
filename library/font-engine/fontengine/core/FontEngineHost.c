#include "fontengine/core/FontEngineInternal.h"

#include <stddef.h>

int font_engine_host_abi_valid(const FontEngineHostAbi *host)
{
    int has_catalog_enumerator;
    int has_family_index;
    uint32_t legacy_size;
    uint32_t previous_size;
    uint32_t related_size;

    legacy_size = (uint32_t)offsetof(FontEngineHostAbi, script_fallback_family_count);
    previous_size = (uint32_t)offsetof(FontEngineHostAbi, read_related_source);
    related_size = (uint32_t)offsetof(FontEngineHostAbi, read_sibling_source);
    if (host == 0 ||
        (host->struct_size != legacy_size && host->struct_size != previous_size && host->struct_size != related_size &&
         host->struct_size < (uint32_t)sizeof(FontEngineHostAbi)) ||
        host->version != FONT_ENGINE_HOST_ABI_VERSION || host->read_source == 0 ||
        host->catalog_generation == 0)
        return 0;
    has_catalog_enumerator = host->source_count != 0 && host->source_at != 0;
    has_family_index = host->family_source_count != 0 && host->family_source_at != 0;
    if (((host->source_count == 0) != (host->source_at == 0)) ||
        ((host->family_source_count == 0) != (host->family_source_at == 0)) ||
        (host->struct_size >= (uint32_t)offsetof(FontEngineHostAbi, script_fallback_family_at) +
                                  (uint32_t)sizeof(host->script_fallback_family_at) &&
         ((host->script_fallback_family_count == 0) != (host->script_fallback_family_at == 0))) ||
        (!has_catalog_enumerator && !has_family_index))
        return 0;
    return 1;
}
