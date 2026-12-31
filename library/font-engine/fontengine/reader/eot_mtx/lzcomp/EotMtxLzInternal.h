/* Copyright (c) 2013 Brennan T. Vincent.
 * This file is part of libeot, licensed under MPL 2.0.
 */
#ifndef FE_EOT_MTX_LZ_INTERNAL_H
#define FE_EOT_MTX_LZ_INTERNAL_H

extern const long max_2Byte_Dist;
void SetDistRange(LZCOMP *state, long length);
long DecodeLength(LZCOMP *state, int symbol, long *distance_ranges);
long DecodeDistance2(LZCOMP *state, long distance_ranges);
void InitializeModel(LZCOMP *state, int compress);
unsigned char *Decode(LZCOMP *state, long *size);

#endif
