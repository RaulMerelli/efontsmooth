#ifndef FE_SFNT_GDEF_H
#define FE_SFNT_GDEF_H

#include "fontengine/abi/FontEngineTypes.h"
#include "fontengine/reader/SfntDirectory.h"

typedef struct SfntGdef {
    const unsigned char *bytes;
    uint32_t length;
    uint32_t glyph_class_offset;
    uint32_t mark_attach_class_offset;
    uint32_t mark_glyph_sets_offset;
    uint32_t item_variation_store_offset;
} SfntGdef;

FontEngineStatus fe_sfnt_gdef_view_init(const SfntDirectory *directory, SfntGdef *out_gdef);
FontEngineStatus fe_sfnt_gdef_validate_classes(const SfntGdef *gdef);
FontEngineStatus fe_sfnt_gdef_glyph_class(const SfntGdef *gdef, uint32_t glyph_id,
                                              uint16_t *out_class);
FontEngineStatus fe_sfnt_gdef_mark_attachment_class(const SfntGdef *gdef, uint32_t glyph_id,
                                                        uint16_t *out_class);
FontEngineStatus fe_sfnt_gdef_mark_filtering_set_contains(const SfntGdef *gdef, uint16_t set_index,
                                                              uint32_t glyph_id, int *out_contains);

#endif
