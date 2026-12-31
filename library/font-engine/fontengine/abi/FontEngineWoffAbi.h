#ifndef FONT_ENGINE_WOFF_ABI_H
#define FONT_ENGINE_WOFF_ABI_H

#include <stdint.h>

typedef enum FontEngineWoffBlock {
    FONT_ENGINE_WOFF_METADATA_XML = 1,
    FONT_ENGINE_WOFF_PRIVATE_DATA = 2
} FontEngineWoffBlock;

/* Metadata is limited to 16 MiB after decompression. Private data is opaque.
   The operation copies bytes into caller storage and excludes any terminator.
   A null buffer with zero capacity queries the required length. Missing or
   invalid metadata returns NOT_FOUND. Non-WOFF fonts return UNSUPPORTED. */

#endif
