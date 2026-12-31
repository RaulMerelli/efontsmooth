#ifndef FE_SFNT_OUTLINE_H
#define FE_SFNT_OUTLINE_H

#include "fontengine/abi/FontEngineReaderAbi.h"
#include "fontengine/reader/SfntDirectory.h"
#include "fontengine/reader/SfntGpos.h"
#include "fontengine/reader/SfntGsub.h"

FontEngineStatus fe_sfnt_outline_from_directory(const SfntDirectory *directory, uint32_t glyph_id,
                                                    const double *axis_coordinates, uint32_t axis_count,
                                                    FontEngineOutlineCommand *commands, uint32_t capacity,
                                                    uint32_t *out_count);

FontEngineStatus font_engine_sfnt_view_glyph_outline(const FontEngineSfntView *view,
                                                            uint32_t glyph_id,
                                                            FontEngineOutlineCommand *commands,
                                                            uint32_t capacity, uint32_t *out_count);
FontEngineStatus font_engine_sfnt_view_glyph_outline_hinted(const FontEngineSfntView *view,
                                                                   uint32_t glyph_id, double ppem,
                                                                   double point_size, uint32_t hint_render_flags,
                                                                   FontEngineOutlineCommand *commands,
                                                                   uint32_t capacity, uint32_t *out_count,
                                                                   uint16_t *out_scan_control,
                                                                   uint16_t *out_scan_type);
FontEngineStatus font_engine_sfnt_view_notdef_advance(const FontEngineSfntView *view,
                                                             double *out_advance);
FontEngineStatus font_engine_sfnt_view_glyph_advance(const FontEngineSfntView *view,
                                                            uint32_t glyph_id, double *out_advance);
FontEngineStatus font_engine_sfnt_view_glyph_lsb(const FontEngineSfntView *view, uint32_t glyph_id,
                                                        double *out_bearing);
FontEngineStatus font_engine_sfnt_view_horizontal_metrics(const FontEngineSfntView *view,
                                                                 uint32_t glyph_id, double *out_advance,
                                                                 double *out_lsb, double *out_rsb,
                                                                 int *out_inherited,
                                                                 int *out_phantom_metrics);
FontEngineStatus font_engine_sfnt_view_glyph_for_variation(const FontEngineSfntView *view,
                                                                  uint32_t codepoint, uint32_t selector,
                                                                  uint32_t *out_glyph, double *out_advance);
FontEngineStatus font_engine_sfnt_view_lsb_delta(const FontEngineSfntView *view, uint32_t glyph_id,
                                                        double *out_delta);
FontEngineStatus font_engine_sfnt_view_kern_adjustment(const FontEngineSfntView *view,
                                                              uint32_t left_glyph, uint32_t right_glyph,
                                                              int32_t *out_adjustment);
FontEngineStatus font_engine_sfnt_view_gpos_plan_init(const FontEngineSfntView *view,
                                                             uint32_t script_tag, uint32_t language_tag,
                                                             SfntGposPlan *out_plan);
FontEngineStatus font_engine_sfnt_view_gsub_plan_init(const FontEngineSfntView *view,
                                                             uint32_t script_tag, uint32_t language_tag,
                                                             SfntGsubPlan *out_plan);

#endif
