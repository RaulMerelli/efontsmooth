#include "fontengine/reader/FontEngineImage.h"
#include "fontengine/reader/FontEnginePng.h"

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <jpeglib.h>
#include <tiffio.h>

#define FE_IMAGE_MAX_BYTES 268435456u
#define FE_IMAGE_MAX_DIMENSION 32767u

typedef struct JpegError {
    struct jpeg_error_mgr manager;
    jmp_buf jump;
    struct jpeg_decompress_struct *decoder;
    unsigned char *rgba;
    unsigned char *row;
    int created;
} JpegError;

typedef struct TiffMemory {
    const unsigned char *bytes;
    uint32_t length;
    uint32_t position;
} TiffMemory;

static void image_clear(FontEngineImage *image)
{
    if (image == 0)
        return;
    free(image->rgba);
    memset(image, 0, sizeof(*image));
}

static void jpeg_fatal(j_common_ptr common)
{
    JpegError *error = (JpegError *)common->err;
    longjmp(error->jump, 1);
}

static void jpeg_message(j_common_ptr common, int level)
{
    (void)common;
    (void)level;
}

static FontEngineStatus image_decode_jpeg(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineImage *out_image)
{
    JpegError *error;
    struct jpeg_decompress_struct *decoder;
    uint32_t width, height, y, x;
    uint64_t image_bytes;
    uint32_t channels;
    FontEngineStatus status = FONT_ENGINE_INVALID_FONT;
    error = (JpegError *)calloc(1u, sizeof(*error));
    decoder = (struct jpeg_decompress_struct *)calloc(1u, sizeof(*decoder));
    if (error == 0 || decoder == 0) {
        free(error);
        free(decoder);
        return FONT_ENGINE_OUT_OF_MEMORY;
    }
    error->decoder = decoder;
    decoder->err = jpeg_std_error(&error->manager);
    error->manager.error_exit = jpeg_fatal;
    error->manager.emit_message = jpeg_message;
    if (setjmp(error->jump) != 0)
        goto done;
    jpeg_create_decompress(decoder);
    error->created = 1;
    jpeg_mem_src(decoder, (const unsigned char *)bytes, (unsigned long)byte_count);
    if (jpeg_read_header(decoder, TRUE) != JPEG_HEADER_OK)
        goto done;
    if (decoder->jpeg_color_space == JCS_GRAYSCALE) {
        decoder->out_color_space = JCS_GRAYSCALE;
        channels = 1u;
    } else if (decoder->jpeg_color_space == JCS_CMYK || decoder->jpeg_color_space == JCS_YCCK) {
        decoder->out_color_space = JCS_CMYK;
        channels = 4u;
    } else if (decoder->jpeg_color_space == JCS_RGB || decoder->jpeg_color_space == JCS_YCbCr) {
        decoder->out_color_space = JCS_RGB;
        channels = 3u;
    } else {
        goto done;
    }
    if (!jpeg_start_decompress(decoder) || decoder->output_components != channels)
        goto done;
    width = (uint32_t)decoder->output_width;
    height = (uint32_t)decoder->output_height;
    image_bytes = (uint64_t)width * (uint64_t)height * 4u;
    if (width == 0u || height == 0u || width > FE_IMAGE_MAX_DIMENSION ||
        height > FE_IMAGE_MAX_DIMENSION || image_bytes > FE_IMAGE_MAX_BYTES)
        goto done;
    error->rgba = (unsigned char *)malloc((size_t)image_bytes);
    error->row = (unsigned char *)malloc((size_t)width * channels);
    if (error->rgba == 0 || error->row == 0) {
        status = FONT_ENGINE_OUT_OF_MEMORY;
        goto done;
    }
    while (decoder->output_scanline < decoder->output_height) {
        JSAMPROW scanline = error->row;
        JSAMPROW scanlines[1];
        unsigned char *destination;
        scanlines[0] = scanline;
        y = (uint32_t)decoder->output_scanline;
        if (jpeg_read_scanlines(decoder, scanlines, 1u) != 1u)
            goto done;
        destination = error->rgba + (size_t)y * width * 4u;
        for (x = 0u; x < width; ++x) {
            const unsigned char *source = error->row + (size_t)x * channels;
            if (channels == 1u) {
                destination[x * 4u] = source[0];
                destination[x * 4u + 1u] = source[0];
                destination[x * 4u + 2u] = source[0];
            } else if (channels == 3u) {
                destination[x * 4u] = source[0];
                destination[x * 4u + 1u] = source[1];
                destination[x * 4u + 2u] = source[2];
            } else if (decoder->saw_Adobe_marker) {
                destination[x * 4u] = (unsigned char)(((unsigned int)source[0] * source[3] + 127u) / 255u);
                destination[x * 4u + 1u] = (unsigned char)(((unsigned int)source[1] * source[3] + 127u) / 255u);
                destination[x * 4u + 2u] = (unsigned char)(((unsigned int)source[2] * source[3] + 127u) / 255u);
            } else {
                destination[x * 4u] = (unsigned char)(((255u - source[0]) * (255u - source[3]) + 127u) / 255u);
                destination[x * 4u + 1u] = (unsigned char)(((255u - source[1]) * (255u - source[3]) + 127u) / 255u);
                destination[x * 4u + 2u] = (unsigned char)(((255u - source[2]) * (255u - source[3]) + 127u) / 255u);
            }
            destination[x * 4u + 3u] = 255u;
        }
    }
    if (!jpeg_finish_decompress(decoder))
        goto done;
    out_image->width = width;
    out_image->height = height;
    out_image->rgba = error->rgba;
    error->rgba = 0;
    status = FONT_ENGINE_OK;
done:
    if (error->created)
        jpeg_destroy_decompress(decoder);
    free(error->row);
    free(error->rgba);
    free(decoder);
    free(error);
    return status;
}

