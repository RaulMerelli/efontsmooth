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

#define sizeof_hasnNodePtr 4

/*const long num_DistRanges = 6; */
/*const long dist_max   = ( dist_min + (1L << (dist_width*num_DistRanges)) - 1
 * ); */

/*const int DUP2          = 256 + (1L << len_width) * num_DistRanges; */
/*const int DUP4          = DUP2 + 1; */
/*const int DUP6          = DUP4 + 1; */
/*const int NUM_SYMS      = DUP6 + 1; */

const long max_2Byte_Dist = 512;

/* Sets the maximum number of distance ranges used, based on the <length>
 * parameter */
void SetDistRange(LZCOMP *t, long length)
{
    const long len_min = 2;
    const long len_min3 = 3;
    const long len_width = 3;

    const long bit_Range = 3 - 1; /* == len_width - 1 */

    const long dist_min = 1;
    const long dist_width = 3;
    t->num_DistRanges = 1;
    t->dist_max = (dist_min + (1L << (dist_width * t->num_DistRanges)) - 1);
    while (t->dist_max < length) {
        t->num_DistRanges++;
        t->dist_max = (dist_min + (1L << (dist_width * t->num_DistRanges)) - 1);
    }
    t->DUP2 = 256 + (1L << len_width) * t->num_DistRanges;
    t->DUP4 = t->DUP2 + 1;
    t->DUP6 = t->DUP4 + 1;

    t->NUM_SYMS = t->DUP6 + 1;
}

#ifdef COMPRESS_ON

/* Returns the number of distance ranges necessary to encode the <distance> */
#ifndef SLOWER
#define GetNumberofDistRanges(distance)                                                                      \
    ((MTX_AHUFF_BitsUsed((distance) - dist_min) + dist_width - 1) / dist_width)
#else
static long GetNumberofDistRanges(register long distance)
{
    register long distRanges, bitsNeeded;
    const long len_min = 2;
    const long len_min3 = 3;
    const long len_width = 3;

    const long bit_Range = 3 - 1; /* == len_width - 1 */

    const long dist_min = 1;
    const long dist_width = 3;

    assert(distance >= dist_min);
    bitsNeeded = MTX_AHUFF_BitsUsed(distance - dist_min);
/* 1,2,3.. */
#ifdef OLD
    distRanges = bitsNeeded / dist_width;
    if (distRanges * dist_width < bitsNeeded)
        distRanges++;
#endif /* OLD */
    distRanges = (bitsNeeded + dist_width - 1) / dist_width;
    assert(distRanges * dist_width >= bitsNeeded);
    assert((distRanges - 1) * dist_width < bitsNeeded);
    return distRanges; /******/
}
#endif /* SLOWER */
#endif /*COMPRESS_ON */

#ifdef COMPRESS_ON
/* Encodes the length <value> and the number of distance ranges used for this
 * distance */
