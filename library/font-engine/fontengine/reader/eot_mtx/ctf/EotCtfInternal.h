/* Copyright (c) 2013 Brennan T. Vincent.
 * This file is part of libeot, licensed under MPL 2.0.
 */
#ifndef FE_EOT_CTF_INTERNAL_H
#define FE_EOT_CTF_INTERNAL_H

#include <stdint.h>

#include "../util/stream.h"
#include "SFNTContainer.h"
#include "parseTTF.h"

enum StreamResult read255UShort(struct Stream *in, uint16_t *out);
enum StreamResult read255Short(struct Stream *in, int16_t *out);
enum EOTError decodePushInstructions(struct Stream *in, struct Stream *out, unsigned count);
uint8_t _dsg_makeFlags(int16_t x, int16_t y, int on_curve, int first_time);
enum EOTError decodeSimpleGlyph(int16_t contours, struct Stream **streams, struct Stream *out,
                                int calculate_bounds, int16_t min_x, int16_t min_y, int16_t max_x,
                                int16_t max_y);
enum EOTError decodeCompositeGlyph(struct Stream **streams, struct Stream *out);
enum EOTError decodeGlyph(struct Stream **streams, struct Stream *out);
enum EOTError populateGlyfAndLoca(struct SFNTTable *glyf, struct SFNTTable *loca,
                                  struct TTFheadData *head_data, struct TTFmaxpData *maxp_data,
                                  struct Stream **streams);

#endif