static tmsize_t tiff_read(thandle_t handle, void *buffer, tmsize_t size)
{
    TiffMemory *memory = (TiffMemory *)handle;
    uint32_t available, count;
    if (size < 0 || memory->position > memory->length)
        return (tmsize_t)-1;
    available = memory->length - memory->position;
    count = (uint64_t)size > available ? available : (uint32_t)size;
    if (count != 0u)
        memcpy(buffer, memory->bytes + memory->position, count);
    memory->position += count;
    return (tmsize_t)count;
}

static tmsize_t tiff_write(thandle_t handle, void *buffer, tmsize_t size)
{
    (void)handle;
    (void)buffer;
    (void)size;
    return (tmsize_t)-1;
}

static toff_t tiff_seek(thandle_t handle, toff_t offset, int whence)
{
    TiffMemory *memory = (TiffMemory *)handle;
    uint64_t base, position;
    if (whence == SEEK_SET)
        base = 0u;
    else if (whence == SEEK_CUR)
        base = memory->position;
    else if (whence == SEEK_END)
        base = memory->length;
    else
        return (toff_t)-1;
    if (base > memory->length || offset > (toff_t)(memory->length - base))
        return (toff_t)-1;
    position = base + offset;
    memory->position = (uint32_t)position;
    return (toff_t)position;
}

static int tiff_close(thandle_t handle)
{
    (void)handle;
    return 0;
}

static toff_t tiff_size(thandle_t handle)
{
    return (toff_t)((TiffMemory *)handle)->length;
}

static int tiff_map(thandle_t handle, void **base, toff_t *size)
{
    (void)handle;
    *base = 0;
    *size = 0u;
    return 0;
}

static void tiff_unmap(thandle_t handle, void *base, toff_t size)
{
    (void)handle;
    (void)base;
    (void)size;
}

static int tiff_silent_error(TIFF *tiff, void *user_data, const char *module,
                             const char *format, va_list arguments)
{
    (void)tiff;
    (void)user_data;
    (void)module;
    (void)format;
    (void)arguments;
    return 1;
}

