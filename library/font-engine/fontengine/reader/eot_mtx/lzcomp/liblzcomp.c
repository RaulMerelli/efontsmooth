/* Copyright (c) 2013 Brennan T. Vincent.
 * This file is part of libeot, licensed under MPL 2.0.
 */
#include <libeot/libeot.h>

#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

#include "../util/stream.h"
#include "AHUFF.H"
#include "ERRCODES.H"
#include "LZCOMP.H"
#include "MTXMEM.H"

#define EOT_MTX_MEMORY_ERROR 3305
#define EOT_MTX_MAX_OUTPUT (128UL * 1024UL * 1024UL)

enum EOTError unpackMtx(struct Stream *buffer, unsigned size, uint8_t **buffers_out, unsigned *sizes_out)
{
    enum EOTError status;
    enum StreamResult stream_status;
    MTX_MemHandler *memory;
    LZCOMP *decoder;
    uint8_t version_magic;
    uint32_t offsets[3];
    uint32_t copy_limit;
    uint32_t block_sizes[3];
    uint32_t index;
    unsigned cleanup_index;
    int jump_status;
    unsigned long total_decoded_size;

    if (buffer == NULL || buffer->buf == NULL || buffers_out == NULL || sizes_out == NULL ||
        size != buffer->size || size < 10u)
        return EOT_MTX_ERROR;
    for (index = 0u; index < 3u; ++index) {
        buffers_out[index] = NULL;
        sizes_out[index] = 0u;
    }
    total_decoded_size = 0UL;
    offsets[0] = 10u;
    memory = MTX_mem_Create(&malloc, &realloc, &free);
    if (memory == NULL)
        return EOT_CANT_ALLOCATE_MEMORY;
    jump_status = setjmp(memory->env);
    if (jump_status != 0) {
        status = jump_status == EOT_MTX_MEMORY_ERROR ? EOT_CANT_ALLOCATE_MEMORY : EOT_MTX_ERROR;
        goto CLEANUP;
    }
    stream_status = BEReadU8(buffer, &version_magic);
    if (stream_status != EOT_STREAM_OK)
        goto INVALID;
    stream_status = BEReadU24(buffer, &copy_limit);
    if (stream_status != EOT_STREAM_OK)
        goto INVALID;
    for (index = 1u; index < 3u; ++index) {
        stream_status = BEReadU24(buffer, &offsets[index]);
        if (stream_status != EOT_STREAM_OK)
            goto INVALID;
    }
    if (offsets[1] < offsets[0] || offsets[2] < offsets[1] || offsets[2] > size)
        goto INVALID;
    block_sizes[0] = offsets[1] - offsets[0];
    block_sizes[1] = offsets[2] - offsets[1];
    block_sizes[2] = size - offsets[2];
    (void)copy_limit;
    decoder = MTX_LZCOMP_Create1(memory);
    if (decoder == NULL)
        goto MEMORY_ERROR;
    for (index = 0u; index < 3u; ++index) {
        long decoded_size;
        uint8_t *decoded;
        if (block_sizes[index] == 0u)
            goto INVALID;
        decoded = MTX_LZCOMP_UnPackMemory(decoder, buffer->buf + offsets[index], (long)block_sizes[index],
                                          &decoded_size, version_magic);
        if (decoded == NULL || decoded_size < 0 || (unsigned long)decoded_size > EOT_MTX_MAX_OUTPUT ||
            total_decoded_size > EOT_MTX_MAX_OUTPUT - (unsigned long)decoded_size)
            goto INVALID;
        buffers_out[index] = (uint8_t *)malloc(decoded_size == 0 ? 1u : (size_t)decoded_size);
        if (buffers_out[index] == NULL)
            goto MEMORY_ERROR;
        memcpy(buffers_out[index], decoded, (size_t)decoded_size);
        sizes_out[index] = (unsigned)decoded_size;
        total_decoded_size += (unsigned long)decoded_size;
        MTX_mem_free(memory, decoded);
    }
    status = EOT_SUCCESS;
    goto CLEANUP;

INVALID:
    status = EOT_MTX_ERROR;
    goto CLEANUP;
MEMORY_ERROR:
    status = EOT_CANT_ALLOCATE_MEMORY;
CLEANUP:
    if (status != EOT_SUCCESS) {
        for (cleanup_index = 0u; cleanup_index < 3u; ++cleanup_index) {
            free(buffers_out[cleanup_index]);
            buffers_out[cleanup_index] = NULL;
            sizes_out[cleanup_index] = 0u;
        }
    }
    MTX_mem_Destroy(memory);
    return status;
}
