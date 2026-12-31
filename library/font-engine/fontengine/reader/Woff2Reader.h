#ifndef FE_WOFF2_READER_H
#define FE_WOFF2_READER_H

#include <stdint.h>

typedef enum Woff2Result {
    FE_WOFF2_INVALID = 0,
    FE_WOFF2_OK = 1,
    FE_WOFF2_UNSUPPORTED = 2,
    FE_WOFF2_OUT_OF_MEMORY = -1
} Woff2Result;

typedef struct Woff2Table {
    uint32_t tag;
    uint32_t original_length;
    uint32_t stream_offset;
    uint32_t stream_length;
    uint32_t sfnt_offset;
    unsigned char transform_version;
    unsigned char transformed;
    unsigned char *transformed_bytes;
} Woff2Table;

typedef struct Woff2Face {
    uint32_t flavor;
    uint32_t table_count;
    uint32_t collection_face_count;
    uint16_t table_indices[256];
} Woff2Face;

int fe_woff2_read_collection(const unsigned char *input, uint32_t input_size, uint32_t *position,
                              const Woff2Table *tables, uint32_t table_count, uint32_t face_index,
                              Woff2Face *out_face);
int fe_woff2_reconstruct_tables(Woff2Table *tables, uint32_t count, const unsigned char *stream);
void fe_woff2_free_transformed_tables(Woff2Table *tables, uint32_t count);

Woff2Result fe_woff2_decode(const unsigned char *input, uint32_t input_size, unsigned char **out_sfnt,
                                uint32_t face_index, uint32_t *out_sfnt_size);
Woff2Result fe_woff2_face_count(const unsigned char *input, uint32_t input_size,
                                    uint32_t *out_face_count);

#endif
