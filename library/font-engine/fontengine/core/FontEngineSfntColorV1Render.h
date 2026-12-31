#ifndef FONT_ENGINE_SFNT_COLOR_V1_RENDER_H
#define FONT_ENGINE_SFNT_COLOR_V1_RENDER_H

#include "fontengine/core/FontEngineSfntColorV1Paint.h"
#include "fontengine/core/FontEngineInternal.h"

FontEngineStatus font_engine_sfnt_color_v1_render(FontEngine *engine, const FontEngineFont *font,
                                                         uint64_t face_identity,
                                                         const FontEngineGlyphRenderOptions *options,
                                                         ColrV1Layer *layers, uint32_t layer_count,
                                                         int32_t left, int32_t top, uint32_t width,
                                                         uint32_t height, unsigned char *rgba);

#endif
