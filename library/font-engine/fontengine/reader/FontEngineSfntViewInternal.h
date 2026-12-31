#ifndef FONT_ENGINE_SFNT_VIEW_INTERNAL_H
#define FONT_ENGINE_SFNT_VIEW_INTERNAL_H

#include "fontengine/abi/FontEngineReaderAbi.h"
#include "fontengine/reader/SfntDirectory.h"
#include "fontengine/reader/SfntFontInfo.h"
#include "fontengine/reader/SfntGasp.h"
#include "fontengine/reader/SfntVariation.h"
#include "fontengine/reader/SfntTrueTypeHintGlyph.h"
#include "fontengine/reader/SfntTrueTypeOverlap.h"

struct FontEngineSfntView {
    const unsigned char *bytes;
    uint32_t byte_count;
    unsigned char *owned_bytes;
    SfntDirectory directory;
    SfntFontInfo info;
    SfntTrueTypeOverlapInfo overlap;
    int has_cff2;
    double *normalized_axes;
    uint16_t normalized_axis_count;
    SfntHvar *hvar;
    SfntHvar *vvar;
    SfntMvar *mvar;
    double *gvar_advance_deltas;
    unsigned char *gvar_advance_status;
    double *gvar_horizontal_phantoms;
    double *gvar_vertical_advance_deltas;
    unsigned char *gvar_vertical_advance_status;
    SfntTrueTypeHintCacheSlot *truetype_hint_cache;
};

void font_engine_sfnt_view_mac_analysis(const FontEngineSfntView *view, const uint32_t *text,
                                             uint32_t length, uint32_t *analysis);
int font_engine_sfnt_view_has_mac_cjk(const FontEngineSfntView *view);
int font_engine_sfnt_view_mac_sequence(const FontEngineSfntView *view, const uint32_t *text,
                                           uint32_t length, uint32_t *consumed, uint32_t *glyph);

FontEngineStatus font_engine_sfnt_view_advance_delta(const FontEngineSfntView *view,
                                                            uint32_t glyph_id, double *out_delta);
FontEngineStatus font_engine_sfnt_info(const FontEngineSfntView *view,
                                              FontEngineSfntInfo *out_info);
FontEngineStatus font_engine_sfnt_mvar_delta(const FontEngineSfntView *view, uint32_t value_tag,
                                                    double *out_delta);
FontEngineStatus font_engine_sfnt_gasp_behavior(const FontEngineSfntView *view, double ppem,
                                                       uint16_t *out_behavior, uint16_t *out_version);

#endif
