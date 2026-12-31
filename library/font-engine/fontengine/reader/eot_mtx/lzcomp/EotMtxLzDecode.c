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
/* This method does the de-compression work */
/* There is potential to save some memory in the future by uniting */
/* dataOut and ptr1 only when the run length encoding is not used. */
unsigned char *Decode(register LZCOMP *t, long *size)
{
    register int symbol;
    long j, length, distance, start, pos = 0;
    long numDistRanges;
    register unsigned char *ptr1;
    register unsigned char value;
    register int usingRunLength = t->usingRunLength;
    long dataOutSize, index = 0;
    unsigned char *dataOut;
    const long preLoadSize = 2 * 32 * 96 + 4 * 256;

    dataOut = (unsigned char *)MTX_mem_malloc(t->mem, dataOutSize = t->out_len);

    InitializeModel(t, 0);
    if (!t->ptr1_IsSizeLimited) {
        ptr1 = (unsigned char *)t->ptr1 + preLoadSize;
        for (pos = 0; pos < t->out_len;) {
            symbol = MTX_AHUFF_ReadSymbol(t->sym_ecoder);
            if (symbol < 256) {
                /* Literal item */
                value = (unsigned char)symbol;
            } else if (symbol == t->DUP2) {
                /* One byte copy item */
                value = ptr1[pos - 2];
            } else if (symbol == t->DUP4) {
                /* One byte copy item */
                value = ptr1[pos - 4];
            } else if (symbol == t->DUP6) {
                /* One byte copy item */
                value = ptr1[pos - 6];
            } else {
                /* Copy item */
                length = DecodeLength(t, symbol, &numDistRanges);
                distance = DecodeDistance2(t, numDistRanges);
                if (distance >= max_2Byte_Dist)
                    length++;
                start = pos - distance - length + 1;
                for (j = 0; j < length; j++) {
                    value = ptr1[start + j];
                    ptr1[pos++] = value;
                    if (usingRunLength) {
                        MTX_RUNLENGTHCOMP_SaveBytes(t->rlComp, value, &dataOut, &dataOutSize, &index);
                    } else {
                        assert(index <= dataOutSize);
                        if (index >= dataOutSize) {
                            dataOutSize += dataOutSize >> 1; /* Allocate in exponentially
                                                                increasing steps */
                            dataOut = (unsigned char *)MTX_mem_realloc(t->mem, dataOut, dataOutSize);
                        }
                        dataOut[index++] = value;
                        /*fputc( value, fpOut ); */
                    }
                }
                continue; /****** Do not fall through *****/
            }
            ptr1[pos++] = value;
            if (usingRunLength) {
                MTX_RUNLENGTHCOMP_SaveBytes(t->rlComp, value, &dataOut, &dataOutSize, &index);
            } else {
                assert(index <= dataOutSize);
                if (index >= dataOutSize) {
                    dataOutSize += dataOutSize >> 1; /* Allocate in exponentially increasing steps */
                    dataOut = (unsigned char *)MTX_mem_realloc(t->mem, dataOut, dataOutSize);
                }
                dataOut[index++] = value;
                /*fputc( value, fpOut ); */
            }
        }
    } else {
        long src, dst = preLoadSize; /* source and destination indeces */
        ptr1 = t->ptr1;
        assert(t->maxCopyDistance > preLoadSize);
        for (pos = 0; pos < t->out_len;) {
            symbol = MTX_AHUFF_ReadSymbol(t->sym_ecoder);
            if (symbol < 256) {
                /* Literal item */
                value = (unsigned char)symbol;
            } else if (symbol == t->DUP2) {
                /* One byte copy item */
                src = dst - 2;
                if (src < 0)
                    src = src + t->maxCopyDistance;
                value = ptr1[src];
            } else if (symbol == t->DUP4) {
                /* One byte copy item */
                src = dst - 4;
                if (src < 0)
                    src = src + t->maxCopyDistance;
                value = ptr1[src];
            } else if (symbol == t->DUP6) {
                /* One byte copy item */
                src = dst - 6;
                if (src < 0)
                    src = src + t->maxCopyDistance;
                value = ptr1[src];
            } else {
                /* Copy item */
                length = DecodeLength(t, symbol, &numDistRanges);
                distance = DecodeDistance2(t, numDistRanges);
                if (distance >= max_2Byte_Dist)
                    length++;
                start = dst - distance - length + 1;
                assert(distance + length - 1 <= t->maxCopyDistance);
                for (j = 0; j < length; j++) {
                    src = start + j;
                    if (src < 0)
                        src = src + t->maxCopyDistance;
                    value = ptr1[src];
                    ptr1[dst] = value;
                    dst = (dst + 1) % t->maxCopyDistance;
                    pos++;
                    if (usingRunLength) {
                        MTX_RUNLENGTHCOMP_SaveBytes(t->rlComp, value, &dataOut, &dataOutSize, &index);
                    } else {
                        assert(index <= dataOutSize);
                        if (index >= dataOutSize) {
                            dataOutSize += dataOutSize >> 1; /* Allocate in exponentially
                                                                increasing steps */
                            dataOut = (unsigned char *)MTX_mem_realloc(t->mem, dataOut, dataOutSize);
                        }
                        dataOut[index++] = value;
                        /*fputc( value, fpOut ); */
                    }
                }
                continue; /****** Do not fall through *****/
            }
            ptr1[dst] = value;
            dst = (dst + 1) % t->maxCopyDistance;
            pos++;
            if (usingRunLength) {
                MTX_RUNLENGTHCOMP_SaveBytes(t->rlComp, value, &dataOut, &dataOutSize, &index);
            } else {
                assert(index <= dataOutSize);
                if (index >= dataOutSize) {
                    dataOutSize += dataOutSize >> 1; /* Allocate in exponentially increasing steps */
                    dataOut = (unsigned char *)MTX_mem_realloc(t->mem, dataOut, dataOutSize);
                }
                dataOut[index++] = value;
                /*fputc( value, fpOut ); */
            }
        }
    }
    assert(pos == t->out_len);
    assert(t->usingRunLength || index == t->out_len);
    if (pos != t->out_len)
        longjmp(t->mem->env, ERR_LZCOMP_Decode_bounds);
    *size = index;
    assert(dataOutSize >= *size);
    if (t->usingRunLength) {
        dataOut =
            (unsigned char *)MTX_mem_realloc(t->mem, dataOut, *size); /* Free up some memory if possible */
    }
    return dataOut; /******/
}

#endif /*DECOMPRESS_ON */
