/* Copyright (c) 2013 Brennan T. Vincent <brennanv@email.arizona.edu>
 * This file is a part of libeot, which is licensed under the MPL license,
 * version 2.0. For full details, see the file LICENSE
 */

#include <libeot/libeot.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../triplet_encodings.h"
#include "../util/logging.h"
#include "../util/max.h"
#include "../util/stream.h"
#include "SFNTContainer.h"
#include "parseTTF.h"
#include "EotCtfInternal.h"

enum EOTError populateGlyfAndLoca(struct SFNTTable *glyf, struct SFNTTable *loca,
                                  struct TTFheadData *headData, struct TTFmaxpData *maxpData,
                                  struct Stream **streams)
{
    struct Stream *sCTF;
    enum StreamResult sResult;
    int overranAllocatedSpace;
    int notEnoughGlyphs;
    unsigned maxSimpleGlyphSize;
    unsigned maxCompoundGlyphSize;
    unsigned maxGlyphSize;
    unsigned maxTableSize;
    struct Stream sOut;
    struct Stream sLocaOut;
    int shortLoca;
    unsigned i;
    enum EOTError result;

    sCTF = streams[0];
    sResult = seekAbsolute(sCTF, glyf->offset);
    if (sResult != EOT_STREAM_OK) {
        return EOT_CORRUPT_FILE;
    }
    overranAllocatedSpace = 0;
    notEnoughGlyphs = 0;
    seekAbsolute(streams[1], 0);
    seekAbsolute(streams[2], 0);
    maxSimpleGlyphSize =
        10 + 2 * maxpData->maxContours + 2 + maxpData->maxSizeOfInstructions + maxpData->maxPoints * 5;
    maxCompoundGlyphSize = 26 + maxpData->maxSizeOfInstructions;
    maxGlyphSize = umax(maxSimpleGlyphSize, maxCompoundGlyphSize);
    maxTableSize = maxpData->numGlyphs * maxGlyphSize;
    sOut = constructStream(NULL, 0);
    reserve(&sOut, maxTableSize);
    sLocaOut = constructStream(NULL, 0);
    shortLoca = !(headData->indexToLocFormat);
    if (shortLoca) {
        reserve(&sLocaOut, 2 * (maxpData->numGlyphs + 1));
        BEWriteU16(&sLocaOut, 0);
    } else {
        reserve(&sLocaOut, 4 * (maxpData->numGlyphs + 1));
        BEWriteU32(&sLocaOut, 0);
    }
    for (i = 0; i < maxpData->numGlyphs; ++i) {
        /* Decode a glyph outline. */
        result = decodeGlyph(streams, &sOut);
        if (result != EOT_SUCCESS) {
            return result;
        }
        /* do padding */
        if (sOut.pos % 2) {
            BEWriteU8(&sOut, 0);
        }
        /* add an entry to the location table */
        if (shortLoca) {
            BEWriteU16(&sLocaOut, (uint16_t)(sOut.pos / 2));
        } else {
            BEWriteU32(&sLocaOut, sOut.pos);
        }
    }
    glyf->buf = sOut.buf;
    glyf->bufSize = sOut.size;
    loca->buf = sLocaOut.buf;
    loca->bufSize = sLocaOut.size;
    if (notEnoughGlyphs) {
        return EOT_WARN_NOT_ENOUGH_GLYPHS;
    }
    if (overranAllocatedSpace) {
        return EOT_WARN_NOT_ENOUGH_SPACE_RESERVED;
    }
    return EOT_SUCCESS;
}
