/* Copyright (c) 2013 Brennan T. Vincent.
 * This file is part of libeot, licensed under MPL 2.0.
 */
#include "MTXMEM.H"

#include <stdlib.h>
#include <string.h>

#define MTX_MEM_INITIAL_POINTERS 32L
#define MTX_MEM_LIMIT_BYTES (128UL * 1024UL * 1024UL)
#define MTX_MEM_ERROR 3305

static long find_pointer(MTX_MemHandler *handler, void *pointer)
{
    long index;
    for (index = 0; index < handler->mem_maxPointers; ++index) {
        if (handler->mem_pointers[index].pointermem == pointer)
            return index;
    }
    return -1;
}

static void record_pointer(MTX_MemHandler *handler, void *pointer, unsigned long size)
{
    long index;
    for (index = 0; index < handler->mem_maxPointers; ++index) {
        if (handler->mem_pointers[index].pointermem == NULL)
            break;
    }
    if (index == handler->mem_maxPointers) {
        long new_capacity = handler->mem_maxPointers * 2;
        mem_struct *new_pointers;
        if (new_capacity <= handler->mem_maxPointers)
            longjmp(handler->env, MTX_MEM_ERROR);
        new_pointers =
            (mem_struct *)realloc(handler->mem_pointers, (size_t)new_capacity * sizeof(mem_struct));
        if (new_pointers == NULL)
            longjmp(handler->env, MTX_MEM_ERROR);
        memset(new_pointers + handler->mem_maxPointers, 0,
               (size_t)(new_capacity - handler->mem_maxPointers) * sizeof(mem_struct));
        handler->mem_pointers = new_pointers;
        handler->mem_maxPointers = new_capacity;
    }
    handler->mem_pointers[index].pointermem = pointer;
    handler->mem_pointers[index].pointersize = (long)size;
    ++handler->mem_numPointers;
    handler->mem_bytes += size;
}

void *MTX_mem_malloc(MTX_MemHandler *handler, unsigned long size)
{
    void *pointer;
    if (handler == NULL)
        return NULL;
    if (size > handler->mem_maxBytes || handler->mem_bytes > handler->mem_maxBytes - size)
        longjmp(handler->env, MTX_MEM_ERROR);
    if (size == 0UL)
        size = 1UL;
    pointer = handler->malloc((size_t)size);
    if (pointer == NULL)
        longjmp(handler->env, MTX_MEM_ERROR);
    record_pointer(handler, pointer, size);
    return pointer;
}

void *MTX_mem_realloc(MTX_MemHandler *handler, void *pointer, unsigned long size)
{
    long index;
    unsigned long old_size;
    void *new_pointer;
    if (handler == NULL)
        return NULL;
    if (pointer == NULL)
        return MTX_mem_malloc(handler, size);
    if (size == 0UL) {
        MTX_mem_free(handler, pointer);
        return NULL;
    }
    index = find_pointer(handler, pointer);
    if (index < 0)
        longjmp(handler->env, MTX_MEM_ERROR);
    old_size = (unsigned long)handler->mem_pointers[index].pointersize;
    if (size > handler->mem_maxBytes || handler->mem_bytes - old_size > handler->mem_maxBytes - size)
        longjmp(handler->env, MTX_MEM_ERROR);
    new_pointer = handler->realloc(pointer, (size_t)size);
    if (new_pointer == NULL)
        longjmp(handler->env, MTX_MEM_ERROR);
    handler->mem_pointers[index].pointermem = new_pointer;
    handler->mem_pointers[index].pointersize = (long)size;
    handler->mem_bytes = handler->mem_bytes - old_size + size;
    return new_pointer;
}

void MTX_mem_free(MTX_MemHandler *handler, void *pointer)
{
    long index;
    if (handler == NULL || pointer == NULL)
        return;
    index = find_pointer(handler, pointer);
    if (index < 0)
        return;
    handler->free(pointer);
    handler->mem_bytes -= (unsigned long)handler->mem_pointers[index].pointersize;
    handler->mem_pointers[index].pointermem = NULL;
    handler->mem_pointers[index].pointersize = 0;
    --handler->mem_numPointers;
}

void MTX_mem_CloseMemory(MTX_MemHandler *handler)
{
    long index;
    if (handler == NULL)
        return;
    for (index = 0; index < handler->mem_maxPointers; ++index) {
        if (handler->mem_pointers[index].pointermem != NULL) {
            handler->free(handler->mem_pointers[index].pointermem);
            handler->mem_pointers[index].pointermem = NULL;
            handler->mem_pointers[index].pointersize = 0;
        }
    }
    handler->mem_numPointers = 0;
    handler->mem_bytes = 0UL;
}

void MTX_mem_FreeAllMemory(MTX_MemHandler *handler)
{
    MTX_mem_CloseMemory(handler);
}

MTX_MemHandler *MTX_mem_Create(MTX_MALLOCPTR malloc_function, MTX_REALLOCPTR realloc_function,
                               MTX_FREEPTR free_function)
{
    MTX_MemHandler *handler;
    if (malloc_function == NULL || realloc_function == NULL || free_function == NULL)
        return NULL;
    handler = (MTX_MemHandler *)malloc(sizeof(MTX_MemHandler));
    if (handler == NULL)
        return NULL;
    memset(handler, 0, sizeof(*handler));
    handler->mem_pointers = (mem_struct *)calloc((size_t)MTX_MEM_INITIAL_POINTERS, sizeof(mem_struct));
    if (handler->mem_pointers == NULL) {
        free(handler);
        return NULL;
    }
    handler->mem_maxPointers = MTX_MEM_INITIAL_POINTERS;
    handler->mem_maxBytes = MTX_MEM_LIMIT_BYTES;
    handler->malloc = malloc_function;
    handler->realloc = realloc_function;
    handler->free = free_function;
    return handler;
}

void MTX_mem_Destroy(MTX_MemHandler *handler)
{
    if (handler == NULL)
        return;
    MTX_mem_CloseMemory(handler);
    free(handler->mem_pointers);
    free(handler);
}
