#ifndef FE_SFN_FRAGMENT_READER_H
#define FE_SFN_FRAGMENT_READER_H

#include "fontengine/abi/FontEngineSfnReaderAbi.h"

typedef struct SfnFragmentData {
    uint32_t offset;
    uint32_t type;
    uint32_t width;
    uint32_t height;
    uint32_t command_count;
    uint32_t pixel_offset;
    uint32_t pixel_data_size;
    uint32_t encoded_size;
} SfnFragmentData;

int fe_sfn_fragment_parse(const unsigned char *bytes, uint32_t data_end, uint32_t fragment_offset,
                           uint32_t font_width, uint32_t font_height, SfnFragmentData *out_fragment);
int fe_sfn_fragment_command(const unsigned char *bytes, uint32_t data_end,
                             const SfnFragmentData *fragment, uint32_t index,
                             FontEngineSfnContourCommand *out_command);
int fe_sfn_fragment_decode_pixels(const unsigned char *bytes, const SfnFragmentData *fragment,
                                   unsigned char *pixels);
int fe_sfn_fragment_palette_valid(const unsigned char *bytes, const SfnFragmentData *fragment,
                                   uint32_t color_count);

#endif
