#ifndef FE_WOFF2_GLYF_INTERNAL_H
#define FE_WOFF2_GLYF_INTERNAL_H

#include <stdint.h>

typedef struct Woff2Cursor {
    const unsigned char *bytes;
    uint32_t size;
    uint32_t position;
} Woff2Cursor;

typedef struct Woff2Point {
    int32_t x;
    int32_t y;
    int on_curve;
} Woff2Point;

int fe_woff2_cursor_u8(Woff2Cursor *cursor, unsigned char *value);
int fe_woff2_cursor_u16(Woff2Cursor *cursor, uint16_t *value);
int fe_woff2_cursor_u32(Woff2Cursor *cursor, uint32_t *value);
int fe_woff2_cursor_skip(Woff2Cursor *cursor, uint32_t count);
int fe_woff2_read_255ushort(Woff2Cursor *cursor, uint32_t *value);
int fe_woff2_triplet_decode(const unsigned char *flags, uint32_t flags_size, const unsigned char *triplets,
                             uint32_t triplets_size, uint32_t point_count, Woff2Point *points,
                             uint32_t *out_consumed);
int fe_woff2_size_composite(Woff2Cursor *cursor, uint32_t *out_size, int *out_has_instructions);
int fe_woff2_store_points(const Woff2Point *points, uint32_t point_count, uint32_t contour_count,
                           uint32_t instruction_size, int overlap, unsigned char *glyph, uint32_t capacity,
                           uint32_t *in_out_glyph_size);
int fe_woff2_compute_bbox(const Woff2Point *points, uint32_t point_count, unsigned char *glyph,
                           uint32_t capacity);
void fe_woff2_write_be16(unsigned char *bytes, uint16_t value);
void fe_woff2_write_be32(unsigned char *bytes, uint32_t value);
uint16_t fe_woff2_read_be16(const unsigned char *bytes);
uint32_t fe_woff2_read_be32(const unsigned char *bytes);

#endif
