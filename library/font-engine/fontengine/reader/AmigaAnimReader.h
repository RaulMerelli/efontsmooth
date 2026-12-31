#ifndef FE_AMIGA_ANIM_READER_H
#define FE_AMIGA_ANIM_READER_H

#include "fontengine/abi/FontEngineReaderAbi.h"

FontEngineStatus font_engine_open_amiga_anim(const unsigned char *bytes, uint32_t byte_count,
                                                    FontEngineAmigaAnimView **out_view);
void font_engine_close_amiga_anim(FontEngineAmigaAnimView *view);
FontEngineStatus font_engine_amiga_anim_info(const FontEngineAmigaAnimView *view,
                                                    FontEngineAmigaAnimInfo *out_info);
FontEngineStatus font_engine_amiga_anim_frame_info(const FontEngineAmigaAnimView *view,
                                                          uint32_t index,
                                                          FontEngineAmigaAnimFrameInfo *out_info);
FontEngineStatus font_engine_amiga_anim_frame_pixels(const FontEngineAmigaAnimView *view,
                                                            uint32_t index, unsigned char *palette_indices,
                                                            uint32_t pixel_capacity, unsigned char *coverage,
                                                            uint32_t coverage_capacity,
                                                            uint32_t *out_required);

FontEngineStatus font_engine_amiga_anim_frame_rgba(const FontEngineAmigaAnimView *view,
                                                          uint32_t index, unsigned char *pixels,
                                                          uint32_t capacity, uint32_t *out_required);

#endif
