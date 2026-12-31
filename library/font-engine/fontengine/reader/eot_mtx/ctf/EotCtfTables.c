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
#include "EotCtfHdmx.h"
#include "EotCtfVdmx.h"

struct SFNTOffsetTable {
    uint32_t scalarType;
    uint16_t numTables;
    uint16_t searchRange;
    uint16_t entrySelector;
    uint16_t rangeShift;
};

enum StreamResult parseOffsetTable(struct Stream *s, struct SFNTOffsetTable *tbl)
{
    enum StreamResult res;
    RD(BEReadU32, s, &tbl->scalarType, res);
    RD(BEReadU16, s, &tbl->numTables, res);
    RD(BEReadU16, s, &tbl->searchRange, res);
    RD(BEReadU16, s, &tbl->entrySelector, res);
    RD(BEReadU16, s, &tbl->rangeShift, res);
    return EOT_STREAM_OK;
}
/*
enum EOTError populateHdmx(struct SFNTTable *hdmx, struct TTFmaxpData
*maxpData, struct TTFheadData *headData, struct TTFhmtxData *hmtxData, struct
Stream *s)
{
}*/

enum StreamResult _ucvt_rdVal(struct Stream *sIn, uint16_t *lastValue)
{
    uint8_t code, b2;
    enum StreamResult sResult;
    int16_t val;
    sResult = BEReadU8(sIn, &code);
    CHK_RD(sResult);
    if (code >= 248) {
        sResult = BEReadU8(sIn, &b2);
        CHK_RD(sResult);
        val = 238 * (code - 247) + b2;
    } else if (code >= 239) {
        sResult = BEReadU8(sIn, &b2);
        CHK_RD(sResult);
        val = -1 * (238 * (code - 239) + b2);
    } else if (code == 238) {
        sResult = BEReadS16(sIn, &val);
        CHK_RD(sResult);
    } else {
        val = code;
    }
    /* CVT deltas are added modulo 65536. */
    *lastValue = (uint16_t)((uint32_t)*lastValue + (uint16_t)val);
    return EOT_STREAM_OK;
}

enum EOTError unpackCVT(struct SFNTTable *out, struct Stream *sIn)
{
    enum StreamResult sResult;
    uint16_t tableLength;
    struct Stream sOut;
    uint16_t lastValue;
    unsigned i;

    sResult = seekAbsolute(sIn, out->offset);
    if (sResult != EOT_STREAM_OK) {
        return EOT_CORRUPT_FILE;
    }
    RD2(BEReadU16, sIn, &tableLength, sResult);
    sOut = constructStream(NULL, 0);
    sResult = reserve(&sOut, tableLength * sizeof(int16_t));
    CHK_RD2(sResult);
    lastValue = 0;
    for (i = 0; i < tableLength; ++i) {
        sResult = _ucvt_rdVal(sIn, &lastValue);
        if (sResult != EOT_STREAM_OK) {
            free(sOut.buf);
            return EOT_CORRUPT_FILE;
        }
        sResult = BEWriteU16(&sOut, lastValue);
        if (sResult != EOT_STREAM_OK) {
            free(sOut.buf);
            return EOT_LOGIC_ERROR;
        }
    }
    out->buf = sOut.buf;
    out->bufSize = sOut.size;
    return EOT_SUCCESS;
}

/* W3C MTX 255UShort encoding. */
enum StreamResult read255UShort(struct Stream *sIn, uint16_t *out)
{
    uint8_t code, val1;
    enum StreamResult sResult;
    RD(BEReadU8, sIn, &code, sResult);
    switch (code) {
    case 253:
        sResult = BEReadU16(sIn, out);
        return sResult;
    case 255:
        RD(BEReadU8, sIn, &val1, sResult);
        *out = 253 + val1;
        return EOT_STREAM_OK;
    case 254:
        RD(BEReadU8, sIn, &val1, sResult);
        *out = 506 + val1;
        return EOT_STREAM_OK;
    default:
        *out = code;
        return EOT_STREAM_OK;
    }
}

/* W3C MTX 255Short encoding. */
enum StreamResult read255Short(struct Stream *sIn, int16_t *out)
{
    uint8_t code;
    enum StreamResult sResult;
    int sign;
    uint8_t out8;

    sResult = BEReadU8(sIn, &code);
    CHK_RD(sResult);
    if (code == 253) {
        sResult = BEReadS16(sIn, out);
        return sResult;
    }
    sign = 1;
    if (code == 250) {
        sign = -1;
        sResult = BEReadU8(sIn, &code);
        CHK_RD(sResult);
    }
    switch (code) {
    case 255:
        sResult = BEReadU8(sIn, &out8);
        CHK_RD(sResult);
        *out = 250 + out8;
        break;
    case 254:
        sResult = BEReadU8(sIn, &out8);
        CHK_RD(sResult);
        *out = 250 * 2 + out8;
        break;
    default:
        *out = code;
    }
    *out *= sign;
    return EOT_STREAM_OK;
}

/* This enum and the following functions prefaced by _dpi_ should only be used
 * by the decodePushInstructions function */
enum _dpi_TypeRead {
    BYTE,
    SHORT
};

