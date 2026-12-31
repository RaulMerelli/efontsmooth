#ifndef FONT_ENGINE_UNICODE_BIDI_PAIRS_H
#define FONT_ENGINE_UNICODE_BIDI_PAIRS_H
#include <stdint.h>
typedef struct FontEngineBidiBracket { uint32_t scalar; uint32_t paired; unsigned char type; } FontEngineBidiBracket;
typedef struct FontEngineBidiMirror { uint32_t scalar; uint32_t mirrored; } FontEngineBidiMirror;
extern const FontEngineBidiBracket font_engine_bidi_brackets[];
extern const uint32_t font_engine_bidi_bracket_count;
extern const FontEngineBidiMirror font_engine_bidi_mirrors[];
extern const uint32_t font_engine_bidi_mirror_count;
int font_engine_unicode_bidi_bracket(uint32_t scalar, uint32_t *paired, int *is_open);
uint32_t font_engine_unicode_bidi_mirror(uint32_t scalar);
#endif
