#include "fontengine/core/FontEngineSfntCbdtComposite.h"

#include <stdlib.h>
#include <string.h>

#define CBDT_COMPOSITE_MAX_BYTES 268435456u
#define CBDT_COMPOSITE_MAX_COMPONENTS 4096u

static uint16_t composite_u16(const unsigned char *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

static int32_t composite_s8(unsigned char value)
{
    return value < 128u ? (int32_t)value : (int32_t)value - 256;
}

static int composite_range(uint32_t length, uint32_t offset, uint32_t size)
{
    return offset <= length && size <= length - offset;
}

static void composite_over(unsigned char *destination, const unsigned char *source)
{
    uint32_t source_alpha = source[3];
    uint32_t destination_alpha = destination[3];
    uint32_t inverse = 255u - source_alpha;
    uint32_t output_alpha = source_alpha +
        (destination_alpha * inverse + 127u) / 255u;
    uint32_t channel;
    if (output_alpha == 0u) {
        memset(destination, 0, 4u);
        return;
    }
    for (channel = 0u; channel < 3u; ++channel) {
        uint32_t premultiplied = (uint32_t)source[channel] * source_alpha +
            ((uint32_t)destination[channel] * destination_alpha * inverse + 127u) / 255u;
        destination[channel] = (unsigned char)((premultiplied + output_alpha / 2u) /
                                                output_alpha);
    }
    destination[3] = (unsigned char)output_alpha;
}

FontEngineStatus font_engine_sfnt_cbdt_composite_decode(
    const unsigned char *record, uint32_t record_length, uint16_t image_format,
    void *context, CbdtComponentDecodeFn decode_component,
    FontEnginePngImage *out_image, int32_t *out_bearing_x, int32_t *out_bearing_y)
{
    uint32_t component_offset, component_count, index, pixel_bytes;
    FontEngineStatus status;
    if (record == 0 || decode_component == 0 || out_image == 0 ||
        out_bearing_x == 0 || out_bearing_y == 0 ||
        (image_format != 8u && image_format != 9u))
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_image, 0, sizeof(*out_image));
    component_offset = image_format == 8u ? 8u : 10u;
    if (record_length < component_offset)
        return FONT_ENGINE_INVALID_FONT;
    out_image->height = record[0];
    out_image->width = record[1];
    *out_bearing_x = composite_s8(record[2]);
    *out_bearing_y = composite_s8(record[3]);
    component_count = composite_u16(record + component_offset - 2u);
    if (component_count == 0u || component_count > CBDT_COMPOSITE_MAX_COMPONENTS ||
        !composite_range(record_length, component_offset, component_count * 4u) ||
        out_image->width == 0u || out_image->height == 0u ||
        (uint64_t)out_image->width * out_image->height * 4u > CBDT_COMPOSITE_MAX_BYTES)
        return FONT_ENGINE_INVALID_FONT;
    pixel_bytes = out_image->width * out_image->height * 4u;
    out_image->rgba = (unsigned char *)calloc(pixel_bytes, 1u);
    if (out_image->rgba == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    for (index = 0u; index < component_count; ++index) {
        const unsigned char *component = record + component_offset + index * 4u;
        uint32_t glyph_id = composite_u16(component);
        int32_t offset_x = composite_s8(component[2]);
        int32_t offset_y = composite_s8(component[3]);
        FontEnginePngImage child;
        uint32_t y;
        memset(&child, 0, sizeof(child));
        status = decode_component(context, glyph_id, &child);
        if (status != FONT_ENGINE_OK) {
            font_engine_png_release(out_image);
            return status;
        }
        if (child.width == 0u || child.height == 0u || child.rgba == 0 ||
            (uint64_t)child.width * child.height * 4u > CBDT_COMPOSITE_MAX_BYTES) {
            font_engine_png_release(&child);
            font_engine_png_release(out_image);
            return FONT_ENGINE_INVALID_FONT;
        }
        for (y = 0u; y < child.height; ++y) {
            int32_t destination_y = offset_y + (int32_t)y;
            uint32_t x;
            if (destination_y < 0 || destination_y >= (int32_t)out_image->height)
                continue;
            for (x = 0u; x < child.width; ++x) {
                int32_t destination_x = offset_x + (int32_t)x;
                const unsigned char *source;
                unsigned char *destination;
                if (destination_x < 0 || destination_x >= (int32_t)out_image->width)
                    continue;
                source = child.rgba + ((size_t)y * child.width + x) * 4u;
                destination = out_image->rgba + ((size_t)destination_y * out_image->width +
                                                  (uint32_t)destination_x) * 4u;
                composite_over(destination, source);
            }
        }
        font_engine_png_release(&child);
    }
    return FONT_ENGINE_OK;
}
