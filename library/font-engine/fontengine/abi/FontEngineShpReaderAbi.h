#ifndef FONT_ENGINE_SHP_READER_ABI_H
#define FONT_ENGINE_SHP_READER_ABI_H

#include "fontengine/abi/FontEngineTypes.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FontEngineShpView FontEngineShpView;

#define FONT_ENGINE_SHP_FLAG_COMPILED 0x01u
#define FONT_ENGINE_SHP_FLAG_UNICODE 0x02u
#define FONT_ENGINE_SHP_FLAG_BIGFONT 0x04u

typedef enum FontEngineShpInstruction {
    FONT_ENGINE_SHP_END = 0,
    FONT_ENGINE_SHP_PEN_DOWN = 1,
    FONT_ENGINE_SHP_PEN_UP = 2,
    FONT_ENGINE_SHP_SCALE_DOWN = 3,
    FONT_ENGINE_SHP_SCALE_UP = 4,
    FONT_ENGINE_SHP_PUSH_POSITION = 5,
    FONT_ENGINE_SHP_POP_POSITION = 6,
    FONT_ENGINE_SHP_SUBSHAPE = 7,
    FONT_ENGINE_SHP_DISPLACEMENT = 8,
    FONT_ENGINE_SHP_DISPLACEMENT_LIST = 9,
    FONT_ENGINE_SHP_OCTANT_ARC = 10,
    FONT_ENGINE_SHP_FRACTIONAL_ARC = 11,
    FONT_ENGINE_SHP_BULGE_ARC = 12,
    FONT_ENGINE_SHP_POLYARC = 13,
    FONT_ENGINE_SHP_SET_ORIENTATION = 14
} FontEngineShpInstruction;

typedef FontEngineStatus (*FontEngineShpCodePageDecoder)(void *context, uint32_t code_page,
                                                               const unsigned char *bytes,
                                                               uint32_t byte_count, uint32_t *out_codepoint);

typedef struct FontEngineShpUnicodeMapping {
    uint32_t codepoint;
    uint32_t glyph_index;
} FontEngineShpUnicodeMapping;

typedef struct FontEngineShpInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t glyph_count;
    uint32_t flags;
    uint32_t above;
    uint32_t below;
    uint32_t modes;
    uint32_t encoding;
    uint32_t embedding_type;
    uint32_t name_length;
    unsigned char name[256];
} FontEngineShpInfo;

typedef struct FontEngineShpGlyphInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t index;
    uint32_t code; /* Raw SHP code; Unicode conversion depends on encoding flags. */
    uint32_t name_length;
    uint32_t instruction_count;
    unsigned char name[256];
} FontEngineShpGlyphInfo;

typedef struct FontEngineShpAbi {
    FontEngineStatus (*open)(const unsigned char *bytes, uint32_t byte_count,
                                FontEngineShpView **out_view);
    void (*close)(FontEngineShpView *view);
    FontEngineStatus (*info)(const FontEngineShpView *view, FontEngineShpInfo *out_info);
    FontEngineStatus (*glyph)(const FontEngineShpView *view, uint32_t index,
                                 FontEngineShpGlyphInfo *out_info);
    FontEngineStatus (*instructions)(const FontEngineShpView *view, uint32_t glyph_index,
                                        uint16_t *items, uint32_t capacity, uint32_t *out_required);
    FontEngineStatus (*map_packed_unicode)(const FontEngineShpView *view, uint32_t code_page,
                                              FontEngineShpCodePageDecoder decoder, void *context,
                                              FontEngineShpUnicodeMapping *items, uint32_t capacity,
                                              uint32_t *out_required);
    /* Returns native-coordinate stroked paths and the glyph's horizontal advance. */
    FontEngineStatus (*glyph_vector)(const FontEngineShpView *view, uint32_t glyph_index,
                                        FontEngineVectorCommand *commands, uint32_t capacity,
                                        uint32_t *out_count, double *out_advance);
    /* Selects code 14 branches by text orientation; advance remains horizontal. */
    FontEngineStatus (*glyph_vector_oriented)(const FontEngineShpView *view, uint32_t glyph_index,
                                                 uint32_t vertical, FontEngineVectorCommand *commands,
                                                 uint32_t capacity, uint32_t *out_count, double *out_advance);
} FontEngineShpAbi;

#ifdef __cplusplus
}
#endif

#endif
