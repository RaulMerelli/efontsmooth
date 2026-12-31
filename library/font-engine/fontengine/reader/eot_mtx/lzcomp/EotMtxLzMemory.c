/****************************************************************************************/
/*                                      LZCOMP.C */
/****************************************************************************************/
#ifdef _WINDOWS
#include <windows.h>
#endif
#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "AHUFF.H"
#include "BITIO.H"
#include "ERRCODES.H"
#include "LZCOMP.H"
#include "EotMtxLzInternal.h"

#define sizeof_hasnNodePtr 4

/*const long num_DistRanges = 6; */
/*const long dist_max   = ( dist_min + (1L << (dist_width*num_DistRanges)) - 1
 * ); */

/*const int DUP2          = 256 + (1L << len_width) * num_DistRanges; */
/*const int DUP4          = DUP2 + 1; */
/*const int DUP6          = DUP4 + 1; */
/*const int NUM_SYMS      = DUP6 + 1; */

#ifdef DECOMPRESS_ON
/* Call this method to un-compress memory */
unsigned char *MTX_LZCOMP_UnPackMemory(register LZCOMP *t, void *dataIn, long dataInSize, long *sizeOut,
                                       unsigned char version)
{
    long maxOutSize;
    unsigned char *dataOut;
    const long len_width = 3;
    const long dist_width = 3;
    const long preLoadSize = 2 * 32 * 96 + 4 * 256;

    assert(dataIn != NULL);

    /* DeAllocate Memory */
    if (t->ptr1 != NULL) {
        MTX_mem_free(t->mem, t->ptr1);
    }
    t->ptr1 = NULL;
    t->rlComp = MTX_RUNLENGTHCOMP_Create(t->mem);

    t->bitIn = MTX_BITIO_Create(t->mem, dataIn, dataInSize, 'r');
    assert(t->bitIn != NULL);
    if (version == 1) { /* 5-Aug-96 awr */
        t->usingRunLength = 0;
    } else {
        t->usingRunLength = MTX_BITIO_input_bit(t->bitIn);
    }

    t->dist_ecoder = MTX_AHUFF_Create(t->mem, t->bitIn, (short)(1L << dist_width));
    assert(t->dist_ecoder != NULL);
    t->len_ecoder = MTX_AHUFF_Create(t->mem, t->bitIn, (short)(1L << len_width));
    assert(t->len_ecoder != NULL);

    t->out_len = MTX_BITIO_ReadValue(t->bitIn, 24);
    SetDistRange(t, t->out_len); /* Sets t->NUM_SYMS */
    /* Allocate Memory, but never more than t->maxCopyDistance bytes */
    maxOutSize = t->out_len + preLoadSize;
    t->ptr1 = (unsigned char *)MTX_mem_malloc(
        t->mem, sizeof(unsigned char) * (t->maxCopyDistance < maxOutSize ? t->ptr1_IsSizeLimited = 1,
                                         t->maxCopyDistance              : maxOutSize));

    t->sym_ecoder = MTX_AHUFF_Create(t->mem, t->bitIn, (short)t->NUM_SYMS);

    assert(t->sym_ecoder != NULL);
    dataOut = Decode(t, sizeOut); /* Do the work ! */

    MTX_AHUFF_Destroy(t->dist_ecoder);
    t->dist_ecoder = NULL;
    MTX_AHUFF_Destroy(t->len_ecoder);
    t->len_ecoder = NULL;
    MTX_AHUFF_Destroy(t->sym_ecoder);
    t->sym_ecoder = NULL;

    MTX_BITIO_Destroy(t->bitIn);
    t->bitIn = NULL;
    MTX_RUNLENGTHCOMP_Destroy(t->rlComp);
    t->rlComp = NULL;

    assert(t->usingRunLength || *sizeOut < maxOutSize);

#ifdef VERBOSE
    /*cout << "Wrote " << *sizeOut << " Bytes to file <" << outName << ">" <<
     * endl; */
    printf("Wrote %ld Bytes to file <%s>\n", (long)*sizeOut, outName);
#endif
    return dataOut; /******/
}

#endif /* DECOMPRESS_ON */

/* Constructor */
LZCOMP *MTX_LZCOMP_Create1(MTX_MemHandler *mem)
{
    const short hNodeAllocSize = 4095;
    LZCOMP *t = (LZCOMP *)MTX_mem_malloc(mem, sizeof(LZCOMP));
    t->mem = mem;

    t->ptr1 = NULL;
    t->maxCopyDistance = 0x7fffffff;
    t->ptr1_IsSizeLimited = 0;
#ifdef COMPRESS_ON
    t->freeList = NULL;
    t->hashTable = NULL;
    t->nodeBlock = NULL;
    t->nextFreeNodeIndex = hNodeAllocSize;
#endif
    return t; /*****/
}