static void EncodeLength(LZCOMP *t, long value, long distance, long numDistRanges)
{
    long i, bitsUsed, symbol;
    unsigned long mask = 1;
    const long len_min = 2;
    const long len_min3 = 3;
    const long len_width = 3;

    const long bit_Range = 3 - 1; /* == len_width - 1 */

    const long dist_min = 1;
    const long dist_width = 3;

    if (distance >= max_2Byte_Dist) {
        value -= len_min3;
    } else {
        value -= len_min;
    }
    assert(value >= 0);
    assert(numDistRanges >= 1 && numDistRanges <= t->num_DistRanges);
    bitsUsed = MTX_AHUFF_BitsUsed(value);
    assert(bit_Range == len_width - 1);

    /* for ( i = 0; i < bitsUsed; ) i += bit_Range; */
    /* i = (bitsUsed + bit_Range-1)/bit_Range * bit_Range; */
    /* for ( i = bit_Range; i < bitsUsed; ) i += bit_Range; */
    for (i = bit_Range; bitsUsed > i;)
        i += bit_Range; /* fastest option ! */
    assert(bitsUsed <= i);
    mask = 1L << (i - 1);
    symbol = bitsUsed > bit_Range ? 2 : 0; /* set to 2 so we eliminate the first symbol <= 1 below */
    /* repeat bit_Range times, hard-wire so that we do not have to loop */
    assert(bit_Range == 2);
    /* 1 */
    if (value & mask)
        symbol |= 1;
    mask >>= 1;
    /* 2 */
    symbol <<= 1;
    if (value & mask)
        symbol |= 1;
    mask >>= 1;

    MTX_AHUFF_WriteSymbol(t->sym_ecoder, (short)(256 + symbol + (numDistRanges - 1) * (1L << len_width)));
    for (i = bitsUsed - bit_Range; i >= 1;) {
        symbol = i > bit_Range ? 2 : 0; /* set to 2 so we eliminate the first symbol <= 1 below */
        /* repeat bit_Range times, hard-wire so that we do not have to loop */
        assert(bit_Range == 2);
        /* 1 */
        if (value & mask)
            symbol |= 1;
        mask >>= 1;
        /* 2 */
        symbol <<= 1;
        if (value & mask)
            symbol |= 1;
        mask >>= 1;

        i -= bit_Range;
        MTX_AHUFF_WriteSymbol(t->len_ecoder, (short)symbol);
    }
}

/* Same as EncodeLength, except it only computes the cost */
static long EncodeLengthCost(LZCOMP *t, long value, long distance, long numDistRanges)
{
    long i, bitsUsed, symbol, count;
    unsigned long mask = 1;
    const long len_min = 2;
    const long len_min3 = 3;
    const long len_width = 3;

    const long bit_Range = 3 - 1; /* == len_width - 1 */

    const long dist_min = 1;
    const long dist_width = 3;

    if (distance >= max_2Byte_Dist) {
        value -= len_min3;
    } else {
        value -= len_min;
    }
    assert(value >= 0);
    assert(numDistRanges >= 1 && numDistRanges <= t->num_DistRanges);
    bitsUsed = MTX_AHUFF_BitsUsed(value);
    assert(bit_Range == len_width - 1);

    /* for ( i = 0; i < bitsUsed; ) i += bit_Range; */
    /* i = (bitsUsed + bit_Range-1)/bit_Range * bit_Range; */
    /* for ( i = bit_Range; i < bitsUsed; ) i += bit_Range; */
    for (i = bit_Range; bitsUsed > i;)
        i += bit_Range; /* fastest option ! */
    assert(bitsUsed <= i);
    mask = 1L << (i - 1);
    symbol = bitsUsed > bit_Range ? 2 : 0; /* set to 2 so we eliminate the first symbol <= 1 below */
    /* repeat bit_Range times, hard-wire so that we do not have to loop */
    assert(bit_Range == 2);
    /* 1 */
    if (value & mask)
        symbol |= 1;
    mask >>= 1;
    /* 2 */
    symbol <<= 1;
    if (value & mask)
        symbol |= 1;
    mask >>= 1;

    count = MTX_AHUFF_WriteSymbolCost(t->sym_ecoder,
                                      (short)(256 + symbol + (numDistRanges - 1) * (1L << len_width)));
    for (i = bitsUsed - bit_Range; i >= 1;) {
        symbol = i > bit_Range ? 2 : 0; /* set to 2 so we eliminate the first symbol <= 1 below */
        /* repeat bit_Range times, hard-wire so that we do not have to loop */
        assert(bit_Range == 2);
        /* 1 */
        if (value & mask)
            symbol |= 1;
        mask >>= 1;
        /* 2 */
        symbol <<= 1;
        if (value & mask)
            symbol |= 1;
        mask >>= 1;

        i -= bit_Range;
        count += MTX_AHUFF_WriteSymbolCost(t->len_ecoder, (short)symbol);
    }
    return count; /*****/
}

#endif /* COMPRESS_ON */

#ifdef DECOMPRESS_ON
/* Decodes the length, and also returns the number of distance ranges used for
 * the distance */
