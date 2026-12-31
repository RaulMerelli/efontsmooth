#ifndef FONT_ENGINE_TYPE3_PARTITION_H
#define FONT_ENGINE_TYPE3_PARTITION_H

#include <stddef.h>
#include <stdint.h>

typedef struct Type3PartitionPixel {
    uint16_t rgb[3];
    unsigned char previous, alpha;
} Type3PartitionPixel;

typedef struct Type3Partition {
    Type3PartitionPixel *pixels;
    size_t count;
    unsigned int color[3];
    int started;
} Type3Partition;

int fe_type3_partition_begin(Type3Partition *part, size_t count);
void fe_type3_partition_add(Type3Partition *part, const unsigned char *mask, unsigned int red,
                             unsigned int green, unsigned int blue);
void fe_type3_partition_finish(Type3Partition *part, unsigned char *rgba, int width, int height,
                                int stride);
void fe_type3_partition_discard(Type3Partition *part);

#endif