LZCOMP *MTX_LZCOMP_Create2(MTX_MemHandler *mem, long maxCopyDistance)
{
    const long preLoadSize = 2 * 32 * 96 + 4 * 256;
    const short hNodeAllocSize = 4095;
    LZCOMP *t = (LZCOMP *)MTX_mem_malloc(mem, sizeof(LZCOMP));
    t->mem = mem;

    t->ptr1 = NULL;
    t->maxCopyDistance = maxCopyDistance;
    if (t->maxCopyDistance < (preLoadSize + 64))
        t->maxCopyDistance = preLoadSize + 64;
    t->ptr1_IsSizeLimited = 0;
#ifdef COMPRESS_ON
    t->freeList = NULL;
    t->hashTable = NULL;
    t->nodeBlock = NULL;
    t->nextFreeNodeIndex = hNodeAllocSize;
#endif
    return t; /*****/
}

/* Deconstructor */
void MTX_LZCOMP_Destroy(LZCOMP *t)
{
    MTX_mem_free(t->mem, t->ptr1);
#ifdef COMPRESS_ON
    FreeAllHashNodes(t);
    MTX_mem_free(t->mem, t->hashTable);
#endif
    MTX_mem_free(t->mem, t);
}
const unsigned char initialState = 100;
const unsigned char normalState = 0;
const unsigned char seenEscapeState = 1;
const unsigned char needByteState = 2;

#ifdef DECOMPRESS_ON

/* Use this method to decompress the data transparantly */
/* as it goes to the memory. */
void MTX_RUNLENGTHCOMP_SaveBytes(register RUNLENGTHCOMP *t, unsigned char value, unsigned char **dataOutRef,
                                 long *dataOutSizeRef, long *indexRef)
{
    register unsigned char *dataOut = *dataOutRef;
    register long dataOutSize = *dataOutSizeRef;
    register long index = *indexRef;

    if (t->state == normalState) {
        if (value == t->escape) {
            t->state = seenEscapeState;
        } else {
            assert(index <= dataOutSize);
            if (index >= dataOutSize) {
                dataOutSize += dataOutSize >> 1; /* Allocate in exponentially increasing steps */
                dataOut = (unsigned char *)MTX_mem_realloc(t->mem, dataOut, dataOutSize);
            }
            dataOut[index++] = value;
        }
    } else if (t->state == seenEscapeState) {
        if ((t->count = value) == 0) {
            assert(index <= dataOutSize);
            if (index >= dataOutSize) {
                dataOutSize += dataOutSize >> 1; /* Allocate in exponentially increasing steps */
                dataOut = (unsigned char *)MTX_mem_realloc(t->mem, dataOut, dataOutSize);
            }
            dataOut[index++] = t->escape;
            t->state = normalState;
        } else {
            t->state = needByteState;
        }
    } else if (t->state == needByteState) {
        register int i;

        if (index + (long)t->count > dataOutSize) {
            dataOutSize =
                index + (long)t->count + (dataOutSize >> 1); /* Allocate in exponentially increasing steps */
            dataOut = (unsigned char *)MTX_mem_realloc(t->mem, dataOut, dataOutSize);
        }
        /* for ( i = 0; i < t->count; i++ ) */
        for (i = t->count; i > 0; i--) {
            dataOut[index++] = value;
        }
        assert(index <= dataOutSize);
        t->state = normalState;
    } else {
        assert(t->state == initialState);
        t->escape = value;
        t->state = normalState;
    }
    *dataOutRef = dataOut;
    *dataOutSizeRef = dataOutSize;
    *indexRef = index;
}

#endif /* DECOMPRESS_ON */

/* Constructor */
RUNLENGTHCOMP *MTX_RUNLENGTHCOMP_Create(MTX_MemHandler *mem)
{
    RUNLENGTHCOMP *t = (RUNLENGTHCOMP *)MTX_mem_malloc(mem, sizeof(RUNLENGTHCOMP));
    t->mem = mem;
    t->state = initialState; /* Initialize */
    return t;                /*****/
}

/* Deconstructor */
void MTX_RUNLENGTHCOMP_Destroy(RUNLENGTHCOMP *t)
{
    MTX_mem_free(t->mem, t);
}
