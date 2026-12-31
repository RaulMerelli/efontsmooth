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

enum EOTError decodeCompositeGlyph(struct Stream **streams, struct Stream *out)
{
    const uint16_t FLG_ARGS_WORDS = 0x1, FLG_HAVE_SCALE = 0x8, FLG_MORE_COMPONENTS = 0x20,
                   FLG_HAVE_XY_SCALE = 0x40, FLG_HAVE_2_BY_2 = 0x80, FLG_HAVE_INSTR = 0x100;
    /* we don't need to interpret very much here, just the flags to know how much
     * to pass along into the output. */
    struct Stream *in = streams[0];
    int16_t minX, minY, maxX, maxY;
    enum StreamResult sResult;
    uint16_t flags;
    RD2(BEWriteS16, out, -1, sResult);

    RD2(BEReadS16, in, &minX, sResult);
    RD2(BEReadS16, in, &minY, sResult);
    RD2(BEReadS16, in, &maxX, sResult);
    RD2(BEReadS16, in, &maxY, sResult);
    RD2(BEWriteS16, out, minX, sResult);
    RD2(BEWriteS16, out, minY, sResult);
    RD2(BEWriteS16, out, maxX, sResult);
    RD2(BEWriteS16, out, maxY, sResult);
    do {
        unsigned argsLength;
        unsigned transformBytes;

        RD2(BEReadU16, in, &flags, sResult);
        RD2(BEWriteU16, out, flags, sResult);
        /* for glyph index */
        sResult = streamCopy(in, out, 2);
        CHK_RD2(sResult);
        argsLength = (flags & FLG_ARGS_WORDS) ? 4 : 2;
        sResult = streamCopy(in, out, argsLength);
        CHK_RD2(sResult);
        transformBytes = 0;
        if (flags & FLG_HAVE_2_BY_2) {
            transformBytes = 8;
        } else if (flags & FLG_HAVE_XY_SCALE) {
            transformBytes = 4;
        } else if (flags & FLG_HAVE_SCALE) {
            transformBytes = 2;
        }
        sResult = streamCopy(in, out, transformBytes);
        CHK_RD2(sResult);
    } while (flags & FLG_MORE_COMPONENTS);
    if (flags & FLG_HAVE_INSTR) {
        /*
        OpenType glyph table specification.
        uint16 numInstr
        */
        unsigned numInstr;
        unsigned numInstrLocation;
        uint16_t pushCount;
        enum EOTError result;
        uint16_t codeSize;
        unsigned currPos;

        numInstr = 0;
        numInstrLocation = out->pos;
        sResult = seekRelativeThroughReserve(out, sizeof(uint16_t));
        CHK_RD2(sResult);

        /* decode the push instructions for the glyph */
        sResult = read255UShort(in, &pushCount);
        CHK_RD2(sResult);
        result = decodePushInstructions(streams[1], out, pushCount);
        if (result != EOT_SUCCESS && result < EOT_WARN) {
            return result;
        }
        /* copy over the rest of the instructions for the glyph */
        sResult = read255UShort(in, &codeSize);
        CHK_RD2(sResult);
        sResult = streamCopy(streams[2], out, codeSize);
        CHK_RD2(sResult);

        numInstr = out->pos - (numInstrLocation + sizeof(uint16_t));
        if (numInstr > UINT16_MAX)
            return EOT_CORRUPT_FILE;
        currPos = out->pos;
        sResult = seekAbsoluteThroughReserve(out, numInstrLocation);
        CHK_RD2(sResult);
        RD2(BEWriteU16, out, (uint16_t)numInstr, sResult);
        sResult = seekAbsoluteThroughReserve(out, currPos);
        CHK_RD2(sResult);
    }
    return EOT_SUCCESS;
}

enum EOTError decodeGlyph(struct Stream **streams, struct Stream *out)
{
    struct Stream *in = streams[0];
    int16_t numContours, xMin = 0, yMin = 0, xMax = 0, yMax = 0;
    int calculateBoundingBox = 0;
    enum StreamResult sResult;
    enum EOTError result;

    RD2(BEReadS16, in, &numContours, sResult);
    if (numContours < 0) {
        if (numContours != -1)
            return EOT_CORRUPT_FILE;
        result = decodeCompositeGlyph(streams, out);
        if (result != EOT_SUCCESS && result < EOT_WARN) {
            return result;
        }
    } else {
        if (numContours == 0x7FFF) {
            /* Read real numContours and bounding box info. */
            RD2(BEReadS16, in, &numContours, sResult);
            if (numContours < 0 || numContours == 0x7fff)
                return EOT_CORRUPT_FILE;
            RD2(BEReadS16, in, &xMin, sResult);
            RD2(BEReadS16, in, &yMin, sResult);
            RD2(BEReadS16, in, &xMax, sResult);
            RD2(BEReadS16, in, &yMax, sResult);
        } else {
            /* otherwise, calculate bounding box info ourselves. */
            calculateBoundingBox = 1;
        }
        result = decodeSimpleGlyph(numContours, streams, out, calculateBoundingBox, xMin, yMin, xMax, yMax);
        if (result != EOT_SUCCESS && result < EOT_WARN) {
            return result;
        }
    }
    return EOT_SUCCESS;
}

/* Apple TrueType glyph reference and W3C MTX CTF glyph definition. */