static FontEngineStatus image_decode_tiff(const unsigned char *bytes, uint32_t byte_count,
                                             FontEngineImage *out_image)
{
    TiffMemory memory;
    TIFFOpenOptions *options;
    TIFF *tiff;
    uint32_t width = 0u, height = 0u, x, y;
    uint64_t pixel_count, image_bytes;
    uint32_t *raster;
    unsigned char *rgba;
    FontEngineStatus status = FONT_ENGINE_INVALID_FONT;
    memory.bytes = bytes;
    memory.length = byte_count;
    memory.position = 0u;
    options = TIFFOpenOptionsAlloc();
    if (options == 0)
        return FONT_ENGINE_OUT_OF_MEMORY;
    TIFFOpenOptionsSetMaxSingleMemAlloc(options, (tmsize_t)FE_IMAGE_MAX_BYTES);
    TIFFOpenOptionsSetMaxCumulatedMemAlloc(options, (tmsize_t)(FE_IMAGE_MAX_BYTES * 2u));
    TIFFOpenOptionsSetErrorHandlerExtR(options, tiff_silent_error, 0);
    TIFFOpenOptionsSetWarningHandlerExtR(options, tiff_silent_error, 0);
    tiff = TIFFClientOpenExt("sbix", "rm", (thandle_t)&memory,
                             tiff_read, tiff_write, tiff_seek, tiff_close, tiff_size,
                             tiff_map, tiff_unmap, options);
    TIFFOpenOptionsFree(options);
    if (tiff == 0)
        return status;
    if (!TIFFGetField(tiff, TIFFTAG_IMAGEWIDTH, &width) ||
        !TIFFGetField(tiff, TIFFTAG_IMAGELENGTH, &height) ||
        width == 0u || height == 0u || width > FE_IMAGE_MAX_DIMENSION ||
        height > FE_IMAGE_MAX_DIMENSION)
        goto done;
    pixel_count = (uint64_t)width * height;
    image_bytes = pixel_count * 4u;
    if (image_bytes > FE_IMAGE_MAX_BYTES || pixel_count > FE_IMAGE_MAX_BYTES / sizeof(uint32_t))
        goto done;
    raster = (uint32_t *)malloc((size_t)pixel_count * sizeof(uint32_t));
    rgba = (unsigned char *)malloc((size_t)image_bytes);
    if (raster == 0 || rgba == 0) {
        free(raster);
        free(rgba);
        status = FONT_ENGINE_OUT_OF_MEMORY;
        goto done;
    }
    if (!TIFFReadRGBAImageOriented(tiff, width, height, raster, ORIENTATION_TOPLEFT, 1)) {
        free(raster);
        free(rgba);
        goto done;
    }
    for (y = 0u; y < height; ++y) {
        for (x = 0u; x < width; ++x) {
            uint32_t pixel = raster[(size_t)y * width + x];
            unsigned char *destination = rgba + ((size_t)y * width + x) * 4u;
            destination[0] = TIFFGetR(pixel);
            destination[1] = TIFFGetG(pixel);
            destination[2] = TIFFGetB(pixel);
            destination[3] = TIFFGetA(pixel);
        }
    }
    free(raster);
    out_image->width = width;
    out_image->height = height;
    out_image->rgba = rgba;
    status = FONT_ENGINE_OK;
done:
    TIFFClose(tiff);
    return status;
}

FontEngineStatus font_engine_image_decode(uint32_t image_type,
                                                 const unsigned char *bytes,
                                                 uint32_t byte_count,
                                                 FontEngineImage *out_image)
{
    FontEngineStatus status;
    FontEnginePngImage png;
    if (bytes == 0 || out_image == 0 || byte_count == 0u || byte_count > FE_IMAGE_MAX_BYTES)
        return FONT_ENGINE_INVALID_ARGUMENT;
    memset(out_image, 0, sizeof(*out_image));
    if (image_type == FONT_ENGINE_IMAGE_PNG) {
        memset(&png, 0, sizeof(png));
        status = font_engine_png_decode(bytes, byte_count, &png);
        if (status != FONT_ENGINE_OK)
            return status;
        out_image->width = png.width;
        out_image->height = png.height;
        out_image->rgba = png.rgba;
        png.rgba = 0;
        font_engine_png_release(&png);
        return FONT_ENGINE_OK;
    }
    if (image_type == FONT_ENGINE_IMAGE_JPEG)
        return image_decode_jpeg(bytes, byte_count, out_image);
    if (image_type == FONT_ENGINE_IMAGE_TIFF)
        return image_decode_tiff(bytes, byte_count, out_image);
    return FONT_ENGINE_UNSUPPORTED;
}

void font_engine_image_release(FontEngineImage *image)
{
    image_clear(image);
}