long DecodeLength(LZCOMP *t, int symbol, long *numDistRanges)
{
    unsigned long mask;
    long done, bits, firstTime = symbol >= 0, value = 0;
    const long len_min = 2;
    const long len_min3 = 3;
    const long len_width = 3;

    const long bit_Range = 3 - 1; /* == len_width - 1 */

    const long dist_min = 1;
    const long dist_width = 3;

    mask = 1L << bit_Range;
    do {
        if (firstTime) {
            bits = symbol - 256;
            firstTime = 0;
            assert(bits >= 0);
            /*assert( bits < 8 ); */
            *numDistRanges = (bits / (1L << len_width)) + 1;
            assert(*numDistRanges >= 1 && *numDistRanges <= t->num_DistRanges);
            bits = bits % (1L << len_width);
        } else {
            bits = MTX_AHUFF_ReadSymbol(t->len_ecoder);
        }
        done = (bits & mask) == 0;
        bits &= ~mask;
        value <<= bit_Range;
        value |= bits;
    } while (!done);

    value += len_min;

    return value; /******/
}
#endif /* DECOMPRESS_ON */

#ifdef COMPRESS_ON
/* Encodes the distance */
static void EncodeDistance2(LZCOMP *t, long value, long distRanges)
{
    register long i;
    const long len_min = 2;
    const long len_min3 = 3;
    const long len_width = 3;

    const long bit_Range = 3 - 1; /* == len_width - 1 */

    const long dist_min = 1;
    const long dist_width = 3;
    const long mask = (1L << dist_width) - 1;

    value -= dist_min;
    assert(value >= 0);
    assert(distRanges >= 1 && distRanges <= t->num_DistRanges);
    for (i = (distRanges - 1) * dist_width; i >= 0; i -= dist_width) {
        MTX_AHUFF_WriteSymbol(t->dist_ecoder, (short)((value >> i) & mask));
    }
}

/* Same as EncodeDistance2, except it only computes the cost */
static long EncodeDistance2Cost(LZCOMP *t, long value, long distRanges)
{
    register long i, count = 0;
    const long len_min = 2;
    const long len_min3 = 3;
    const long len_width = 3;

    const long bit_Range = 3 - 1; /* == len_width - 1 */

    const long dist_min = 1;
    const long dist_width = 3;
    const long mask = (1L << dist_width) - 1;

    value -= dist_min;
    assert(value >= 0);
    assert(distRanges >= 1 && distRanges <= t->num_DistRanges);
    for (i = (distRanges - 1) * dist_width; i >= 0; i -= dist_width) {
        count += MTX_AHUFF_WriteSymbolCost(t->dist_ecoder, (short)((value >> i) & mask));
    }
    return count;
}
#endif /*COMPRESS_ON */

#ifdef COMPRESS_ON

/* Frees all nodes from the hash */
static void FreeAllHashNodes(LZCOMP *t)
{
    register hasnNode *nextNodeBlock;
    const short hNodeAllocSize = 4095;

    while (t->nodeBlock != NULL) {
        nextNodeBlock = t->nodeBlock[hNodeAllocSize].next;
        MTX_mem_free(t->mem, t->nodeBlock);
        t->nodeBlock = nextNodeBlock;
    }
}

/* Returns a new hash node */
static hasnNode *GetNewHashNode(LZCOMP *t)
{
    register hasnNode *hNode;
    const short hNodeAllocSize = 4095;

    /* Try recycling first */
    if (t->freeList != NULL) {
        hNode = t->freeList;
        t->freeList = hNode->next;
    } else {
        if (t->nextFreeNodeIndex >= hNodeAllocSize) {
            register hasnNode *oldNodeBlock;

            oldNodeBlock = t->nodeBlock;
            t->nodeBlock = (hasnNode *)MTX_mem_malloc(t->mem, sizeof(hasnNode) * (hNodeAllocSize + 1));

            assert(t->nodeBlock != NULL);
            t->nodeBlock[hNodeAllocSize].next = oldNodeBlock;
            t->nextFreeNodeIndex = 0;
        }
        hNode = &t->nodeBlock[t->nextFreeNodeIndex++];
    }
    return hNode; /******/
}

