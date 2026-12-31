/* Selected IBM Toolkit 4.5 PMDDIM definitions, using Watcom OS/2 types. */
#ifndef EFONTSMOOTH_GRE_H
#define EFONTSMOOTH_GRE_H
ULONG APIENTRY Gre32Entry4(ULONG,ULONG,ULONG,ULONG);
ULONG APIENTRY Gre32Entry5(ULONG,ULONG,ULONG,ULONG,ULONG);
ULONG APIENTRY Gre32Entry6(ULONG,ULONG,ULONG,ULONG,ULONG,ULONG);
ULONG APIENTRY Gre32Entry7(ULONG,ULONG,ULONG,ULONG,ULONG,ULONG,ULONG);
ULONG APIENTRY Gre32Entry9(ULONG,ULONG,ULONG,ULONG,ULONG,ULONG,ULONG,ULONG,ULONG);
#define GreGetPel(dc,point) ((LONG)Gre32Entry4(dc,(ULONG)point,0,0x6027))
#define GreQueryRGBColor(dc,col) ((LONG)Gre32Entry5(dc,0,col,0,0x60cb))
#define GreQueryFontAttributes(dc,fm) ((BOOL)Gre32Entry5(dc,sizeof(*fm),(ULONG)fm,0,0x4231))
#define GreGetAttributes(dc,mask,cb) ((LONG)Gre32Entry6(dc,PRIM_CHAR,mask,(ULONG)cb,0,0x4217))
#define GreGetDefaultAttributes(dc,mask,cb) ((BOOL)Gre32Entry6(dc,PRIM_CHAR,mask,(ULONG)cb,0,0x421b))
#define GreQueryCharPositions(dc,start,flags,count,text,adv,points) ((BOOL)Gre32Entry9(dc,(ULONG)start,flags,count,(ULONG)text,(ULONG)adv,(ULONG)points,0,0x5038))
/* Explicit world coordinates have documented inclusive target boundaries.
   This also avoids the driver's ambiguous default rectangle convention. */
#define GreDrawBits(dc,bits,info,pts) ((LONG)Gre32Entry9(dc,(ULONG)bits,(ULONG)info,4,(ULONG)pts,ROP_SRCCOPY,BBO_IGNORE|0x100,0,0x6022))
#define GreBitblt(target,source,pts) ((LONG)Gre32Entry9(target,source,4,(ULONG)pts,ROP_SRCCOPY,BBO_IGNORE|0x100,0,0,0x6026))
#define GreSetCurrentPosition(dc,point) ((BOOL)Gre32Entry4(dc,(ULONG)point,0,0x4018))
#define GreConvert(dc,points,count) ((BOOL)Gre32Entry7(dc,CVTC_WORLD,CVTC_DEVICE,(ULONG)points,count,0,0x4096))
#define CHS_START_XY 0x20
#define CHS_ATTR_INFO 0x40
#define EFS_FN_DRAW 0x00010000UL
#define EFS_FN_BOUNDS 0x00080000UL
#define EFS_FN_PAINT_ALLOWED (EFS_FN_DRAW|EFS_FN_BOUNDS|0x00400000UL)
#define GreDeviceBits(dc,out) ((BOOL)Gre32Entry6(dc,CAPS_COLOR_BITCOUNT,(ULONG)out,1,0,0x40d1))
typedef struct { LONG size; LONG color; LONG background; } EFS_CSP_INFO;
typedef LONG (APIENTRY *EfsNativeStringFn)(HDC,PPOINTL,PRECTL,ULONG,LONG,PCH,PLONG,PVOID,PVOID,ULONG);
int efs_render_string(HDC dc,PPOINTL start,PRECTL rect,ULONG flags,LONG count,PCH text,PLONG advances,PVOID attrs,PVOID instance,ULONG function,EfsNativeStringFn native);
extern int efs_render_reason;
extern LONG efs_render_em;
extern CHARBUNDLE efs_render_bundle;
#endif
