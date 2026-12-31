/* eFontSmooth: minimal OS/2 IFI 2.1 wire contract.
 * Layout and entry order follow IBM Intelligent Font Interface release 10.2.
 * These declarations are independent of any third-party driver implementation.
 */
#ifndef EFS_IFI_CONTRACT_H
#define EFS_IFI_CONTRACT_H
#define INCL_DOS
#include <os2.h>
typedef struct { LONG x,y; } EfsIfiPoint;
typedef struct { LONG xx,yx,xy,yy; } EfsIfiMatrix;
typedef struct { ULONG cb,flags; SIZEL ppm; EfsIfiPoint spot; EfsIfiMatrix matrix; } EfsIfiContextInfo;
typedef struct { ULONG cb,query,glyph; BYTE *buffer; ULONG length,flags; } EfsIfiCharAttr;
typedef struct { SIZEL extent; ULONG ascent; EfsIfiPoint origin; } EfsIfiBitmapMetrics;
typedef struct { LONG a; ULONG b; LONG c; } EfsIfiAbc;
#pragma pack(push,1)
typedef struct {
 char family[32],face[32],glyphlist[16]; USHORT registry;
 LONG emHeight,xHeight,maxAsc,maxDesc,lowerAsc,lowerDesc,internalLeading,externalLeading;
 LONG averageWidth,maxAdvance,emAdvance,baselineExtent;
 LONG slope,inlineDirection,rotation; USHORT weight,width;
 LONG emX,emY; ULONG first,last,defaultGlyph,breakGlyph;
 USHORT nominalSize,minSize,maxSize,type,definition,selection,capabilities;
 LONG subXSize,subYSize,subXOffset,subYOffset,superXSize,superYSize,superXOffset,superYOffset;
 LONG underlineSize,underlinePosition,strikeSize,strikePosition;
 SHORT kerningPairs; ULONG fontClass,metricsLength; BYTE panose[12];
} EfsIfiMetrics;
#pragma pack(pop)
typedef struct {
 void *(APIENTRY *load)(PSZ);
 LONG (APIENTRY *faces)(void *,EfsIfiMetrics *,ULONG,ULONG,ULONG);
 LONG (APIENTRY *unload)(void *);
 void *(APIENTRY *open)(void *,ULONG);
 LONG (APIENTRY *set)(void *,EfsIfiContextInfo *);
 LONG (APIENTRY *close)(void *);
 LONG (APIENTRY *faceAttr)(void *,ULONG,BYTE *,ULONG,ULONG *,ULONG);
 LONG (APIENTRY *charAttr)(void *,EfsIfiCharAttr *,EfsIfiBitmapMetrics *);
 LONG (APIENTRY *claim)(PSZ);
 LONG (APIENTRY *convert)(PSZ,PSZ,PSZ);
 LONG (APIENTRY *fullFaces)(void *,void *,ULONG *,ULONG *,ULONG);
} EfsIfiDispatch;
typedef struct {
 ULONG length; char signature[16],technology[40]; ULONG version,capabilities;
 EfsIfiDispatch *dispatch;
} EfsIfiHeader;
#endif
