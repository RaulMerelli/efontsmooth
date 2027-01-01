#include "ttc_catalog.h"
#include "fontengine/reader/SfntFontInfo.h"
#include "fontengine/reader/SfntGasp.h"
#include "fontengine/reader/SfntDsig.h"
#include <string.h>

void *efs_ifi_malloc(size_t);
void efs_ifi_free(void *);
#define TAG(a,b,c,d) (((ULONG)(a)<<24)|((ULONG)(b)<<16)|((ULONG)(c)<<8)|(d))
/* Large or unusual metadata falls back to the full engine path. */
#define CATALOG_BYTES (2UL*1024*1024)

static ULONG u32(const BYTE *p)
{
 return ((ULONG)p[0]<<24)|((ULONG)p[1]<<16)|((ULONG)p[2]<<8)|p[3];
}
/* Small neighboring SFNT tables often share one filesystem page, especially
   across faces in a collection. Keep the read windows local to this file. */
#define CATALOG_WINDOW 4096
#define CATALOG_WINDOWS 4
typedef struct {
 ULONG start,length;
 BYTE bytes[CATALOG_WINDOW];
} CatalogWindow;
typedef struct {
 HFILE file;
 ULONG position,next;
 CatalogWindow windows[CATALOG_WINDOWS];
} CatalogInput;

static int read_range(CatalogInput *in,ULONG pos,BYTE *dst,ULONG n)
{
 ULONG at,got;
 if(in->position!=pos && (DosSetFilePtr(in->file,pos,FILE_BEGIN,&at) || at!=pos)) return 0;
 if(DosRead(in->file,dst,n,&got) || got!=n) return 0;
 in->position=pos+n;
 return 1;
}
static int read_at(CatalogInput *in,ULONG size,ULONG pos,void *buf,ULONG n)
{
 CatalogWindow *w;
 ULONG i,start,length;
 if(pos>size || n>size-pos) return 0;
 if(!n) return 1;
 if(n>=CATALOG_WINDOW) return read_range(in,pos,buf,n);
 for(i=0;i<CATALOG_WINDOWS;++i) {
   w=in->windows+i;
   if(pos>=w->start && pos-w->start<=w->length && n<=w->length-(pos-w->start)) {
     memcpy(buf,w->bytes+(pos-w->start),n); return 1;
   }
 }
 start=pos&~(CATALOG_WINDOW-1UL);
 if(pos-start+n>CATALOG_WINDOW) start=pos;
 length=size-start<CATALOG_WINDOW?size-start:CATALOG_WINDOW;
 w=in->windows+in->next; in->next=(in->next+1)%CATALOG_WINDOWS;
 w->length=0;
 if(!read_range(in,start,w->bytes,length)) return 0;
 w->start=start; w->length=length;
 memcpy(buf,w->bytes+(pos-start),n); return 1;
}

static int collection_signature(CatalogInput *h,ULONG size,ULONG headerEnd)
{
 BYTE record[12],*data;
 ULONG pos,len,tail,i;
 int ok;
 if(!read_at(h,size,headerEnd-sizeof(record),record,sizeof(record))) return 0;
 pos=u32(record+8); len=u32(record+4);
 if(!u32(record) && !len && !pos) return 1;
 if(u32(record)!=TAG('D','S','I','G') || pos<headerEnd || (pos&3) || pos>size ||
    len<8 || len>size-pos || len>CATALOG_BYTES) return 0;
 tail=size-pos-len;
 if(tail>3) return 0;
 data=efs_ifi_malloc(len+tail);
 if(!data) return 0;
 ok=read_at(h,size,pos,data,len+tail) && fe_sfnt_dsig_validate(data,len);
 for(i=0;i<tail && ok;++i) ok=data[len+i]==0;
 efs_ifi_free(data); return ok;
}

/* Only these payloads are consumed by the static-face metadata readers.
   Shape, color and strike table presence and lengths come from the file layout. */
