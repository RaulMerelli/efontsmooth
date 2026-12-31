#ifndef FE_SFNT_VARIATION_H
#define FE_SFNT_VARIATION_H

#include "fontengine/abi/FontEngineReaderAbi.h"
#include "fontengine/reader/SfntDirectory.h"

typedef struct SfntHvar SfntHvar;
typedef struct SfntMvar SfntMvar;

FontEngineStatus fe_sfnt_variation_normalize(const SfntDirectory *directory,
                                                 const unsigned char *bytes,
                                                 const FontEngineVariationAxis *axes, uint32_t axis_count,
                                                 double **out_coordinates, uint16_t *out_axis_count);
FontEngineStatus fe_sfnt_hvar_open(const SfntDirectory *directory, const unsigned char *bytes,
                                       const double *coordinates, uint16_t axis_count, uint32_t glyph_count,
                                       SfntHvar **out_hvar);
FontEngineStatus fe_sfnt_vvar_open(const SfntDirectory *directory, const unsigned char *bytes,
                                       const double *coordinates, uint16_t axis_count, uint32_t glyph_count,
                                       SfntHvar **out_vvar);
FontEngineStatus fe_sfnt_mvar_open(const SfntDirectory *directory, const unsigned char *bytes,
                                       const double *coordinates, uint16_t axis_count,
                                       SfntMvar **out_mvar);
void fe_sfnt_mvar_close(SfntMvar *mvar);
FontEngineStatus fe_sfnt_mvar_delta(const SfntMvar *mvar, uint32_t value_tag, double *out_delta);
FontEngineStatus fe_sfnt_item_variation_store_open(const unsigned char *table, uint32_t length,
                                                       uint32_t offset, const double *coordinates,
                                                       uint16_t axis_count, SfntHvar **out_store);
FontEngineStatus fe_sfnt_item_variation_store_delta(const SfntHvar *store, uint32_t outer_index,
                                                        uint32_t inner_index, double *out_delta);
FontEngineStatus fe_sfnt_delta_set_index_map_delta(const unsigned char *table, uint32_t length,
                                                       uint32_t map_offset, uint32_t var_index,
                                                       const SfntHvar *store, double *out_delta);
FontEngineStatus fe_sfnt_vvar_origin_delta(const SfntHvar *vvar, uint32_t glyph, double *out_delta);
FontEngineStatus fe_sfnt_vvar_tsb_delta(const SfntHvar *vvar, uint32_t glyph, double *out_delta);
FontEngineStatus fe_sfnt_vvar_bsb_delta(const SfntHvar *vvar, uint32_t glyph, double *out_delta);
void fe_sfnt_hvar_close(SfntHvar *hvar);
FontEngineStatus fe_sfnt_hvar_advance_delta(const SfntHvar *hvar, uint32_t glyph, double *out_delta);
FontEngineStatus fe_sfnt_hvar_lsb_delta(const SfntHvar *hvar, uint32_t glyph, double *out_delta);
FontEngineStatus fe_sfnt_hvar_rsb_delta(const SfntHvar *hvar, uint32_t glyph, double *out_delta);

#endif