/* Updates our model, for the byte pointed to by <index> */
static void UpdateModel(LZCOMP *t, long index)
{
    hasnNode *hNode;
    unsigned char c = t->ptr1[index];
    long pos;
    unsigned short prev_c;

    if (index > 0) {
        hNode = GetNewHashNode(t);

        prev_c = t->ptr1[index - 1];
        pos = (prev_c << 8) | c;

        hNode->index = index - 1;
        hNode->next = t->hashTable[pos];
        t->hashTable[pos] = hNode;
    }
}
#else
static void UpdateModel(LZCOMP *t, long index)
{
    ;
}
#endif /* COMPRESS_ON */

#ifdef DECOMPRESS_ON
/* Decodes the distance */
long DecodeDistance2(LZCOMP *t, long distRanges)
{
    long i, bits, value = 0;
    const long len_min = 2;
    const long len_min3 = 3;
    const long len_width = 3;

    const long bit_Range = 3 - 1; /* == len_width - 1 */

    const long dist_min = 1;
    const long dist_width = 3;

    /* for ( i = 0; i < distRanges; i++ ) */
    for (i = distRanges; i > 0; i--) {
        bits = MTX_AHUFF_ReadSymbol(t->dist_ecoder);
        value <<= dist_width;
        value |= bits;
    }
    value += dist_min;
    return value; /******/
}
#endif /* DECOMPRESS_ON */

/*
 * Initializes our hashTable and also pre-loads some data so that
 * there is a chance that bytes in the beginning of the file
 * might use copy items.
 * if compress is 1 then it initializes for compression, otherwise
 * it initializes only for decompression.
 */
void InitializeModel(LZCOMP *t, int compress)
{
    long i, j, k;
    const long preLoadSize = 2 * 32 * 96 + 4 * 256;

#ifdef COMPRESS_ON
    if (compress) {
        unsigned long hashSize;
        /*t->hashTable         = new hasnNode * [ 0x10000 ]; assert( t->hashTable
        != NULL ); t->hashTable         = (hasnNode **)MTX_mem_malloc( t->mem,
        sizeof(hasnNode *) * 0x10000 ); */
        hashSize = (unsigned long)sizeof_hasnNodePtr * 0x10000;
        t->hashTable = (hasnNode **)MTX_mem_malloc(t->mem, hashSize);
        for (i = 0; i < 0x10000; i++) {
            t->hashTable[i] = NULL;
        }
    }
#endif
    i = 0;
    assert(preLoadSize > 0);

    if (compress) {
        for (k = 0; k < 32; k++) {
            for (j = 0; j < 96; j++) {
                t->ptr1[i] = (unsigned char)k;
                UpdateModel(t, i++);
                t->ptr1[i] = (unsigned char)j;
                UpdateModel(t, i++);
            }
        }
        j = 0;
        while (i < preLoadSize && j < 256) {
            t->ptr1[i] = (unsigned char)j;
            UpdateModel(t, i++);
            t->ptr1[i] = (unsigned char)j;
            UpdateModel(t, i++);
            t->ptr1[i] = (unsigned char)j;
            UpdateModel(t, i++);
            t->ptr1[i] = (unsigned char)j;
            UpdateModel(t, i++);
            j++;
        }
    } else {
        for (k = 0; k < 32; k++) {
            for (j = 0; j < 96; j++) {
                t->ptr1[i++] = (unsigned char)k;
                t->ptr1[i++] = (unsigned char)j;
            }
        }
        j = 0;
        while (i < preLoadSize && j < 256) {
            t->ptr1[i++] = (unsigned char)j;
            t->ptr1[i++] = (unsigned char)j;
            t->ptr1[i++] = (unsigned char)j;
            t->ptr1[i++] = (unsigned char)j;
            j++;
        }
    }
    assert(j == 256);
    assert(i == preLoadSize);
}