static ULONG metadata_length(const SfntTable *t)
{
 ULONG limit;
 switch(t->tag) {
 case TAG('h','e','a','d'): limit=54; break;
 case TAG('h','h','e','a'): limit=36; break;
 case TAG('m','a','x','p'): limit=6; break;
 case TAG('O','S','/','2'): limit=96; break;
 case TAG('p','o','s','t'): limit=16; break;
 case TAG('c','m','a','p'): case TAG('n','a','m','e'):
 case TAG('g','a','s','p'): case TAG('D','S','I','G'): return t->length;
 default: return 0;
 }
 return t->length<limit?t->length:limit;
}
static const BYTE *payload(const SfntDirectory *dir,ULONG tag,ULONG min)
{
 const SfntTable *t=fe_sfnt_directory_find(dir,tag);
 return t && t->length>=min?dir->bytes+t->offset:0;
}
static int read_face(CatalogInput *h,ULONG size,ULONG pos,ULONG count,ULONG index,EfsTtcFace accept,void *context)
{
 BYTE records[12+256*16],scratch[16384],*buf;
 SfntDirectory layout,meta;
 SfntFontInfo parsed;
 FontEngineSfntInfo info;
 FontEngineCachedFace face;
 const BYTE *os2,*hhea;
 ULONG n,i,total=0;
 int ok=0;
 if(!read_at(h,size,pos,records,12) ||
    (u32(records)!=0x00010000UL && u32(records)!=TAG('O','T','T','O'))) return 0;
 n=((ULONG)records[4]<<8)|records[5];
 if(!n || n>256 || !read_at(h,size,pos+12,records+12,n*16) ||
    !fe_sfnt_directory_records(records,12+n*16,size,&layout)) return 0;
 if(fe_sfnt_directory_find(&layout,TAG('f','v','a','r')) ||
    fe_sfnt_directory_find(&layout,TAG('M','V','A','R'))) return 0;
 /* CFF2 variation data needs the full reader even without a named style. */
 if(layout.scaler==TAG('O','T','T','O') &&
    (!fe_sfnt_directory_find(&layout,TAG('C','F','F',' ')) ||
     fe_sfnt_directory_find(&layout,TAG('C','F','F','2')))) return 0;
 meta=layout;
 for(i=0;i<n;++i) {
   SfntTable *t=&meta.tables[i];
   t->length=metadata_length(t); t->offset=total;
   if(t->length>CATALOG_BYTES-total) return 0;
   total+=t->length;
 }
 if(!total) return 0;
 buf=total<=sizeof(scratch)?scratch:efs_ifi_malloc(total);
 if(!buf) return 0;
 meta.bytes=buf; meta.byte_count=total;
 for(i=0;i<n;++i) {
   const SfntTable *t=&meta.tables[i];
   if(t->length && !read_at(h,size,layout.tables[i].offset,buf+t->offset,t->length)) goto done;
   if(t->tag==TAG('D','S','I','G') && !fe_sfnt_dsig_validate(buf+t->offset,t->length)) goto done;
 }
 os2=payload(&meta,TAG('O','S','/','2'),78); hhea=payload(&meta,TAG('h','h','e','a'),36);
 if(!os2 || !hhea || !fe_sfnt_catalog_info(&meta,&layout,0,&parsed) ||
    !(parsed.flags&FE_SFNT_INFO_OUTLINE) || !parsed.family_length ||
    fe_sfnt_gasp_validate(&meta)!=FONT_ENGINE_OK) goto done;
 font_engine_copy_sfnt_info(&parsed,&info);
 memset(&face,0,sizeof(face));
 font_engine_copy_sfnt_catalog_face(&face,&info,index);
 ok=accept(context,count,index,&face,os2,hhea,payload(&meta,TAG('p','o','s','t'),16));
done:
 if(buf!=scratch) efs_ifi_free(buf);
 return ok;
}
int efs_ifi_sfnt_catalog(HFILE file,ULONG size,const BYTE *header,ULONG limit,
                        EfsTtcFace accept,void *context)
{
 ULONG i,count=u32(header+8),version=u32(header+4),end,offset;
 BYTE word[4]; CatalogInput input;
 input.file=file; input.position=~0UL; input.next=0;
 for(i=0;i<CATALOG_WINDOWS;++i) { input.windows[i].start=0; input.windows[i].length=0; }
 if(u32(header)==0x00010000UL || u32(header)==TAG('O','T','T','O')) return read_face(&input,size,0,1,0,accept,context);
 if(memcmp(header,"ttcf",4)) return 0;
 if(!count || count>limit || (version!=0x10000UL && version!=0x20000UL)) return 0;
 end=12+count*4+(version==0x20000UL?12:0);
 if(end>size || (version==0x20000UL && !collection_signature(&input,size,end))) return 0;
 for(i=0;i<count;++i) {
   if(!read_at(&input,size,12+i*4,word,4)) return 0;
   offset=u32(word);
   if(offset<end || !read_face(&input,size,offset,count,i,accept,context)) return 0;
 }
 return 1;
}
