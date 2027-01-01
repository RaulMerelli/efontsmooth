#ifndef FE_SFNT_DIRECTORY_H
#define FE_SFNT_DIRECTORY_H

#include <stdint.h>

typedef struct SfntTable {
    uint32_t tag;
    uint32_t checksum;
    uint32_t offset;
    uint32_t length;
} SfntTable;

/* Presence, including incomplete table pairs, for glyph image dispatch. */
enum {
    FE_SFNT_IMAGE_COLR = 1u << 0,
    FE_SFNT_IMAGE_CBDT = 1u << 1,
    FE_SFNT_IMAGE_EBDT = 1u << 2,
    FE_SFNT_IMAGE_SBIX = 1u << 3,
    FE_SFNT_IMAGE_MAC = 1u << 4,
    FE_SFNT_IMAGE_SVG = 1u << 5
};

typedef struct SfntDirectory {
    const unsigned char *bytes;
    uint32_t byte_count;
    uint32_t scaler;
    uint32_t table_count;
    uint32_t glyph_image_tables;
    int tags_sorted;
    /* One-based table indices for frequently used tag lookups. */
    uint16_t tag_slots[128];
    SfntTable tables[256];
} SfntDirectory;

/* Parse the header and records, checking table ranges against the full file.
   The caller supplies and validates payloads separately. */
int fe_sfnt_directory_records(const unsigned char *header, uint32_t header_length, uint32_t byte_count,
                              SfntDirectory *out_directory);
int fe_sfnt_directory_parse(const unsigned char *bytes, uint32_t byte_count, uint32_t offset,
                             SfntDirectory *out_directory);
const SfntTable *fe_sfnt_directory_find(const SfntDirectory *directory, uint32_t tag);

#endif
