#include "fontengine/core/FontEngineType3Partition.h"

#include <stdlib.h>
#include <string.h>

/* Each nested mask describes a subset of the previous one. Integrate the
   disjoint differences before source-over so fractional edges are painted once. */
int fe_type3_partition_begin(Type3Partition *part, size_t count)
{
    memset(part, 0, sizeof(*part));
    /* Bound additional memory independently of the image allocation. */
    if (count > (size_t)268435456u / sizeof(*part->pixels))
        return 0;
    part->pixels = (Type3PartitionPixel *)calloc(count, sizeof(*part->pixels));
    if (part->pixels == 0)
        return 0;
    part->count = count;
    return 1;
}

void fe_type3_partition_add(Type3Partition *part, const unsigned char *mask, unsigned int red,
                             unsigned int green, unsigned int blue)
{
    size_t i;
    if (!part->started) {
        for (i = 0u; i < part->count; ++i)
            part->pixels[i].previous = part->pixels[i].alpha = mask[i];
        part->started = 1;
    } else {
        for (i = 0u; i < part->count; ++i) {
            Type3PartitionPixel *p = &part->pixels[i];
            unsigned int next = mask[i] < p->previous ? mask[i] : p->previous;
            unsigned int weight = p->previous - next;
            p->rgb[0] = (uint16_t)(p->rgb[0] + weight * part->color[0]);
            p->rgb[1] = (uint16_t)(p->rgb[1] + weight * part->color[1]);
            p->rgb[2] = (uint16_t)(p->rgb[2] + weight * part->color[2]);
            p->previous = (unsigned char)next;
        }
    }
    part->color[0] = red;
    part->color[1] = green;
    part->color[2] = blue;
}

void fe_type3_partition_finish(Type3Partition *part, unsigned char *rgba, int width, int height,
                                int stride)
{
    int x, y;
    if (part->pixels == 0)
        return;
    if (part->started) {
        for (y = 0; y < height; ++y)
            for (x = 0; x < width; ++x) {
                Type3PartitionPixel *p = &part->pixels[(size_t)y * (size_t)width + (size_t)x];
                unsigned char *dst = rgba + (size_t)y * (size_t)stride + (size_t)x * 4u;
                unsigned int a = p->alpha, old = (dst[3] * (255u - a) + 127u) / 255u;
                unsigned int combined = a + old, channel;
                if (!a || !combined)
                    continue;
                for (channel = 0u; channel < 3u; ++channel) {
                    unsigned int sum = p->rgb[channel] + p->previous * part->color[channel];
                    unsigned int color = (sum + a / 2u) / a;
                    dst[channel] =
                        (unsigned char)((color * a + dst[channel] * old + combined / 2u) / combined);
                }
                dst[3] = (unsigned char)combined;
            }
    }
    fe_type3_partition_discard(part);
}

void fe_type3_partition_discard(Type3Partition *part)
{
    free(part->pixels);
    memset(part, 0, sizeof(*part));
}
