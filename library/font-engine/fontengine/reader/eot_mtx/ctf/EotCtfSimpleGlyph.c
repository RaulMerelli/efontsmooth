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

enum EOTError decodeSimpleGlyph(int16_t numContours, struct Stream **streams, struct Stream *out,
                                int calculateBoundingBox, int16_t minX, int16_t minY, int16_t maxX,
                                int16_t maxY)
{
    struct Stream *in;
    enum StreamResult sResult;
    enum EOTError returnedStatus;
    unsigned boundingBoxLocation;
    unsigned totalPoints;
    unsigned i;
    uint16_t pointsInContour;
    uint8_t *flags;
    int16_t *xCoords;
    int16_t *yCoords;
    int32_t currX;
    int32_t currY;
    int32_t deltaX;
    int32_t deltaY;
    struct TripletEncoding enc;
    unsigned moreBytes;
    struct Stream coords;
    uint32_t dx;
    uint32_t dy;
    unsigned codeSizeLocation;
    uint16_t pushCount;
    enum EOTError result;
    uint16_t codeSize;
    unsigned unpackedCodeSize;
    uint8_t outFlags;
    int16_t x;
    int16_t y;
    unsigned currPos;
    unsigned endPos;

    if (numContours == 0)
        return EOT_SUCCESS;
    in = streams[0];
    returnedStatus = EOT_SUCCESS;
    RD2(BEWriteS16, out, numContours, sResult);
    if (calculateBoundingBox) {
        boundingBoxLocation = out->pos;
        sResult = seekRelativeThroughReserve(out, 4 * sizeof(int16_t));
        CHK_RD2(sResult);
        minX = INT16_MAX, minY = INT16_MAX, maxX = INT16_MIN, maxY = INT16_MIN;
    } else {
        RD2(BEWriteS16, out, minX, sResult);
        RD2(BEWriteS16, out, minY, sResult);
        RD2(BEWriteS16, out, maxX, sResult);
        RD2(BEWriteS16, out, maxY, sResult);
    }
    totalPoints = 0;
    for (i = 0; i < (unsigned)numContours; ++i) {
        if (i == 0) {
            totalPoints = 1;
        }
        RD2(read255UShort, in, &pointsInContour, sResult);
        /* The first value is an endpoint; subsequent values are counts.
         * TrueType endpoints and maxp.maxPoints must both fit in 16 bits. */
        if ((i != 0 && pointsInContour == 0) ||
            pointsInContour > 65535u - totalPoints)
            return EOT_CORRUPT_FILE;
        totalPoints += pointsInContour;
        RD2(BEWriteS16, out, totalPoints - 1, sResult);
    }
    flags = NULL;
    xCoords = NULL;
    yCoords = NULL;
    if (totalPoints != 0u) {
        flags = (uint8_t *)malloc(totalPoints * sizeof(uint8_t));
        xCoords = (int16_t *)malloc(totalPoints * sizeof(int16_t));
        yCoords = (int16_t *)malloc(totalPoints * sizeof(int16_t));
    }
    if (totalPoints != 0u && (!flags || !xCoords || !yCoords)) {
        returnedStatus = EOT_CANT_ALLOCATE_MEMORY;
        goto CLEANUP;
    }
    /* Read X-Y coordinates in shitty format described here:
     * W3C MTX triplet encoding: flags are followed by coordinates. */
    for (i = 0; i < totalPoints; ++i) {
        sResult = BEReadU8(in, &flags[i]);
        CHK_CN(sResult, EOT_CORRUPT_FILE);
    }
    currX = 0;
    currY = 0;
    for (i = 0; i < totalPoints; ++i) {
        enc = tripletEncodings[flags[i] & 0x7F];
        moreBytes = enc.byteCount - 1;
        if (in->pos + moreBytes > in->size) {
            returnedStatus = EOT_CORRUPT_FILE;
            goto CLEANUP;
        }
        coords = constructStream(in->buf + in->pos, moreBytes);
        sResult = readNBits(&coords, &dx, enc.xBits);
        CHK_CN(sResult, EOT_LOGIC_ERROR);
        sResult = readNBits(&coords, &dy, enc.yBits);
        CHK_CN(sResult, EOT_LOGIC_ERROR);
        if (coords.pos != coords.size || coords.bitPos != 0) {
            returnedStatus = EOT_LOGIC_ERROR;
            goto CLEANUP;
        }
        sResult = seekRelative(in, coords.size);
        CHK_CN(sResult, EOT_LOGIC_ERROR);
        deltaX = (int32_t)enc.xSign * (int32_t)(dx + enc.deltaX);
        deltaY = (int32_t)enc.ySign * (int32_t)(dy + enc.deltaY);
        if (deltaX < INT16_MIN || deltaX > INT16_MAX || deltaY < INT16_MIN || deltaY > INT16_MAX ||
            currX + deltaX < INT16_MIN || currX + deltaX > INT16_MAX ||
            currY + deltaY < INT16_MIN || currY + deltaY > INT16_MAX) {
            returnedStatus = EOT_CORRUPT_FILE;
            goto CLEANUP;
        }
        xCoords[i] = (int16_t)deltaX;
        yCoords[i] = (int16_t)deltaY;
        currX += deltaX;
        currY += deltaY;
        minX = i16min(minX, currX);
        maxX = i16max(maxX, currX);
        minY = i16min(minY, currY);
        maxY = i16max(maxY, currY);
    }
    /* Coordinates are known now, but we need to handle instructions before they
     * can be output. */
    /* advance past the code size output */
    codeSizeLocation = out->pos;
    sResult = seekRelativeThroughReserve(out, sizeof(uint16_t));
    CHK_CN(sResult, EOT_CORRUPT_FILE);
    /* decode the push instructions for the glyph */
    sResult = read255UShort(in, &pushCount);
    CHK_CN(sResult, EOT_CORRUPT_FILE);
    result = decodePushInstructions(streams[1], out, pushCount);
    if (result != EOT_SUCCESS && result < EOT_WARN) {
        returnedStatus = result;
        goto CLEANUP;
    }
    /* copy over the rest of the instructions for the glyph */
    sResult = read255UShort(in, &codeSize);
    CHK_CN(sResult, EOT_CORRUPT_FILE);
    sResult = streamCopy(streams[2], out, codeSize);
    CHK_CN(sResult, EOT_CORRUPT_FILE);
    /* the below will be zero if we didn't go through the if (numContours > 0)
     * block. */
    unpackedCodeSize = out->pos - (codeSizeLocation + sizeof(uint16_t));
    if (unpackedCodeSize > UINT16_MAX) {
        returnedStatus = EOT_CORRUPT_FILE;
        goto CLEANUP;
    }
    /* FIXME: Figure out if there is a huge savings from using the 'repeat' flag
     * and if so, use it. (but I kinda doubt there is.) */
    for (i = 0; i < totalPoints; ++i) {
        outFlags = _dsg_makeFlags(xCoords[i], yCoords[i], !(flags[i] & 0x80), i == 0);
        sResult = BEWriteU8(out, outFlags);
        CHK_CN(sResult, EOT_UNKNOWN_BUFFER_WRITE_ERROR);
    }
    for (i = 0; i < totalPoints; ++i) {
        x = xCoords[i];
        if (i == 0 || x != 0) {
            if (-256 < x && x < 0) {
                x *= -1;
            }
            if (0 <= x && x < 256) {
                sResult = BEWriteU8(out, (uint8_t)x);
            } else {
                sResult = BEWriteS16(out, x);
            }
            CHK_CN(sResult, EOT_UNKNOWN_BUFFER_WRITE_ERROR);
        }
    }
    for (i = 0; i < totalPoints; ++i) {
        y = yCoords[i];
        if (i == 0 || y != 0) {
            if (-256 < y && y < 0) {
                y *= -1;
            }
            if (0 <= y && y < 256) {
                sResult = BEWriteU8(out, (uint8_t)y);
            } else {
                sResult = BEWriteS16(out, y);
            }
            CHK_CN(sResult, EOT_UNKNOWN_BUFFER_WRITE_ERROR);
        }
    }
    currPos = out->pos;
    sResult = seekAbsoluteThroughReserve(out, codeSizeLocation);
    CHK_CN(sResult, EOT_CORRUPT_FILE);
    sResult = BEWriteU16(out, (uint16_t)unpackedCodeSize);
    CHK_CN(sResult, EOT_CORRUPT_FILE);
    sResult = seekAbsoluteThroughReserve(out, currPos);
    CHK_CN(sResult, EOT_CORRUPT_FILE);
    if (calculateBoundingBox) {
        endPos = out->pos;
        sResult = seekAbsoluteThroughReserve(out, boundingBoxLocation);
        CHK_CN(sResult, EOT_CORRUPT_FILE);
        sResult = BEWriteS16(out, minX);
        CHK_CN(sResult, EOT_CORRUPT_FILE);
        sResult = BEWriteS16(out, minY);
        CHK_CN(sResult, EOT_CORRUPT_FILE);
        sResult = BEWriteS16(out, maxX);
        CHK_CN(sResult, EOT_CORRUPT_FILE);
        sResult = BEWriteS16(out, maxY);
        CHK_CN(sResult, EOT_CORRUPT_FILE);
        sResult = seekAbsoluteThroughReserve(out, endPos);
        CHK_CN(sResult, EOT_CORRUPT_FILE);
    }
    returnedStatus = EOT_SUCCESS;
CLEANUP:
    free(flags);
    free(xCoords);
    free(yCoords);
    return returnedStatus;
}
