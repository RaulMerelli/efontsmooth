#ifndef FONT_ENGINE_SPECIALIZED_READER_ABI_H
#define FONT_ENGINE_SPECIALIZED_READER_ABI_H

#include "fontengine/abi/FontEngineAmigaReaderAbi.h"
#include "fontengine/abi/FontEngineSfnReaderAbi.h"
#include "fontengine/abi/FontEngineSvgFontReaderAbi.h"
#include "fontengine/abi/FontEngineEotReaderAbi.h"

typedef struct FontEngineSpecializedReaderAbi {
    FontEngineAmigaAbi amiga;
    FontEngineSfnAbi sfn;
    FontEngineSvgFontAbi svg_font;
    FontEngineEotAbi eot;
} FontEngineSpecializedReaderAbi;

#endif
