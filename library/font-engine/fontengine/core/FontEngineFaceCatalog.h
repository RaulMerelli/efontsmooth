#ifndef FONT_ENGINE_FACE_CATALOG_H
#define FONT_ENGINE_FACE_CATALOG_H

#include "fontengine/abi/FontEngineAbi.h"
#include "fontengine/abi/FontEngineSfntReaderAbi.h"
#include "fontengine/core/FontEngineSourceKind.h"
#include "fontengine/core/FontEngineAxisRanges.h"

typedef struct FontEngineCachedFace {
    uint64_t source_identity;
    uint64_t face_identity;
    uint32_t source_face_index;
    FontEngineSourceKind source_kind;
    uint32_t resource_payload_offset;
    uint32_t resource_payload_size;
    uint32_t resource_color_offset;
    uint32_t resource_color_size;
    uint32_t resource_fond_offset;
    uint32_t resource_fond_size;
    uint32_t resource_fond_style;
    uint32_t resource_fond_family_id;
    uint32_t resource_fond_point_size;
    int resource_fond_symbol;
    uint32_t resource_subface_index;
    uint32_t resource_payload_kind;
    uint32_t resource_container_kind;
    int32_t resource_id;
    uint8_t pfm_character_set;
    uint16_t pfm_family_raw_length;
    unsigned char pfm_family_raw[256];
    uint16_t family_length;
    uint16_t style_length;
    uint16_t full_name_length;
    uint16_t postscript_name_length;
    uint16_t family[FONT_ENGINE_READER_NAME_CAPACITY];
    uint16_t style[FONT_ENGINE_READER_NAME_CAPACITY];
    uint16_t full_name[FONT_ENGINE_READER_NAME_CAPACITY];
    uint16_t postscript_name[FONT_ENGINE_READER_NAME_CAPACITY];
    uint32_t property_flags;
    FontEngineAxisRanges axes;
    uint32_t svg_style_mask, svg_weight_mask, svg_width_mask, svg_variant_mask;
    double *svg_sizes;
    uint32_t svg_size_count;
    uint32_t weight_min;
    uint32_t weight_max;
    double width_min;
    double width_max;
    FontEngineFontStyle property_style;
    double oblique_min_degrees;
    double oblique_max_degrees;
    uint16_t override_family_length;
    uint16_t override_family[FONT_ENGINE_READER_NAME_CAPACITY];
    FontEngineCodepointRange *codepoint_ranges;
    uint32_t codepoint_range_count;
    FontEngineFaceInfo info;
    FontEngineMetrics sfnt_metrics;
    int has_sfnt_metrics;
    uint16_t *eot_root_string;
    uint32_t eot_root_string_length;
    uint16_t eot_fs_type;
    uint32_t eot_flags;
} FontEngineCachedFace;

typedef struct FontEngineFaceCountEntry {
    uint64_t source_identity;
    uint32_t face_count;
    FontEngineCachedFace *faces;
} FontEngineFaceCountEntry;

/* The IFI owns the source bytes until it destroys the single-source engine.
   Keep the validated view for the first resolve and transfer ownership once. */
FontEngineStatus font_engine_catalog_ifi_eot_bytes(FontEngine *engine, uint64_t identity,
                                                   const unsigned char *bytes, uint32_t length, uint32_t *count);
/* Use the already decoded EOT payload when reporting metrics to IFI. */
FontEngineStatus font_engine_resolved_eot_sfnt_info(const FontEngineFont *font, FontEngineSfntInfo *info);
void font_engine_copy_sfnt_catalog_face(FontEngineCachedFace *face, const FontEngineSfntInfo *info, uint32_t index);
/* Catalog a known SFNT directly from host memory. The call borrows the bytes
   only while validating and copying the face metadata. */
FontEngineStatus font_engine_catalog_sfnt_bytes(FontEngine *engine, uint64_t identity,
                                                const unsigned char *bytes, uint32_t byte_count,
                                                uint32_t *out_count);

#endif
