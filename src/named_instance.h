/* Named instances in uncompressed sfnt faces, shared by IFI and GRE. */
#ifndef EFS_NAMED_INSTANCE_H
#define EFS_NAMED_INSTANCE_H
#include "fontengine/abi/FontEngineAbi.h"
#include <string.h>
#include <stdlib.h>
#include "fontengine/reader/Woff1Reader.h"
#include "fontengine/reader/Woff2Reader.h"

#define EFS_INSTANCE_AXES 32
typedef struct {
    const unsigned char *axis, *instance, *names;
    unsigned axes, instances, axis_size, instance_size, names_size;
} EfsVariationDirectory;
typedef struct {
    unsigned count;
    FontEngineVariationAxis axis[EFS_INSTANCE_AXES];
} EfsCoordinates;

static unsigned efs_u16(const unsigned char *p) { return p[0]*256u+p[1]; }
static uint32_t efs_u32(const unsigned char *p) { return ((uint32_t)efs_u16(p)<<16)|efs_u16(p+2); }

static int efs_variation_records(const unsigned char *v,unsigned vs,EfsVariationDirectory *d)
{
    unsigned first;
    if(!v || vs<16 || efs_u32(v)!=65536 || d->names_size<6) return 0;
    first=efs_u16(v+4); d->axes=efs_u16(v+8); d->axis_size=efs_u16(v+10);
    d->instances=efs_u16(v+12); d->instance_size=efs_u16(v+14);
    if(first<16 || first>vs || !d->axes || d->axes>EFS_INSTANCE_AXES || d->axis_size<20 ||
       d->axes>(vs-first)/d->axis_size || d->instance_size<4+d->axes*4) return 0;
    d->axis=v+first; first+=d->axes*d->axis_size;
    d->instance=v+first;
    return d->instances<=(vs-first)/d->instance_size;
}
static int efs_sfnt_variations(const unsigned char *p,unsigned size,unsigned face,EfsVariationDirectory *d)
{
    unsigned i,base=0,offset,length,n;
    const unsigned char *v=0; unsigned vs=0;
    memset(d,0,sizeof(*d));
    if(size<12) return 0;
    if(!memcmp(p,"ttcf",4)) {
        if(face>=efs_u32(p+8) || face>=(size-12)/4) return 0;
        base=efs_u32(p+12+4*face);
    } else if(face) return 0;
    if(base>size-12 || (efs_u32(p+base)!=65536 && memcmp(p+base,"OTTO",4) && memcmp(p+base,"true",4))) return 0;
    n=efs_u16(p+base+4);
    if(n>(size-base-12)/16) return 0;
    for(i=0;i<n;++i) {
        const unsigned char *t=p+base+12+16*i;
        offset=efs_u32(t+8); length=efs_u32(t+12);
        if(offset>size || length>size-offset) return 0;
        if(!memcmp(t,"fvar",4)) { v=p+offset; vs=length; }
        if(!memcmp(t,"name",4)) { d->names=p+offset; d->names_size=length; }
    }
    return efs_variation_records(v,vs,d);
}
/* A web font's directory is borrowed until the caller releases decoded. */
static int efs_variations(const unsigned char *p,unsigned size,unsigned face,
                          EfsVariationDirectory *d,unsigned char **decoded)
{
    uint32_t length=0;
    *decoded=0;
    if(size<12) return 0;
    if(!memcmp(p,"wOFF",4)) {
        if(face || fe_woff1_decode(p,size,decoded,&length)!=FE_WOFF1_OK) return 0;
    } else if(!memcmp(p,"wOF2",4)) {
        if(fe_woff2_decode(p,size,decoded,face,&length)!=FE_WOFF2_OK) return 0;
    } else return efs_sfnt_variations(p,size,face,d);
    if(efs_sfnt_variations(*decoded,length,0,d)) return 1;
    free(*decoded); *decoded=0; return 0;
}
static int efs_instance(const EfsVariationDirectory *d,unsigned idx,const char *family,
                        char *full,unsigned cap,EfsCoordinates *coords)
{
    const unsigned char *item=d->instance+idx*d->instance_size,*name=d->names;
    unsigned i,j,n=efs_u16(name+2),base=efs_u16(name+4),prefix=strlen(family),best=0;
    int changed=0;
    if(prefix+2>=cap || n>(d->names_size-6)/12 || base>d->names_size) return 0;
    coords->count=d->axes;
    for(i=0;i<d->axes;++i) {
        const unsigned char *a=d->axis+i*d->axis_size;
        int32_t value=(int32_t)efs_u32(item+4+4*i);
        if(value<(int32_t)efs_u32(a+4) || value>(int32_t)efs_u32(a+12)) return 0;
        coords->axis[i].tag=efs_u32(a); coords->axis[i].value=value/65536.0;
        if(value!=(int32_t)efs_u32(a+8)) changed=1;
    }
    if(!changed) return 0; /* The physical face represents the default. */
    for(i=0;i<n;++i) {
        const unsigned char *r=name+6+12*i,*s;
        unsigned platform=efs_u16(r),off=efs_u16(r+10),len=efs_u16(r+8),rank;
        if(efs_u16(r+6)!=efs_u16(item) || (platform!=0 && platform!=3)) continue;
        rank=efs_u16(r+4)==0x409?2:1;
        if(rank<=best || !len || len%2 || off>d->names_size-base || len>d->names_size-base-off || len/2>=cap-prefix-1) continue;
        s=name+base+off;
        for(j=0;j<len;j+=2) if(s[j] || s[j+1]<32 || s[j+1]>=127) break;
        if(j!=len) continue;
        memcpy(full,family,prefix); full[prefix]=' ';
        for(j=0;j<len/2;++j) full[prefix+1+j]=s[2*j+1];
        full[prefix+1+j]=0; best=rank;
    }
    return best!=0;
}
#endif
