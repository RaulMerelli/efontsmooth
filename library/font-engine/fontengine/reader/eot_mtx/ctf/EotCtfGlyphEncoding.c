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

/* This enum and the following functions prefaced by _dpi_ should only be used
 * by the decodePushInstructions function */
enum _dpi_TypeRead {
    BYTE,
    SHORT
};

enum StreamResult _dpi_dump(struct Stream *out, enum _dpi_TypeRead *lastRead, unsigned *typeLastReadCount,
                            int16_t *data, unsigned *dataIndex)
{
    enum StreamResult sResult;
    unsigned i;
#define NPUSHB 0x40
#define NPUSHW 0x41
#define PUSHB 0xB0
#define PUSHW 0xB8
    if (*typeLastReadCount > 0) {
        /* write stuff out */
        if (*typeLastReadCount < 8) {
            uint8_t op = ((*lastRead == BYTE) ? PUSHB : PUSHW) | (uint8_t)(*typeLastReadCount - 1);
            sResult = BEWriteU8(out, op);
            CHK_RD(sResult);
        } else {
            uint8_t op = (*lastRead == BYTE) ? NPUSHB : NPUSHW;
            sResult = BEWriteU8(out, op);
            CHK_RD(sResult);
            sResult = BEWriteU8(out, (uint8_t)*typeLastReadCount);
            CHK_RD(sResult);
        }
        for (i = 0; i < *typeLastReadCount; ++i) {
            if (*lastRead == BYTE) {
                sResult = BEWriteU8(out, (uint8_t)(data[*dataIndex - *typeLastReadCount + i]));
                CHK_RD(sResult);
            } else {
                sResult = BEWriteS16(out, data[*dataIndex - *typeLastReadCount + i]);
                CHK_RD(sResult);
            }
        }
    }
    return EOT_STREAM_OK;
}

enum StreamResult _dpi_put(int16_t value, struct Stream *out, enum _dpi_TypeRead *lastRead,
                           unsigned *typeLastReadCount, int16_t *data, unsigned *dataIndex)
{
    enum StreamResult sResult;
    enum _dpi_TypeRead newType = (value >= 0 && value < 256) ? BYTE : SHORT;
    if (newType != *lastRead || *typeLastReadCount == 255) {
        sResult = _dpi_dump(out, lastRead, typeLastReadCount, data, dataIndex);
        if (sResult != EOT_STREAM_OK) {
            return sResult;
        }
        *lastRead = newType;
        *typeLastReadCount = 0;
    }
    data[(*dataIndex)++] = value;
    ++*typeLastReadCount;
    return EOT_STREAM_OK;
}

