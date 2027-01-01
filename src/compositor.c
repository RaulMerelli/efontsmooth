/* Preserve the clean underlay of repeated OVERPAINT text, in actual RGB. */
#define INCL_DOS
#define INCL_WIN
#define INCL_GPI
#define INCL_DEV
#include <os2.h>
#include <stdlib.h>
#include <string.h>
#include "gre.h"
#include "compositor.h"

int efs_read_rgb(HDC dc,LONG left,LONG bottom,LONG width,LONG height,unsigned char *bits)
{
    HAB hab=WinQueryAnchorBlock(HWND_DESKTOP);
    HDC memory=0; HPS ps=0; HBITMAP bitmap=0,previous=HBM_ERROR;
    BITMAPINFO2 bmi; SIZEL size; POINTL points[4]; int ok=0;
    memset(&bmi,0,sizeof(bmi)); bmi.cbFix=sizeof(BITMAPINFOHEADER2);
    bmi.cx=width; bmi.cy=height; bmi.cPlanes=1; bmi.cBitCount=24;
    memory=DevOpenDC(hab,OD_MEMORY,"*",0,0,dc); if(!memory) goto done;
    size.cx=width; size.cy=height;
    ps=GpiCreatePS(hab,memory,&size,PU_PELS|GPIF_DEFAULT|GPIT_MICRO|GPIA_ASSOC); if(!ps) goto done;
    bitmap=GpiCreateBitmap(ps,(PBITMAPINFOHEADER2)&bmi,0,0,0); if(!bitmap) goto done;
    previous=GpiSetBitmap(ps,bitmap); if(previous==HBM_ERROR) goto done;
    points[0].x=0; points[0].y=0; points[1].x=width-1; points[1].y=height-1;
    points[2].x=left; points[2].y=bottom; points[3].x=left+width; points[3].y=bottom+height;
    if(GreBitblt(memory,dc,points)<=0) goto done;
    if(GpiQueryBitmapBits(ps,0,height,bits,&bmi)!=height) goto done;
    ok=1;
done:
    if(ps && previous!=HBM_ERROR) GpiSetBitmap(ps,previous);
    if(bitmap) GpiDeleteBitmap(bitmap);
    if(ps) GpiDestroyPS(ps); if(memory) DevCloseDC(memory);
    return ok;
}

#define STAMPS 256
#define CACHE_LIMIT (32UL*1024*1024)
typedef struct {
    HDC dc; LONG left,bottom,width,height; POINTL device;
    unsigned long age,bytes;
    unsigned char *mask,*base,*observed;
    int observed_valid;
} Stamp;
static Stamp stamps[STAMPS];
static Stamp *pending;
static unsigned long clock_tick,cache_bytes;
static void release_stamp(Stamp *s)
{
    cache_bytes-=s->bytes;
    free(s->mask); free(s->base); free(s->observed); memset(s,0,sizeof(*s));
}
static Stamp *oldest(void)
{
    unsigned i; Stamp *s=&stamps[0];
    for(i=0;i<STAMPS;++i) if(!stamps[i].bytes) return &stamps[i];
    for(i=1;i<STAMPS;++i) if(stamps[i].age<s->age) s=&stamps[i];
    return s;
}
static Stamp *oldest_used(void)
{
    unsigned i; Stamp *s=0;
    for(i=0;i<STAMPS;++i) if(stamps[i].bytes && (!s || stamps[i].age<s->age)) s=&stamps[i];
    return s;
}
int efs_compose(HDC dc,LONG left,LONG bottom,LONG width,LONG height,const unsigned char *mask,const unsigned char *ink,ULONG color,ULONG flags,unsigned char *bits)
{
    LONG stride=(width*3+3)&~3L,x,y,p,index,channel;
    unsigned i,alpha; unsigned long bytes=(unsigned long)stride*height,pels=(unsigned long)width*height,required=bytes*2+pels;
    Stamp *s=0,*victim,*same_place=0; POINTL device;
    pending=0;
    if(!efs_read_rgb(dc,left,bottom,width,height,bits)) return 0;
    device.x=left; device.y=bottom;
    if(!GreConvert(dc,&device,1)) return 0;
    for(i=0;i<STAMPS;++i) {
        Stamp *candidate=&stamps[i];
        if(candidate->bytes && candidate->dc==dc && candidate->left==left && candidate->bottom==bottom && candidate->width==width && candidate->height==height && candidate->device.x==device.x && candidate->device.y==device.y) {
            if(!memcmp(candidate->mask,mask,pels)) { s=candidate; break; }
            same_place=candidate;
        }
    }
    if(!s && required<=CACHE_LIMIT) {
        s=same_place?same_place:oldest(); release_stamp(s);
        while(cache_bytes+required>CACHE_LIMIT) { victim=oldest_used(); if(!victim) break; release_stamp(victim); }
        s->mask=malloc(pels); s->base=malloc(bytes); s->observed=malloc(bytes);
        if(!s->mask || !s->base || !s->observed) { release_stamp(s); s=0; }
        else {
            s->dc=dc; s->left=left; s->bottom=bottom; s->width=width; s->height=height; s->device=device;
            memcpy(s->mask,mask,pels); memcpy(s->base,bits,bytes); s->bytes=required; cache_bytes+=required;
        }
    }
    if(s) { s->age=++clock_tick; pending=s; }
    for(y=0;y<height;++y) for(x=0;x<width;++x) {
        index=y*stride+x*3; p=y*width+x; alpha=mask[p];
        if(s && (!(s->observed_valid) || (flags&CHS_OPAQUE) || memcmp(bits+index,s->observed+index,3))) memcpy(s->base+index,bits+index,3);
        for(channel=0;channel<3;++channel) {
            unsigned background=s?s->base[index+channel]:bits[index+channel];
            bits[index+channel]=(unsigned char)(( (ink?ink[p*3+channel]:((color>>(channel*8))&255))*alpha+background*(255-alpha)+127)/255);
        }
    }
    return 1;
}
void efs_compose_commit(HDC dc,LONG left,LONG bottom,LONG width,LONG height)
{
    if(pending) pending->observed_valid=efs_read_rgb(dc,left,bottom,width,height,pending->observed);
    pending=0;
}
