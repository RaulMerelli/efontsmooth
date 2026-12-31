#ifndef FONT_ENGINE_EOT_READER_ABI_H
#define FONT_ENGINE_EOT_READER_ABI_H

#include "fontengine/abi/FontEngineTypes.h"

#include <stddef.h>

typedef struct FontEngineEotView FontEngineEotView;

typedef struct FontEngineEotInfo {
    uint32_t struct_size;
    uint32_t version;
    uint32_t eot_version;
    uint32_t flags;
    const unsigned char *family_utf8;
    uint32_t family_length;
    const unsigned char *style_utf8;
    uint32_t style_length;
    /* SFNT bytes borrow the input buffer unless XOR decoding owns a copy. */
    const unsigned char *sfnt_bytes;
    uint32_t sfnt_byte_count;
    /* RootString borrows the input buffer and is stored as UTF-16LE bytes. */
    const unsigned char *root_string_utf16le_bytes;
    uint32_t root_string_byte_count;
    uint32_t eudc_codepage;
    uint32_t eudc_flags;
    /* EUDC SFNT bytes borrow the input buffer unless decoding owns a copy. */
    const unsigned char *eudc_sfnt_bytes;
    uint32_t eudc_sfnt_byte_count;
    /* Copy of EMBEDDEDFONT.fsType from the EOT header. */
    uint16_t fs_type;
} FontEngineEotInfo;

/* Minimum prefix size accepted from clients compiled against the original ABI. */
#define FONT_ENGINE_EOT_INFO_V1_SIZE ((uint32_t)offsetof(FontEngineEotInfo, root_string_utf16le_bytes))

typedef struct FontEngineEotAbi {
    FontEngineStatus (*open)(const unsigned char *bytes, uint32_t byte_count,
                                FontEngineEotView **out_view);
    void (*close)(FontEngineEotView *view);
    FontEngineStatus (*info)(const FontEngineEotView *view, FontEngineEotInfo *out_info);
} FontEngineEotAbi;

#endif
