#ifndef FONT_ENGINE_AXIS_RANGES_H
#define FONT_ENGINE_AXIS_RANGES_H

#include "fontengine/abi/FontEngineTypes.h"

enum { FE_AXIS_WEIGHT, FE_AXIS_WIDTH, FE_AXIS_ITALIC, FE_AXIS_SLANT, FE_AXIS_OPTICAL, FE_AXIS_COUNT };
typedef struct FontEngineAxisRange {
    double minimum, normal, maximum;
    int present;
} FontEngineAxisRange;
typedef struct FontEngineAxisRanges {
    FontEngineAxisRange axis[FE_AXIS_COUNT];
} FontEngineAxisRanges;

struct FontEngineSfntView;
struct FontEngineFont;
struct FontEngineReaderAbi;
void font_engine_read_axis_ranges(const struct FontEngineSfntView *view, FontEngineAxisRanges *ranges);
FontEngineStatus font_engine_resolve_axes(struct FontEngineFont *font,
    const FontEngineFontRequest *request, const struct FontEngineReaderAbi *reader);

#endif
