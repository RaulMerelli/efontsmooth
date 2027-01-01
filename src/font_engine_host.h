#ifndef EFONTSMOOTH_ENGINE_H
#define EFONTSMOOTH_ENGINE_H
#include "fontengine/abi/FontEngineAbi.h"
int efs_engine_init(void);
/* Serialized by the hook's render mutex; work must not call Presentation Manager. */
int efs_engine_work(int (*work)(void *),void *context);
int efs_engine_select(HDC dc,const FONTMETRICS *metrics,LONG count,const char *text);
int efs_engine_smoke(const char *logfile);
int efs_engine_glyph(uint32_t codepoint,double em_size,ULONG foreground,FontEngineGlyphImageInfo *info,const unsigned char **pixels,double *advance);
void efs_engine_begin_run(void);
extern const FontEngineAbi *efs_api;
extern FontEngine *efs_engine;
#endif