/* W3C MTX hop code encoding. */
enum EOTError decodePushInstructions(struct Stream *sIn, struct Stream *sOut, unsigned pushCount)
{
    enum StreamResult sResult;
    unsigned remaining = pushCount;
    enum _dpi_TypeRead typeLastRead = BYTE; /* doesn't actually matter what this is initialized to since it
                                               will just get reset with no effect if the first thing is a
                                               short */
    unsigned typeLastReadCount = 0;
    unsigned dataIndex = 0;
    int16_t *data;
    enum EOTError returnedStatus;
    if (pushCount == 0u)
        return EOT_SUCCESS;
    data = (int16_t *)malloc(sizeof(int16_t) * pushCount);
    if (!data) {
        return EOT_CANT_ALLOCATE_MEMORY;
    }
    while (remaining) {
        uint8_t code;
        int16_t val;
        int16_t prev;
        sResult = BEPeekU8(sIn, &code);
        CHK_CN(sResult, EOT_SECOND_STREAM_INCOMPLETE);
        switch (code) {
        case 0xFB:
            /* A B 0xFB C -> A B A C A */
            if (remaining < 3) {
                returnedStatus = EOT_CORRUPT_HOPCODE_DATA;
                goto CLEANUP;
            }
            remaining -= 3;
            if (dataIndex < 2) {
                returnedStatus = EOT_CORRUPT_HOPCODE_DATA;
                goto CLEANUP;
            }
            prev = data[dataIndex - 2];
            BEReadU8(sIn, &code);
            sResult = _dpi_put(prev, sOut, &typeLastRead, &typeLastReadCount, data, &dataIndex);
            CHK_CN(sResult, EOT_SECOND_STREAM_INCOMPLETE);
            sResult = read255Short(sIn, &val);
            CHK_CN(sResult, EOT_SECOND_STREAM_INCOMPLETE);
            sResult = _dpi_put(val, sOut, &typeLastRead, &typeLastReadCount, data, &dataIndex);
            CHK_CN(sResult, EOT_SECOND_STREAM_INCOMPLETE);
            sResult = _dpi_put(prev, sOut, &typeLastRead, &typeLastReadCount, data, &dataIndex);
            CHK_CN(sResult, EOT_SECOND_STREAM_INCOMPLETE);
            break;
        case 0xFC:
            /* A B 0xFB C D -> A B A C A D A */
            if (remaining < 5) {
                returnedStatus = EOT_CORRUPT_HOPCODE_DATA;
                goto CLEANUP;
            }
            remaining -= 5;
            if (dataIndex < 2) {
                returnedStatus = EOT_CORRUPT_HOPCODE_DATA;
                goto CLEANUP;
            }
            prev = data[dataIndex - 2];
            BEReadU8(sIn, &code);
            sResult = _dpi_put(prev, sOut, &typeLastRead, &typeLastReadCount, data, &dataIndex);
            CHK_CN(sResult, EOT_SECOND_STREAM_INCOMPLETE);
            sResult = read255Short(sIn, &val);
            CHK_CN(sResult, EOT_SECOND_STREAM_INCOMPLETE);
            sResult = _dpi_put(val, sOut, &typeLastRead, &typeLastReadCount, data, &dataIndex);
            CHK_CN(sResult, EOT_SECOND_STREAM_INCOMPLETE);
            sResult = _dpi_put(prev, sOut, &typeLastRead, &typeLastReadCount, data, &dataIndex);
            CHK_CN(sResult, EOT_SECOND_STREAM_INCOMPLETE);
            sResult = read255Short(sIn, &val);
            CHK_CN(sResult, EOT_SECOND_STREAM_INCOMPLETE);
            sResult = _dpi_put(val, sOut, &typeLastRead, &typeLastReadCount, data, &dataIndex);
            CHK_CN(sResult, EOT_SECOND_STREAM_INCOMPLETE);
            sResult = _dpi_put(prev, sOut, &typeLastRead, &typeLastReadCount, data, &dataIndex);
            CHK_CN(sResult, EOT_SECOND_STREAM_INCOMPLETE);
            break;
        default:
            sResult = read255Short(sIn, &val);
            CHK_CN(sResult, EOT_SECOND_STREAM_INCOMPLETE);
            sResult = _dpi_put(val, sOut, &typeLastRead, &typeLastReadCount, data, &dataIndex);
            --remaining;
            break;
        }
    }
    sResult = _dpi_dump(sOut, &typeLastRead, &typeLastReadCount, data, &dataIndex);
    CHK_CN(sResult, EOT_SECOND_STREAM_INCOMPLETE);
    returnedStatus = EOT_SUCCESS;
CLEANUP:
    free(data);
    return returnedStatus;
}

uint8_t _dsg_makeFlags(int16_t x, int16_t y, int onCurve, int firstTime)
{
    const uint8_t FLG_ON_CURVE = 0x01;
    const uint8_t FLG_X_SHORT = 0x02;
    const uint8_t FLG_Y_SHORT = 0x04;
    const uint8_t FLG_X_SAME = 0x10;
    const uint8_t FLG_Y_SAME = 0x20;
    uint8_t ret = 0;
    if (onCurve) {
        ret |= FLG_ON_CURVE;
    }
    if (!firstTime && (x == 0)) {
        ret |= FLG_X_SAME;
    } else {
        if (-256 < x && x < 0) {
            ret |= FLG_X_SHORT;
        } else if (0 <= x && x < 256) {
            ret |= FLG_X_SHORT;
            ret |= FLG_X_SAME; /* here means that X is positive. */
        }
    }
    if (!firstTime && (y == 0)) {
        ret |= FLG_Y_SAME;
    } else {
        if (-256 < y && y < 0) {
            ret |= FLG_Y_SHORT;
        } else if (0 <= y && y < 256) {
            ret |= FLG_Y_SHORT;
            ret |= FLG_Y_SAME; /* here means that Y is positive. */
        }
    }
    return ret;
}
