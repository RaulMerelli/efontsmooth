#include "fontengine/core/FontEngineInternal.h"

int font_engine_shape_direction_supported(FontEngineSourceKind source_kind,
                                              FontEngineTextDirection direction)
{
    if (direction != FONT_ENGINE_DIRECTION_TTB && direction != FONT_ENGINE_DIRECTION_BTT)
        return 1;
    if (source_kind == FONT_ENGINE_SOURCE_SFNT || source_kind == FONT_ENGINE_SOURCE_SVG_FONT ||
        source_kind == FONT_ENGINE_SOURCE_BDF || source_kind == FONT_ENGINE_SOURCE_SFN ||
        source_kind == FONT_ENGINE_SOURCE_TYPE3)
        return 1;
    if (source_kind == FONT_ENGINE_SOURCE_SHP)
        return direction == FONT_ENGINE_DIRECTION_TTB;
    return source_kind == FONT_ENGINE_SOURCE_AFM && direction == FONT_ENGINE_DIRECTION_TTB;
}
