#define INCL_DOS
#define INCL_WIN
#define INCL_GPI
#include <os2.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "font_engine_host.h"
#include "gre.h"
#include "compositor.h"
#include "codepages.h"
int efs_render_reason;
LONG efs_render_em;
CHARBUNDLE efs_render_bundle;
#define DECLINE(reason) do { efs_render_reason=reason; return 0; } while(0)

/* A draw is declined before changing the display if it needs unsupported modes.
   OS/2's original renderer remains responsible for those calls. */
int efs_render_string(HDC dc,PPOINTL start,PRECTL rect,ULONG flags,LONG count,PCH text,PLONG advances,PVOID attrs,PVOID instance,ULONG function,EfsNativeStringFn native)
{
    /* Serialized by the hook's mutex; avoid consuming small application stacks. */
    static FONTMETRICS fm;
    static CHARBUNDLE cb,defaults;
    static POINTL positions[257],origins[256],check[2],targets[4];
    static FontEngineGlyphImageInfo info[256];
    static const unsigned char *coverage[256];
    static double raster_advances[256];
    static BITMAPINFOHEADER2 bitmap;
    LONG dmask,foreground,color;
    unsigned char *bits,*mask,*ink=0;
    int has_color=0;
    LONG i,x,y,stride,left,bottom,em,native_rc;
    LONG bx,by,right,top,width,height,index,pixel_count;
    double raster_em;
    unsigned int alpha;
    unsigned int code;
    unsigned long source_rgb;
    ULONG wanted=CBB_COLOR|CBB_BACK_COLOR|CBB_MIX_MODE|CBB_BACK_MIX_MODE|CBB_DIRECTION|CBB_ANGLE;
    EFS_CSP_INFO *explicit_attrs=(EFS_CSP_INFO *)attrs;
    efs_render_reason=0;
    if(count<=0 || count>256 || !text || (flags&(CHS_UNDERSCORE|CHS_STRIKEOUT))) DECLINE(1);
    for(i=0;i<count;++i) if((unsigned char)text[i]<32 || (unsigned char)text[i]==127) DECLINE(12);
    if((flags&CHS_OPAQUE) && (!rect || !native)) DECLINE(2);
    memset(&fm,0,sizeof(fm));
    if(!GreQueryFontAttributes(dc,&fm)) DECLINE(3);
    if(fm.usCodePage && fm.usCodePage!=850 && fm.usCodePage!=437) DECLINE(4);
    em=fm.lEmHeight;
    efs_render_em=em;
    if(em<6 || em>64) DECLINE(5);
    memset(&cb,0,sizeof(cb)); memset(&defaults,0,sizeof(defaults));
    if(!GreGetDefaultAttributes(dc,wanted,&defaults)) DECLINE(6);
    dmask=GreGetAttributes(dc,wanted,&cb);
    if(dmask==GPI_ALTERROR) DECLINE(7);
    if(dmask&CBB_COLOR) cb.lColor=defaults.lColor;
    if(dmask&CBB_BACK_COLOR) cb.lBackColor=defaults.lBackColor;
    if(dmask&CBB_MIX_MODE) cb.usMixMode=defaults.usMixMode;
    if(dmask&CBB_BACK_MIX_MODE) cb.usBackMixMode=defaults.usBackMixMode;
    if(dmask&CBB_DIRECTION) cb.usDirection=defaults.usDirection;
    if(dmask&CBB_ANGLE) cb.ptlAngle=defaults.ptlAngle;
    efs_render_bundle=cb;
    if(cb.usMixMode!=FM_OVERPAINT || (cb.usBackMixMode!=BM_LEAVEALONE && !(flags&CHS_OPAQUE)) || cb.usDirection!=CHDIRN_LEFTRIGHT || cb.ptlAngle.y) DECLINE(8);
    foreground=cb.lColor;
    if((flags&CHS_ATTR_INFO) && explicit_attrs && explicit_attrs->size>=sizeof(*explicit_attrs)) foreground=explicit_attrs->color;
    color=GreQueryRGBColor(dc,foreground);
    if(color<0) DECLINE(9);
    source_rgb=(unsigned long)color;
    if(!GreQueryCharPositions(dc,start,flags&(CHS_START_XY|CHS_VECTOR),count,text,advances,positions)) DECLINE(10);
    /* Only unscaled, axis-aligned desktop spaces. Keep transformed output native. */
    check[0]=positions[0]; check[1]=check[0]; check[1].x+=10; check[1].y+=10;
    if(!GreConvert(dc,check,2) || check[1].x-check[0].x!=10 || check[1].y-check[0].y!=10) DECLINE(11);
    raster_em=em;
    if(!efs_engine_select(dc,&fm,count,text)) DECLINE(24);
    efs_engine_begin_run();
    for(i=0;i<count;++i) {
        code=(unsigned char)text[i];
        code=fm.usCodePage==437?efs_cp437[code]:efs_cp850[code];
        if(!efs_engine_glyph(code,raster_em,source_rgb,&info[i],&coverage[i],&raster_advances[i])) DECLINE(13);
        if(info[i].pixel_format==FONT_ENGINE_PIXEL_RGBA8_COLOR) has_color=1;
        else if(info[i].pixel_format!=FONT_ENGINE_PIXEL_COVERAGE_A8) DECLINE(14);
        if(((info[i].width*3+3)&~3L)*info[i].height>65536) DECLINE(17);
    }
    for(i=0;i<count;++i) {
        origins[i]=positions[i];
    }
    left=bottom=0x7fffffffL; right=top=(-0x7fffffffL);
    for(i=0;i<count;++i) if(info[i].width && info[i].height) {
        bx=origins[i].x+info[i].bearing_x; by=origins[i].y+info[i].bearing_y-info[i].height;
        if(bx<left) left=bx;
        if(by<bottom) bottom=by;
        if(bx+info[i].width>right) right=bx+info[i].width;
        if(by+info[i].height>top) top=by+info[i].height;
    }
    if(left==0x7fffffffL) {
        if(!(flags&CHS_OPAQUE)) { if(!(flags&CHS_LEAVEPOS)) GreSetCurrentPosition(dc,&positions[count]); return 1; }
        DECLINE(20);
    }
    if((flags&CHS_CLIP) && rect) {
        if(left<rect->xLeft) left=rect->xLeft;
        if(bottom<rect->yBottom) bottom=rect->yBottom;
        if(right>rect->xRight+1) right=rect->xRight+1;
        if(top>rect->yTop+1) top=rect->yTop+1;
    }
    width=right-left; height=top-bottom;
    if(width<=0 || height<=0) DECLINE(20);
    if(width>8192 || height>256) DECLINE(21);
    pixel_count=width*height; stride=(width*3+3)&~3L;
    if(stride*height>2097152L) DECLINE(21);
    bits=malloc((size_t)(stride*height)); mask=calloc((size_t)pixel_count,has_color?4:1);
    if(mask && has_color) ink=mask+pixel_count;
    if(!bits || !mask) { if(bits) free(bits); if(mask) free(mask); DECLINE(15); }
    /* Combine coverage before touching the framebuffer. Reading back already
       blended glyph edges through an indexed color table loses their colors. */
    for(i=0;i<count;++i) {
        bx=origins[i].x+info[i].bearing_x-left;
        by=origins[i].y+info[i].bearing_y-info[i].height-bottom;
        for(y=0;y<info[i].height;++y) for(x=0;x<info[i].width;++x) {
            if(bx+x<0 || bx+x>=width || by+y<0 || by+y>=height) continue;
            index=(by+y)*width+bx+x;
            {
                const unsigned char *row=coverage[i]+(info[i].height-1-y)*info[i].stride;
                const unsigned char *rgba=info[i].pixel_format==FONT_ENGINE_PIXEL_RGBA8_COLOR?row+4*x:0;
                alpha=rgba?rgba[3]:row[x];
                if(ink && alpha) {
                    unsigned c,den=alpha*255+mask[index]*(255-alpha);
                    for(c=0;c<3;++c) {
                        unsigned src=rgba?rgba[2-c]:(source_rgb>>(8*c))&255;
                        unsigned char *dst=ink+3*index+c;
                        *dst=(unsigned char)((src*alpha*255+*dst*mask[index]*(255-alpha)+den/2)/den);
                    }
                }
            }
            mask[index]=(unsigned char)(alpha+mask[index]-(alpha*mask[index]+127)/255);
        }
    }
    if(function&EFS_FN_BOUNDS) {
        /* Desktop's first selected-label paint also collects alternate bounds.
           Preserve that native bookkeeping without painting its bitmap font or
           advancing the current position, then perform the grayscale draw. */
        native_rc=native(dc,start,rect,flags|CHS_LEAVEPOS,count,text,advances,attrs,instance,function&~0x00010000UL);
        if(native_rc==GPI_ERROR) { free(bits); free(mask); DECLINE(23); }
    }
    if(flags&CHS_OPAQUE) {
        /* Let the original driver paint the rectangle with its native attrs. */
        native_rc=native(dc,start,rect,(flags&~(CHS_VECTOR|CHS_UNDERSCORE|CHS_STRIKEOUT))|CHS_LEAVEPOS,0,(PCH)"",0,attrs,instance,function);
        if(native_rc<=0) { free(bits); free(mask); DECLINE(18); }
    }
    if(!efs_compose(dc,left,bottom,width,height,mask,ink,source_rgb,flags,bits)) { free(bits); free(mask); DECLINE(22); }
        memset(&bitmap,0,sizeof(bitmap)); bitmap.cbFix=sizeof(bitmap);
        bitmap.cx=width; bitmap.cy=height; bitmap.cPlanes=1; bitmap.cBitCount=24;
        targets[0].x=left; targets[0].y=bottom;
        targets[1].x=left+width-1; targets[1].y=bottom+height-1;
        targets[2].x=0; targets[2].y=0;
        targets[3].x=width; targets[3].y=height;
        if(GreDrawBits(dc,bits,&bitmap,targets)<=0) { free(bits); free(mask); DECLINE(19); }
    efs_compose_commit(dc,left,bottom,width,height);
    free(bits); free(mask);
    if(!(flags&CHS_LEAVEPOS)) GreSetCurrentPosition(dc,&positions[count]);
    return 1;
}