enum EOTError parseCTF(struct Stream **streams, struct SFNTContainer **out)
{
    enum EOTError result;
    struct SFNTOffsetTable offsetTable;
    enum StreamResult sResult;
    unsigned i;
    unsigned j;
    char tag[4];
    struct SFNTTable *tbl;
    struct SFNTTable *glyf;
    struct SFNTTable *loca;
    struct SFNTTable *maxp;
    struct SFNTTable *head;
    struct SFNTTable *hmtx;
    struct SFNTTable *hhea;
    struct SFNTTable *hdmx;
    struct SFNTTable *vdmx;
    int loadTable;
    struct TTFheadData headData;
    struct TTFmaxpData maxpData;

    *out = NULL;
    result = constructContainer(out);
    if (result != EOT_SUCCESS) {
        return result;
    }
    sResult = parseOffsetTable(streams[0], &offsetTable);
    if (sResult != EOT_STREAM_OK) {
        return EOT_CORRUPT_FILE;
    }
    result = reserveTables(*out, offsetTable.numTables);
    if (result != EOT_SUCCESS) {
        return result;
    }
    for (i = 0; i < offsetTable.numTables; ++i) {
        for (j = 0; j < 4; ++j) {
            RD2(BEReadChar, streams[0], tag + j, sResult);
        }
        result = addTable(*out, tag, &tbl);
        /* skip the checksum, which we are not using for now. */
        sResult = seekRelative(streams[0], 4);
        if (sResult != EOT_STREAM_OK) {
            return EOT_CORRUPT_FILE;
        }
        RD2(BEReadU32, streams[0], &tbl->offset, sResult);
        RD2(BEReadU32, streams[0], &tbl->bufSize, sResult);
    }
    glyf = NULL;
    loca = NULL;
    maxp = NULL;
    head = NULL;
    hmtx = NULL;
    hhea = NULL;
    hdmx = NULL;
    vdmx = NULL;
    for (i = 0; i < (*out)->numTables; ++i) {
        tbl = &((*out)->tables[i]);
        loadTable = 1;
        if (strncmp(tbl->tag, "loca", 4) == 0) {
            loca = tbl;
            loadTable = 0;
        } else if (strncmp(tbl->tag, "glyf", 4) == 0) {
            glyf = tbl;
            loadTable = 0;
        } else if (strncmp(tbl->tag, "maxp", 4) == 0) {
            maxp = tbl;
        } else if (strncmp(tbl->tag, "head", 4) == 0) {
            head = tbl;
        } else if (strncmp(tbl->tag, "hmtx", 4) == 0) {
            hmtx = tbl;
        } else if (strncmp(tbl->tag, "hhea", 4) == 0) {
            hhea = tbl;
        } else if (strncmp(tbl->tag, "hdmx", 4) == 0) {
            hdmx = tbl;
        } else if (strncmp(tbl->tag, "VDMX", 4) == 0) {
            vdmx = tbl;
        } else if (strncmp(tbl->tag, "cvt ", 4) == 0) {
            result = unpackCVT(tbl, streams[0]);
            if (result != EOT_SUCCESS) {
                return result;
            }
            loadTable = 0;
        }
        if (loadTable) {
            result = loadTableFromStream(tbl, streams[0]);
            if (result != EOT_SUCCESS) {
                return result;
            }
            if (strncmp(tbl->tag, "head", 4) == 0) {
                /* kill global checksum; we will be recalcultaing it later. */
                if (tbl->bufSize < 12) {
                    return EOT_MALFORMED_HEAD_TABLE;
                }
                for (j = 8; j < 12; ++j) {
                    tbl->buf[j] = 0;
                }
            }
        }
    }
    if (glyf && !loca) {
        result = addTable(*out, "loca", &loca);
        if (result != EOT_SUCCESS) {
            return result;
        }
        if (!loca) {
            return EOT_LOGIC_ERROR;
        }
    }
    if (!maxp) {
        return EOT_NO_MAXP_TABLE;
    }
    if (!head) {
        return EOT_NO_HEAD_TABLE;
    }
    if (!hmtx) {
        return EOT_NO_HMTX_TABLE;
    }
    result = TTFParseHead(head, &headData);
    if (result != EOT_SUCCESS) {
        return result;
    }
    result = TTFParseMaxp(maxp, &maxpData);
    if (result != EOT_SUCCESS) {
        return result;
    }
    if (hdmx != NULL) {
        if (hhea == NULL) {
            return EOT_CORRUPT_FILE;
        }
        result = fe_eot_ctf_unpack_hdmx(hdmx, head, &maxpData, hhea, hmtx);
        if (result != EOT_SUCCESS) {
            return result;
        }
    }
    if (vdmx != NULL) {
        result = fe_eot_ctf_unpack_vdmx(vdmx);
        if (result != EOT_SUCCESS) {
            return result;
        }
    }
    if (glyf) {
        result = populateGlyfAndLoca(glyf, loca, &headData, &maxpData, streams);
        if (result != EOT_SUCCESS) {
            return result;
        }
    }
    /* result = populateHdmx(hdmx, &maxpData, &headData, &hmtxData, streams[0]);
    if (result != EOT_SUCCESS)
    {
      return result;
    }
    */
    return EOT_SUCCESS;
}

/* vim:set shiftwidth=2 softtabstop=2 expandtab: */
