#include "ifi_contract.h"
#include "ttc_catalog.h"
#include "fontengine/abi/FontEngineAbi.h"
#include "fontengine/abi/FontEngineReaderAbi.h"
#include "fontengine/core/FontEnginePfmCodepage.h"
#include "fontengine/core/FontEngineSourceCache.h"
#include <string.h>
#include <math.h>
#include "../named_instance.h"
#include <stddef.h>
#include <setjmp.h>

void *efs_ifi_malloc(size_t);
void *efs_ifi_calloc(size_t,size_t);
void efs_ifi_free(void *);
void efs_ifi_release_allocations(void);
/* GRE serializes IFI entry points. Handles remain shared across PM processes. */
#define EFS_IFI_RESIDENT_FILES 8
#define EFS_IFI_CONTEXTS 96
#define EFS_IFI_STACK (1024UL*1024UL)
#define EFS_IFI_MAX_SOURCE (64UL*1024UL*1024UL)
#define EFS_IFI_MAX_FACES 256
typedef struct {
 EfsCoordinates *coordinates;
 FontEngineFaceInfo info; FontEngineFont *metricsFont; uint64_t primaryFace;
 EfsIfiMetrics metrics; uint16_t key[12]; char fullFamily[128],fullFace[128];
 ULONG rasterDefault,rasterDefaultUnicode;
 ULONG sourceIndex,sfntOffset,hasFnt,fntCodePage,fntDefault,fntDefaultUnicode,fntFirst,fntLast,fntBreak;
 ULONG fntHeight,fntAscent,fntLeading,fntExternal,fntPoints,fntDpiX,fntDpiY,fntFixed,fntAverage,fntMaximum;
} EfsIfiFace;
typedef struct EfsIfiFile {
 struct EfsIfiFile *next;
 ULONG used,refs,active,lastUse; BYTE *bytes; ULONG length;
 ULONG catalogSize; FDATE catalogDate; FTIME catalogTime;
 FontEngineHostAbi host; FontEngine *engine;
 FontEngineSourceBlob *sourceBlob;
 EfsIfiFace *faces; ULONG faceCount; char path[CCHMAXPATH];
} EfsIfiFile;

typedef struct { ULONG used; EfsIfiFile *file; EfsIfiFace *face; FontEngineFont *renderFont; EfsIfiMatrix matrix; } EfsIfiContext;
static EfsIfiFile *files;
static ULONG fileClock;
static EfsIfiContext contexts[EFS_IFI_CONTEXTS];
static const FontEngineAbi *api;
static BYTE *entryStack;
static volatile ULONG busy;
static ULONG attachments;
static jmp_buf entryRecovery;
static ULONG failed;
void efs_ifi_abort_entry(void) { longjmp(entryRecovery,1); }
static FontEngineStatus source_count(void *p,uint32_t *n) { (void)p; *n=1; return FONT_ENGINE_OK; }
static FontEngineStatus source_at(void *p,uint32_t i,FontEngineHostSource *s)
{ (void)p; if(i) return FONT_ENGINE_INVALID_ARGUMENT; s->identity=1; s->flags=FONT_ENGINE_HOST_SOURCE_SYSTEM; return FONT_ENGINE_OK; }
static FontEngineStatus read_source(void *p,uint64_t id,unsigned char *b,uint32_t cap,uint32_t *n)
{
 EfsIfiFile *f=p;
 if(id!=1) return FONT_ENGINE_INVALID_ARGUMENT;
 *n=f->length; if(!b && !cap) return FONT_ENGINE_OK;
 if(cap<f->length) return FONT_ENGINE_BUFFER_TOO_SMALL;
 memcpy(b,f->bytes,f->length); return FONT_ENGINE_OK;
}
static uint64_t generation(void *p) { (void)p; return 1; }
static ULONG be16(const BYTE *p) { return ((ULONG)p[0]<<8)|p[1]; }
static ULONG le16(const BYTE *p) { return p[0]|((ULONG)p[1]<<8); }
static ULONG be32(const BYTE *p) { return (be16(p)<<16)|be16(p+2); }
static LONG signed16(const BYTE *p) { return (SHORT)be16(p); }
static const BYTE *table(EfsIfiFile *f,EfsIfiFace *face,const char *tag,ULONG minimum)
{
 ULONG n,i,o,len;
 ULONG base=face->sfntOffset;
 if(base>f->length || f->length-base<12) return 0;
 if(be32(f->bytes+base)!=0x00010000UL && memcmp(f->bytes+base,"OTTO",4) && memcmp(f->bytes+base,"true",4)) return 0;
 n=be16(f->bytes+base+4); if(n>(f->length-base-12)/16) return 0;
 for(i=0;i<n;++i) {
   const BYTE *d=f->bytes+base+12+i*16;
   if(memcmp(d,tag,4)) continue;
   o=be32(d+8); len=be32(d+12);
   if(o>f->length || len>f->length-o || len<minimum) return 0;
   return f->bytes+o;
 }
 return 0;
}
static EfsIfiFile *valid_file(void *handle)
{ EfsIfiFile *f; for(f=files;f;f=f->next) if(handle==f) return f; return 0; }
static EfsIfiContext *valid_context(void *handle)
{ ULONG i; for(i=0;i<EFS_IFI_CONTEXTS;++i) if(handle==contexts+i && contexts[i].used) return contexts+i; return 0; }
/* GRE retains catalog handles independently of the files being rendered.
   Keep names/metrics in those handles, and bound idle engine residency. */
static void sleep_file(EfsIfiFile *f)
{
 ULONG i;
 if(f->engine) {
   for(i=0;i<f->faceCount;++i) if(f->faces[i].metricsFont) {
     api->release_font(f->engine,f->faces[i].metricsFont); f->faces[i].metricsFont=0;
   }
   api->destroy(f->engine);
 }
 f->engine=0;
 if(f->sourceBlob) font_engine_core_release_source_blob(f->sourceBlob);
 else efs_ifi_free(f->bytes);
 f->sourceBlob=0; f->bytes=0;
}
static void release_file(EfsIfiFile *f)
{
 EfsIfiFile **link=&files;
 while(*link && *link!=f) link=&(*link)->next;
 if(*link) *link=f->next;
 { ULONG i; for(i=0;i<f->faceCount;++i) efs_ifi_free(f->faces[i].coordinates); }
 sleep_file(f); efs_ifi_free(f->faces); efs_ifi_free(f);
}
static void trim_files(EfsIfiFile *keep,ULONG limit)
{
 EfsIfiFile *f,*oldest; ULONG count,age,oldestAge;
 for(;;) {
   count=0; oldest=0; oldestAge=0;
   for(f=files;f;f=f->next) if(f->engine) {
     ++count; age=fileClock-f->lastUse;
     if(f!=keep && !f->active && (!oldest || age>oldestAge)) { oldest=f; oldestAge=age; }
   }
   if(count<=limit || !oldest) return;
   sleep_file(oldest);
 }
}
static void catalog_name(char *out,size_t cap,const uint16_t *value,ULONG n)
{
 ULONG i;
 if(n>=cap) n=cap-1;
 for(i=0;i<n;++i) out[i]=value[i]<128?(char)value[i]:'?';
 out[n]=0;
}
static int name(EfsIfiFile *f,ULONG index,FontEngineNameKind kind,char *text,ULONG capacity)
{
 uint16_t buffer[256]; uint32_t n=0;
 if(api->source_face_name(f->engine,1,index,kind,buffer,256,&n)!=FONT_ENGINE_OK || !n) return 0;
 catalog_name(text,capacity,buffer,n); return 1;
}
static FontEngineFont *resolve(EfsIfiFile *f,EfsIfiFace *face,double em)
{
 FontEngineFontRequest request; FontEngineFamily family; FontEngineFont *font=0;
 memset(&request,0,sizeof(request)); family.name=face->key; family.name_length=8;
 request.struct_size=sizeof(request); request.version=FONT_ENGINE_ABI_VERSION;
 request.families=&family; request.family_count=1; request.em_size=em;
 request.weight=face->info.weight; request.width=face->info.width; request.style=face->info.style;
 if(face->coordinates) { request.variation_axes=face->coordinates->axis; request.variation_axis_count=face->coordinates->count; }
 request.code_page=face->hasFnt?face->fntCodePage:850;
 request.flags=FONT_ENGINE_FONT_NO_OPTIONAL_LIGATURES|FONT_ENGINE_FONT_NO_SYNTHETIC_WEIGHT;
 if(api->resolve_font(f->engine,&request,&font)!=FONT_ENGINE_OK) return 0;
 return font;
}
static int glyph(EfsIfiFile *f,EfsIfiFace *face,FontEngineFont *font,ULONG code,FontEngineGlyph *out)
{
 FontEngineGlyphRun run; uint32_t scalar=code,id=0; FontEngineStatus status;
 if(scalar>0x10ffffUL || (scalar>=0xd800 && scalar<=0xdfff)) scalar=0;
 if(api->struct_size>=offsetof(FontEngineAbi,map_character)+sizeof(api->map_character) && api->map_character) {
   status=api->map_character(f->engine,font,scalar,&id);
   if(status==FONT_ENGINE_OK) { memset(out,0,sizeof(*out)); out->face_identity=face->primaryFace; out->glyph_id=id; return 1; }
   if(status!=FONT_ENGINE_UNSUPPORTED) {
     memset(out,0,sizeof(*out)); out->face_identity=face->primaryFace;
     out->glyph_id=face->hasFnt?face->fntDefault:face->rasterDefault;
     return status==FONT_ENGINE_NOT_FOUND && face->primaryFace!=0;
   }
 }
 memset(&run,0,sizeof(run)); run.struct_size=sizeof(run); run.version=FONT_ENGINE_ABI_VERSION;
 run.glyphs=out; run.glyph_capacity=1;
 if(api->shape_unicode(f->engine,font,&scalar,1,0,&run)==FONT_ENGINE_OK && run.glyph_count==1) return 1;
 /* Missing/control characters have the face's .notdef glyph, not a substitute family. */
 memset(out,0,sizeof(*out)); out->face_identity=face->primaryFace;
 out->glyph_id=face->hasFnt?face->fntDefault:face->rasterDefault;
 return face->primaryFace!=0;
}
static LONG round_unit(double x) { return (LONG)(x<0?x-0.5:x+0.5); }
static int fnt_metadata(EfsIfiFile *f,EfsIfiFace *face)
{
 const FontEngineReaderAbi *reader=font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
 FontEngineWindowsFntView *view=0; FontEngineWindowsFonView *fon=0;
 FontEngineWindowsFntInfo info; FontEngineWindowsFonInfo container;
 FontEngineWindowsFonResourceInfo resource; ULONG index,valid=0,code,scalar; int found=0;
 const BYTE *payload=f->bytes;
 if(!reader) return 0;
 if(reader->open_windows_fnt(f->bytes,f->length,&view)!=FONT_ENGINE_OK) {
   if(reader->windows_fon.open(f->bytes,f->length,&fon)!=FONT_ENGINE_OK) return 0;
   memset(&container,0,sizeof(container)); container.struct_size=sizeof(container); container.version=FONT_ENGINE_READER_ABI_VERSION;
   if(reader->windows_fon.info(fon,&container)==FONT_ENGINE_OK) for(index=0;index<container.font_resource_count;++index) {
     memset(&resource,0,sizeof(resource)); resource.struct_size=sizeof(resource); resource.version=FONT_ENGINE_READER_ABI_VERSION;
     if(reader->windows_fon.font_resource(fon,index,&resource)!=FONT_ENGINE_OK ||
        resource.payload_offset>f->length || resource.payload_size>f->length-resource.payload_offset) break;
     if(reader->open_windows_fnt(f->bytes+resource.payload_offset,resource.payload_size,&view)!=FONT_ENGINE_OK) continue;
     if(valid++==face->sourceIndex) { payload=f->bytes+resource.payload_offset; break; }
     reader->close_windows_fnt(view); view=0;
   }
 }
 if(view) {
   memset(&info,0,sizeof(info)); info.struct_size=sizeof(info); info.version=FONT_ENGINE_READER_ABI_VERSION;
   if(reader->windows_fnt_info(view,&info)==FONT_ENGINE_OK && info.pixel_height==round_unit(face->info.units_per_em)) {
     /* SYMBOL_CHARSET strikes use CP_SYMBOL even on a CP850 desktop. */
     face->fntCodePage=info.character_set==2?42:850;
     face->hasFnt=1; face->fntDefault=info.default_codepoint; face->fntFirst=65535; face->fntLast=0;
     face->fntHeight=info.pixel_height; face->fntAscent=info.ascent; face->fntFixed=info.fixed_width;
     face->fntPoints=le16(payload+68); face->fntDpiY=le16(payload+70); face->fntDpiX=le16(payload+72);
     face->fntLeading=le16(payload+76); face->fntExternal=le16(payload+78);
     face->fntAverage=le16(payload+91); face->fntMaximum=le16(payload+93);
     for(code=info.first_codepoint;code<=info.last_codepoint;++code) {
       scalar=font_engine_windows_fnt_codepoint(info.character_set,face->fntCodePage,code);
       if(scalar>65535) continue;
       if(scalar<face->fntFirst) face->fntFirst=scalar;
       if(scalar>face->fntLast) face->fntLast=scalar;
     }
     face->fntBreak=font_engine_windows_fnt_codepoint(info.character_set,face->fntCodePage,info.break_codepoint);
     face->fntDefaultUnicode=font_engine_windows_fnt_codepoint(info.character_set,face->fntCodePage,info.default_codepoint);
     found=1;
   }
   reader->close_windows_fnt(view);
 }
 if(fon) reader->windows_fon.close(fon); return found;
}
static int sfnt_metrics(EfsIfiFile *f,EfsIfiFace *face,FontEngineSfntInfo *info)
{
 const FontEngineReaderAbi *reader=font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
 FontEngineSfntView *view=0; FontEngineEotView *eot=0; FontEngineEotInfo embedded;
 const BYTE *bytes=f->bytes; ULONG length=f->length; int ok=0;
 if(!reader || !(face->info.flags&FONT_ENGINE_FACE_INFO_OUTLINE)) return 0;
 if(f->length>=36 && f->bytes[34]==0x4c && f->bytes[35]==0x50) {
   memset(info,0,sizeof(*info)); info->struct_size=sizeof(*info); info->version=FONT_ENGINE_READER_ABI_VERSION;
   if(font_engine_resolved_eot_sfnt_info(face->metricsFont,info)==FONT_ENGINE_OK) return 1;
   if(reader->specialized.eot.open(bytes,length,&eot)!=FONT_ENGINE_OK) return 0;
   memset(&embedded,0,sizeof(embedded)); embedded.struct_size=sizeof(embedded); embedded.version=FONT_ENGINE_READER_ABI_VERSION;
   if(reader->specialized.eot.info(eot,&embedded)!=FONT_ENGINE_OK) { reader->specialized.eot.close(eot); return 0; }
   bytes=embedded.sfnt_bytes; length=embedded.sfnt_byte_count;
 }
 if(reader->open_sfnt(bytes,length,face->sourceIndex,&view)==FONT_ENGINE_OK) {
   memset(info,0,sizeof(*info)); info->struct_size=sizeof(*info); info->version=FONT_ENGINE_READER_ABI_VERSION;
   ok=reader->sfnt_info(view,info)==FONT_ENGINE_OK; reader->close_sfnt(view);
 }
 if(eot) reader->specialized.eot.close(eot); return ok;
}
static void fill_metrics_data(EfsIfiFile *f,EfsIfiFace *face,const FontEngineMetrics *fm,
                              const BYTE *os2,const BYTE *hhea,const BYTE *post)
{
 EfsIfiMetrics *m=&face->metrics; FontEngineSfntInfo sfnt; int hasSfnt=0;
 memset(m,0,sizeof(*m));
 strncpy(m->family,face->fullFamily,31); strncpy(m->face,face->fullFace,31); strcpy(m->glyphlist,"UNICODE");
 m->emHeight=m->emX=m->emY=round_unit(face->info.units_per_em);
 m->xHeight=round_unit(fm->x_height); m->maxAsc=round_unit(fm->ascent); m->maxDesc=round_unit(fm->descent);
 if(os2) { m->maxAsc=be16(os2+74); m->maxDesc=be16(os2+76); }
 m->lowerAsc=round_unit(fm->ascent); m->lowerDesc=round_unit(fm->descent);
 m->baselineExtent=m->maxAsc+m->maxDesc; m->internalLeading=m->baselineExtent-m->emHeight;
 m->averageWidth=os2?signed16(os2+2):m->emHeight/2;
 m->maxAdvance=hhea?be16(hhea+10):m->emHeight; m->emAdvance=-1;
 m->weight=(USHORT)((face->info.weight+50)/100); if(m->weight<1) m->weight=1; if(m->weight>9) m->weight=9;
 if(m->weight==4) m->weight=5;
 m->width=os2?(USHORT)be16(os2+6):5;
 if(m->width<1 || m->width>9) m->width=5;
 m->last=65535; m->breakGlyph=32; m->nominalSize=120; m->minSize=10; m->maxSize=10000;
 if(os2) m->last=be16(os2+66);
 m->type=0x40; m->definition=(face->info.flags&FONT_ENGINE_FACE_INFO_OUTLINE)?1:0; m->selection=face->info.style?0x8000:0;
 m->underlineSize=round_unit(fm->underline_thickness); m->underlinePosition=round_unit(fm->underline_position);
 m->strikeSize=round_unit(fm->strike_thickness); m->strikePosition=round_unit(fm->strike_position);
 m->metricsLength=sizeof(*m);
 if(os2) {
   m->subXSize=signed16(os2+10); m->subYSize=signed16(os2+12); m->subXOffset=signed16(os2+14); m->subYOffset=signed16(os2+16);
   m->superXSize=signed16(os2+18); m->superYSize=signed16(os2+20); m->superXOffset=signed16(os2+22); m->superYOffset=signed16(os2+24);
   memcpy(m->panose,os2+32,10); m->fontClass=be16(os2+30);
 }
 if(post) m->slope=-(LONG)be32(post+4);
 if(post && be32(post+12)) m->type|=1;
 m->fontClass=0x10d;
 if(!m->definition) {
   /* In IFI 2.1 these are target DPI, not design units. Zero asks GRE to
      derive DPI and point sizes for the display's native bitmap strike. */
   m->emX=m->emY=0;
   m->defaultGlyph=face->rasterDefaultUnicode;
   if(face->hasFnt) {
     m->first=face->fntFirst; m->last=face->fntLast; m->breakGlyph=face->fntBreak; m->defaultGlyph=face->fntDefaultUnicode;
   }
 }
 if((!os2 || !hhea) && (hasSfnt=sfnt_metrics(f,face,&sfnt))) {
   m->averageWidth=sfnt.average_advance; m->maxAdvance=sfnt.maximum_advance; m->width=sfnt.width_class;
   if(sfnt.has_windows_metrics) { m->maxAsc=sfnt.windows_ascent; m->maxDesc=sfnt.windows_descent; }
   m->baselineExtent=m->maxAsc+m->maxDesc; m->internalLeading=m->baselineExtent-m->emHeight;
 }
 if((!os2 || !hhea) && !hasSfnt) {
   FontEngineGlyph g; FontEngineGlyphMetrics gm; ULONG code,count=0; double sum=0; LONG max=0;
   /* Native raster strikes with both widths in their header only need M
      for emAdvance. The two sampled widths would be overwritten below. */
   if(m->definition || !face->hasFnt || !face->fntAverage || !face->fntMaximum) {
     for(code=32;code<127;++code) {
       if(!glyph(f,face,face->metricsFont,code,&g)) continue;
       memset(&gm,0,sizeof(gm)); gm.struct_size=sizeof(gm); gm.version=FONT_ENGINE_ABI_VERSION;
       if(api->glyph_metrics(f->engine,face->metricsFont,g.face_identity,g.glyph_id,&gm)!=FONT_ENGINE_OK) continue;
       sum+=gm.advance_x; ++count; if(round_unit(gm.advance_x)>max) max=round_unit(gm.advance_x);
     }
   }
   if(!os2 && count) m->averageWidth=round_unit(sum/count);
   if(!hhea && max) m->maxAdvance=max;
   if(!m->definition && glyph(f,face,face->metricsFont,'M',&g)) {
     memset(&gm,0,sizeof(gm)); gm.struct_size=sizeof(gm); gm.version=FONT_ENGINE_ABI_VERSION;
     if(api->glyph_metrics(f->engine,face->metricsFont,g.face_identity,g.glyph_id,&gm)==FONT_ENGINE_OK) m->emAdvance=round_unit(gm.advance_x);
   }
 }
 if(face->hasFnt) {
   m->first=face->fntFirst; m->last=face->fntLast;
   m->breakGlyph=face->fntBreak; m->defaultGlyph=face->fntDefaultUnicode;
   if(face->fntFixed) m->type|=1;
   if(!m->definition) {
     /* A raster face describes one physical strike, including its leading
        and original device resolution; it is not an arbitrary size range. */
     m->emHeight=face->fntLeading<face->fntHeight?face->fntHeight-face->fntLeading:face->fntHeight;
     m->maxAsc=face->fntAscent; m->maxDesc=face->fntHeight>face->fntAscent?face->fntHeight-face->fntAscent:0;
     m->baselineExtent=face->fntHeight; m->internalLeading=-1; m->externalLeading=face->fntExternal;
     if(face->fntAverage) m->averageWidth=face->fntAverage;
     if(face->fntMaximum) m->maxAdvance=face->fntMaximum;
     if(face->fntPoints && face->fntPoints<=6553 && face->fntDpiX>=36 && face->fntDpiY>=36) {
       m->emX=face->fntDpiX; m->emY=face->fntDpiY;
       m->nominalSize=face->fntPoints*10; m->minSize=m->maxSize=m->nominalSize;
     }
   }
 }
}
static void fill_metrics(EfsIfiFile *f,EfsIfiFace *face)
{
 FontEngineMetrics fm;
 memset(&fm,0,sizeof(fm)); fm.struct_size=sizeof(fm); fm.version=FONT_ENGINE_ABI_VERSION;
 api->font_metrics(f->engine,face->metricsFont,&fm);
 fill_metrics_data(f,face,&fm,table(f,face,"OS/2",78),table(f,face,"hhea",36),table(f,face,"post",16));
}
/* PSF console fonts have no embedded family name. */
static int psf_signature(const BYTE *p)
{
 return (p[0]==0x36 && p[1]==0x04) || be32(p)==0x72b54a86UL;
}

static void bitmap_names(EfsIfiFile *file,EfsIfiFace *face)
{
 const char *start,*end;
 size_t length;
 if(psf_signature(file->bytes)) {
   start=strrchr(file->path,'\\');
   start=start?start+1:file->path;
   end=strrchr(start,'.');
   length=end?(size_t)(end-start):strlen(start);
 } else if(!memcmp(file->bytes,"STARTFONT",9) && face->fullFamily[0]=='-') {
   /* XLFD starts with -foundry-family-. Use its family field in PM. */
   start=strchr(face->fullFamily+1,'-');
   if(!start) return;
   ++start;
   end=strchr(start,'-');
   if(!end) return;
   length=(size_t)(end-start);
 } else return;
 if(!length || length>=sizeof(face->fullFamily)) return;
 memmove(face->fullFamily,start,length);
 face->fullFamily[length]=0;
 strcpy(face->fullFace,face->fullFamily);
}
/* Signature gate only; the engine validates every container and face. */
static int accepted_source(const BYTE *p,ULONG n)
{
 if(n<12) return 0;
 return be32(p)==0x00010000UL || !memcmp(p,"true",4) || !memcmp(p,"OTTO",4) ||
   !memcmp(p,"STARTFONT ",10) || be32(p)==0x01666370UL || psf_signature(p) ||
   !memcmp(p,"%!PS-",5) || !memcmp(p,"%!FontType1-",12) || (p[0]==0x80 && p[1]==1) ||
   !memcmp(p,"ttcf",4) || !memcmp(p,"wOFF",4) || !memcmp(p,"wOF2",4) ||
   (p[0]==0 && (p[1]==1 || p[1]==2 || p[1]==3)) ||
   (p[0]=='M' && p[1]=='Z') || (p[0]=='N' && p[1]=='E') ||
   (n>=36 && p[34]==0x4c && p[35]==0x50);
}
static void resolver_key(EfsIfiFace *face,ULONG i)
{
   ULONG j;
   face->key[0]='I'; face->key[1]='F'; face->key[2]='I'; face->key[3]=':';
   for(j=0;j<4;++j) face->key[4+j]="0123456789ABCDEF"[(i>>(12-j*4))&15];
}

static int catalog_face(void *context,ULONG count,ULONG index,const FontEngineCachedFace *source,
                        const BYTE *os2,const BYTE *hhea,const BYTE *post)
{
 EfsIfiFile *f=context;
 EfsIfiFace *face;
 FontEngineMetrics fm=source->sfnt_metrics;
 if(!index) {
   f->faces=efs_ifi_calloc(count,sizeof(*f->faces));
   if(!f->faces) return 0;
 }
 face=f->faces+index; face->sourceIndex=index; face->info=source->info;
 catalog_name(face->fullFamily,sizeof(face->fullFamily),source->family,source->family_length);
 if(source->full_name_length) catalog_name(face->fullFace,sizeof(face->fullFace),source->full_name,source->full_name_length);
 else strcpy(face->fullFace,face->fullFamily);
 resolver_key(face,index);
 fm.ascent=face->info.ascent; fm.descent=fabs(face->info.descent);
 fm.underline_position=fabs(fm.underline_position); fm.strike_position=fabs(fm.strike_position);
 fill_metrics_data(f,face,&fm,os2,hhea,post);
 ++f->faceCount;
 return 1;
}

static int read_file(EfsIfiFile *f,int catalog)
{
 ULONG result,action,got; HFILE h; FILESTATUS3 status; BYTE header[36];
 if(DosOpen(f->path,&h,&action,0,FILE_NORMAL,OPEN_ACTION_OPEN_IF_EXISTS,OPEN_ACCESS_READONLY|OPEN_SHARE_DENYNONE,0)) return 0;
 if(DosRead(h,header,sizeof(header),&got) || got!=sizeof(header) || !accepted_source(header,got)) { DosClose(h); return 0; }
 if(DosQueryFileInfo(h,FIL_STANDARD,&status,sizeof(status)) || status.cbFile<sizeof(header) || status.cbFile>EFS_IFI_MAX_SOURCE) { DosClose(h); return 0; }
 if(f->catalogSize && (status.cbFile!=f->catalogSize ||
    memcmp(&status.fdateLastWrite,&f->catalogDate,sizeof(FDATE)) ||
    memcmp(&status.ftimeLastWrite,&f->catalogTime,sizeof(FTIME)))) { DosClose(h); return 0; }
 if(catalog && (!memcmp(header,"ttcf",4) || !memcmp(header,"OTTO",4) || be32(header)==0x00010000UL)) {
   if(efs_ifi_sfnt_catalog(h,status.cbFile,header,EFS_IFI_MAX_FACES,catalog_face,f)) {
     f->catalogSize=status.cbFile; f->catalogDate=status.fdateLastWrite; f->catalogTime=status.ftimeLastWrite;
     DosClose(h); return 1;
   }
   efs_ifi_free(f->faces); f->faces=0; f->faceCount=0;
   if(DosSetFilePtr(h,sizeof(header),FILE_BEGIN,&got)) { DosClose(h); return 0; }
 }
 trim_files(f,EFS_IFI_RESIDENT_FILES-1);
 f->bytes=efs_ifi_malloc(status.cbFile); f->length=status.cbFile;
 if(!f->bytes) { DosClose(h); return 0; }
 memcpy(f->bytes,header,sizeof(header));
 result=DosRead(h,f->bytes+sizeof(header),f->length-sizeof(header),&got); DosClose(h);
 if(result || got!=f->length-sizeof(header)) return 0;
 f->host.struct_size=sizeof(f->host); f->host.version=FONT_ENGINE_HOST_ABI_VERSION;
 f->host.context=f; f->host.source_count=source_count; f->host.source_at=source_at;
 f->host.read_source=read_source; f->host.catalog_generation=generation;
 f->engine=api->create(&f->host);
 return f->engine!=0;
}
static FontEngineStatus count_file_faces(EfsIfiFile *f,uint32_t *count)
{
 const BYTE *p=f->bytes;
 if(f->length>=36 && p[34]==0x4c && p[35]==0x50 &&
    (le16(p)|(le16(p+2)<<16))==f->length && (p[12]&4)) {
   /* Catalog and first resolve use the same validated MicroType Express payload. */
   return font_engine_catalog_ifi_eot_bytes(f->engine,1,p,f->length,count);
 }
 return api->source_face_count(f->engine,1,count);
}
static int wake_file(EfsIfiFile *f)
{
 ULONG i; uint32_t count=0;
 f->lastUse=++fileClock;
 if(f->engine) return 1;
 if(!read_file(f,0)) goto fail;
 if(f->catalogSize) {
   if(font_engine_catalog_sfnt_bytes(f->engine,1,f->bytes,f->length,&count)!=FONT_ENGINE_OK) goto fail;
 } else if(count_file_faces(f,&count)!=FONT_ENGINE_OK) goto fail;
 f->sourceBlob=font_engine_core_share_source_bytes(f->engine,1,f->bytes,f->length);
 for(i=0;i<f->faceCount;++i) {
   EfsIfiFace *face=f->faces+i; FontEngineFaceProperties properties; FontEngineFaceInfo info;
   memset(&info,0,sizeof(info)); info.struct_size=sizeof(info); info.version=FONT_ENGINE_ABI_VERSION;
   if(face->sourceIndex>=count || api->source_face_info(f->engine,1,face->sourceIndex,&info)!=FONT_ENGINE_OK ||
      info.flags!=face->info.flags || info.glyph_count!=face->info.glyph_count || info.units_per_em!=face->info.units_per_em) goto fail;
   memset(&properties,0,sizeof(properties)); properties.struct_size=sizeof(properties); properties.version=FONT_ENGINE_ABI_VERSION;
   properties.flags=FONT_ENGINE_FACE_HAS_FAMILY; properties.family=face->key; properties.family_length=8;
   if(api->set_face_properties(f->engine,1,face->sourceIndex,&properties)!=FONT_ENGINE_OK) goto fail;
 }
 return 1;
fail:
 sleep_file(f); return 0;
}
static int add_named_faces(EfsIfiFile *f)
{
 ULONG physical=f->faceCount,capacity=physical,i,j,k;
 EfsVariationDirectory dir;
 EfsCoordinates coords;
 char full[128];
 for(i=0;i<physical;++i) {
   unsigned char *decoded=0;
   EfsIfiFace *base=f->faces+i;
   if(!(base->info.flags&FONT_ENGINE_FACE_INFO_VARIABLE) ||
      !efs_variations(f->bytes,f->length,base->sourceIndex,&dir,&decoded)) continue;
   for(j=0;j<dir.instances && f->faceCount<EFS_IFI_MAX_FACES;++j) {
     EfsIfiFace *face;
     if(!efs_instance(&dir,j,base->fullFamily,full,sizeof(full),&coords)) continue;
     for(k=0;k<f->faceCount;++k) if(!strnicmp(full,f->faces[k].fullFace,31)) break;
     if(k!=f->faceCount) continue;
     if(capacity==f->faceCount) {
       EfsIfiFace *grown;
       capacity*=2; if(capacity>EFS_IFI_MAX_FACES) capacity=EFS_IFI_MAX_FACES;
       grown=efs_ifi_calloc(capacity,sizeof(*grown)); if(!grown) { free(decoded); return 0; }
       memcpy(grown,f->faces,f->faceCount*sizeof(*grown)); efs_ifi_free(f->faces);
       f->faces=grown; base=grown+i;
     }
     face=f->faces+f->faceCount++; *face=*base; face->metricsFont=0;
     face->coordinates=efs_ifi_malloc(sizeof(coords)); if(!face->coordinates) { free(decoded); return 0; }
     *face->coordinates=coords; strcpy(face->fullFace,full);
     for(k=0;k<coords.count;++k) if(coords.axis[k].tag==0x77676874UL) face->info.weight=(unsigned)(coords.axis[k].value+0.5);
     face->metricsFont=resolve(f,face,face->info.units_per_em); if(!face->metricsFont) { free(decoded); return 0; }
     fill_metrics(f,face);
   }
   free(decoded);
 }
 return 1;
}
static LONG load_file(const char *path)
{
 ULONG i,j; EfsIfiFile *f; uint32_t n=0; FontEngineFontInfo selected;
 if(!path || strlen(path)>=CCHMAXPATH) return -1;
 for(f=files;f;f=f->next) if(!stricmp(path,f->path)) { ++f->refs; f->lastUse=++fileClock; return (LONG)f; }
 f=efs_ifi_calloc(1,sizeof(*f)); if(!f) return -1;
 strcpy(f->path,path);
 if(!read_file(f,1)) { release_file(f); return -1; }
 if(f->catalogSize) goto catalogued;
 if(!f->engine || count_file_faces(f,&n)!=FONT_ENGINE_OK || !n || n>EFS_IFI_MAX_FACES) { release_file(f); return -1; }
 f->sourceBlob=font_engine_core_share_source_bytes(f->engine,1,f->bytes,f->length);
 f->faces=efs_ifi_calloc(n,sizeof(*f->faces)); if(!f->faces) { release_file(f); return -1; }
 for(i=0;i<n;++i) {
   EfsIfiFace *face=f->faces+f->faceCount; FontEngineFaceProperties properties;
   face->info.struct_size=sizeof(face->info); face->info.version=FONT_ENGINE_ABI_VERSION;
   if(api->source_face_info(f->engine,1,i,&face->info)!=FONT_ENGINE_OK) { release_file(f); return -1; }
   if(!(face->info.flags&(FONT_ENGINE_FACE_INFO_OUTLINE|FONT_ENGINE_FACE_INFO_BITMAP)) ||
      (face->info.flags&FONT_ENGINE_FACE_INFO_METADATA_ONLY) ||
      ((face->info.flags&(FONT_ENGINE_FACE_INFO_COLOR|FONT_ENGINE_FACE_INFO_VARIABLE)) &&
       !(face->info.flags&FONT_ENGINE_FACE_INFO_OUTLINE))) continue;
   if(!(face->info.units_per_em>0 && face->info.units_per_em<=65536)) continue;
   face->sourceIndex=i; face->sfntOffset=0;
   if(!memcmp(f->bytes,"ttcf",4) && i<(f->length-12)/4) face->sfntOffset=be32(f->bytes+12+i*4);
   if(!name(f,i,FONT_ENGINE_NAME_FAMILY,face->fullFamily,sizeof(face->fullFamily))) { release_file(f); return -1; }
   if(!name(f,i,FONT_ENGINE_NAME_FULL,face->fullFace,sizeof(face->fullFace))) strcpy(face->fullFace,face->fullFamily);
   if(face->info.flags&FONT_ENGINE_FACE_INFO_BITMAP) bitmap_names(f,face);
   /* Private resolver key isolates an exact collection face; public names stay original. */
   resolver_key(face,i);
   memset(&properties,0,sizeof(properties)); properties.struct_size=sizeof(properties); properties.version=FONT_ENGINE_ABI_VERSION;
   properties.flags=FONT_ENGINE_FACE_HAS_FAMILY; properties.family=face->key; properties.family_length=8;
   if(api->set_face_properties(f->engine,1,i,&properties)!=FONT_ENGINE_OK) { release_file(f); return -1; }
   ++f->faceCount;
   fnt_metadata(f,face);
   face->metricsFont=resolve(f,face,face->info.units_per_em);
   if(!face->metricsFont) { release_file(f); return -1; }
   memset(&selected,0,sizeof(selected)); selected.struct_size=sizeof(selected); selected.version=FONT_ENGINE_ABI_VERSION;
   if(api->font_info(f->engine,face->metricsFont,&selected)!=FONT_ENGINE_OK || selected.matched_family_index!=0) { release_file(f); return -1; }
   face->primaryFace=selected.primary_face_identity;
   if(!(face->info.flags&FONT_ENGINE_FACE_INFO_OUTLINE) &&
      (psf_signature(f->bytes) || !memcmp(f->bytes,"STARTFONT",9) || be32(f->bytes)==0x01666370UL)) {
     /* GRE requests metrics for unmapped characters while selecting a strike. */
     static const ULONG replacement[]={0xfffd,'?',' '};
     FontEngineGlyph fallback;
     for(j=0;j<sizeof(replacement)/sizeof(replacement[0]);++j) {
       if(glyph(f,face,face->metricsFont,replacement[j],&fallback) && fallback.glyph_id) {
         face->rasterDefault=fallback.glyph_id;
         face->rasterDefaultUnicode=replacement[j];
         break;
       }
     }
   }
   fill_metrics(f,face);
 }
 if(!f->faceCount || !add_named_faces(f)) { release_file(f); return -1; }
catalogued:
 f->used=1; f->refs=1; f->lastUse=++fileClock; f->next=files; files=f; return (LONG)f;
}
static LONG query_faces(EfsIfiFile *f,EfsIfiMetrics *m,ULONG size,ULONG count,ULONG first)
{
 ULONG i;
 if(!f) return -1;
 if(!count || !size) return f->faceCount;
 if(first>=f->faceCount) return 0;
 if(!m || size>1048576UL || count>1048576UL/size) return -1;
 if(count>f->faceCount-first) count=f->faceCount-first;
 for(i=0;i<count;++i) {
   BYTE *out=(BYTE *)m+i*size; memset(out,0,size);
   memcpy(out,&f->faces[first+i].metrics,size<sizeof(*m)?size:sizeof(*m));
 }
 return count;
}
static LONG open_context(EfsIfiFile *f,ULONG face)
{
 ULONG i; EfsIfiContext *c; FontEngineFontInfo selected;
 if(!f || face>=f->faceCount) return -1;
 if(!wake_file(f)) return -1;
 for(i=0;i<EFS_IFI_CONTEXTS;++i) if(!contexts[i].used) {
   c=contexts+i; memset(c,0,sizeof(*c)); c->file=f; c->face=f->faces+face;
   /* After eviction, resolve only the face requested by this context. */
   if(!c->face->metricsFont) {
     FontEngineFont *metrics=resolve(f,c->face,c->face->info.units_per_em);
     if(!metrics) return -1;
     memset(&selected,0,sizeof(selected)); selected.struct_size=sizeof(selected); selected.version=FONT_ENGINE_ABI_VERSION;
     if(api->font_info(f->engine,metrics,&selected)!=FONT_ENGINE_OK || selected.matched_family_index!=0) {
       api->release_font(f->engine,metrics); return -1;
     }
     c->face->metricsFont=metrics; c->face->primaryFace=selected.primary_face_identity;
   }
   /* A fixed bitmap strike is usable immediately, including GRE calls that
      omit SetFontContext because there is no transform to set. */
   if(!(c->face->info.flags&FONT_ENGINE_FACE_INFO_OUTLINE)) {
     c->matrix.xx=c->matrix.yy=65536;
     c->renderFont=resolve(f,c->face,c->face->info.units_per_em);
     if(!c->renderFont) { memset(c,0,sizeof(*c)); return -1; }
   }
   c->used=1; ++f->refs; ++f->active; return (LONG)c;
 }
 return -1;
}
static LONG set_context(EfsIfiContext *c,EfsIfiContextInfo *info)
{
 FontEngineFont *font; double em;
 if(!c || !info || info->cb<sizeof(*info)) return -1;
 if(!(c->face->info.flags&FONT_ENGINE_FACE_INFO_OUTLINE) &&
    (info->matrix.xx!=65536 || info->matrix.yy!=65536 || info->matrix.xy || info->matrix.yx)) return -1;
 if(c->renderFont && !memcmp(&c->matrix,&info->matrix,sizeof(c->matrix))) return 0;
 em=c->face->info.units_per_em*fabs(info->matrix.yy/65536.0);
 if(em<0.25 || em>4096) return -1;
 font=resolve(c->file,c->face,em); if(!font) return -1;
 if(c->renderFont) api->release_font(c->file->engine,c->renderFont);
 c->renderFont=font; c->matrix=info->matrix; return 0;
}
static LONG unload_file(EfsIfiFile *f)
{ if(!f) return -1; if(!--f->refs) release_file(f); return 0; }
static LONG close_context(EfsIfiContext *c)
{
 EfsIfiFile *f;
 if(!c) return -1; f=c->file;
 if(c->renderFont) api->release_font(f->engine,c->renderFont);
 --f->active; memset(c,0,sizeof(*c)); unload_file(f);
 trim_files(0,EFS_IFI_RESIDENT_FILES); return 0;
}
static LONG face_attr(EfsIfiContext *c,ULONG query,BYTE *buffer,ULONG length,ULONG *indices,ULONG start)
{
 ULONG i,count; EfsIfiAbc *abc; FontEngineGlyph g; double advance,left,right;
 if(!c) return -1;
 if(query==3) return 0;
 if(query!=2 || !buffer) return -1;
 count=length/sizeof(*abc); abc=(EfsIfiAbc *)buffer;
 for(i=0;i<count;++i) {
   memset(abc+i,0,sizeof(*abc));
   if(!glyph(c->file,c->face,c->face->metricsFont,indices?indices[i]:start+i,&g)) return -1;
   if(api->glyph_horizontal_metrics(c->file->engine,c->face->metricsFont,g.face_identity,
                                   g.glyph_id,&advance,&left,&right)!=FONT_ENGINE_OK) return -1;
   abc[i].a=round_unit(left); abc[i].b=round_unit(right-left);
   abc[i].c=round_unit(advance)-abc[i].a-(LONG)abc[i].b;
 }
 return count;
}
static EfsIfiPoint transform(EfsIfiContext *c,double x,double y)
{
 EfsIfiPoint p;
 p.x=round_unit(x*c->matrix.xx+y*c->matrix.xy);
 p.y=round_unit(x*c->matrix.yx+y*c->matrix.yy); return p;
}
static LONG outline(EfsIfiContext *c,FontEngineGlyph *g,BYTE *out,ULONG capacity)
{
 FontEngineOutlineCommand *commands,*cmd; uint32_t n=0,i; ULONG required=0,polygon=0,len,type; FontEngineStatus status;
 BYTE *p; EfsIfiPoint point; double x=0,y=0,sx=0,sy=0;
 status=api->glyph_outline(c->file->engine,c->face->metricsFont,g->face_identity,g->glyph_id,0,0,&n);
 if((status!=FONT_ENGINE_OK && status!=FONT_ENGINE_BUFFER_TOO_SMALL) || n>65536) return -1;
 if(!n) return 0;
 commands=efs_ifi_malloc(n*sizeof(*commands)); if(!commands) return -1;
 if(api->glyph_outline(c->file->engine,c->face->metricsFont,g->face_identity,g->glyph_id,commands,n,&n)!=FONT_ENGINE_OK) { efs_ifi_free(commands); return -1; }
 for(i=0;i<n;++i) required+=commands[i].opcode==FONT_ENGINE_OUTLINE_MOVE?8:commands[i].opcode==FONT_ENGINE_OUTLINE_QUADRATIC || commands[i].opcode==FONT_ENGINE_OUTLINE_CUBIC?28:12;
 if(!out || !capacity) { efs_ifi_free(commands); return required; }
 if(capacity<required) { efs_ifi_free(commands); return -1; }
 p=out;
 for(i=0;i<n;++i) {
   cmd=commands+i;
   if(cmd->opcode==FONT_ENGINE_OUTLINE_MOVE) {
     if(p>out) { len=(ULONG)(p-out)-polygon; memcpy(out+polygon,&len,4); }
     polygon=(ULONG)(p-out); len=0; type=24; memcpy(p,&len,4); memcpy(p+4,&type,4); p+=8;
     sx=x=cmd->x1; sy=y=cmd->y1;
     continue;
   }
   /* IFI primitives store their START vertex. The next primitive supplies
      the endpoint; the final primitive closes back to the first vertex. */
   if(cmd->opcode==FONT_ENGINE_OUTLINE_QUADRATIC || cmd->opcode==FONT_ENGINE_OUTLINE_CUBIC) {
     type=3; memcpy(p,&type,4); p+=4;
     point=transform(c,x,y); memcpy(p,&point,8); p+=8;
     if(cmd->opcode==FONT_ENGINE_OUTLINE_QUADRATIC) {
       point=transform(c,x+(cmd->x1-x)*2/3,y+(cmd->y1-y)*2/3); memcpy(p,&point,8); p+=8;
       point=transform(c,cmd->x2+(cmd->x1-cmd->x2)*2/3,cmd->y2+(cmd->y1-cmd->y2)*2/3); memcpy(p,&point,8); p+=8;
       x=cmd->x2; y=cmd->y2;
     } else {
       point=transform(c,cmd->x1,cmd->y1); memcpy(p,&point,8); p+=8;
       point=transform(c,cmd->x2,cmd->y2); memcpy(p,&point,8); p+=8; x=cmd->x3; y=cmd->y3;
     }
   } else {
     type=1; point=transform(c,x,y); memcpy(p,&type,4); memcpy(p+4,&point,8); p+=12;
     if(cmd->opcode==FONT_ENGINE_OUTLINE_CLOSE) { x=sx; y=sy; }
     else { x=cmd->x1; y=cmd->y1; }
   }
 }
 len=(ULONG)(p-out)-polygon; memcpy(out+polygon,&len,4); efs_ifi_free(commands); return (LONG)(p-out);
}
static LONG char_attr(EfsIfiContext *c,EfsIfiCharAttr *attr,EfsIfiBitmapMetrics *metrics)
{
 FontEngineGlyph g; FontEngineGlyphImageInfo image; FontEngineGlyphRenderOptions options;
 BYTE scratch[4096],*allocated=0; const BYTE *pixels=0;
 ULONG stride,bytes,x,y; FontEngineStatus status;
 if(!c || !attr || attr->cb<offsetof(EfsIfiCharAttr,flags)) return -1;
 /* IFI 2.1 requires the row-alignment result in CHARATTR2. Older callers
    pass the 20-byte prefix and already assume DWORD-padded rows. */
 if(attr->cb>=sizeof(*attr)) attr->flags=4;
 if(!glyph(c->file,c->face,c->face->metricsFont,attr->glyph,&g)) return -1;
 if((attr->query&2) && !(c->face->info.flags&FONT_ENGINE_FACE_INFO_OUTLINE)) return -1;
 if(attr->query&2) return outline(c,&g,attr->buffer,attr->length);
 if(!c->renderFont || c->matrix.xx!=c->matrix.yy || c->matrix.xx<=0 || c->matrix.xy || c->matrix.yx) return -1;
 memset(&image,0,sizeof(image)); image.struct_size=sizeof(image); image.version=FONT_ENGINE_ABI_VERSION;
 memset(&options,0,sizeof(options)); options.struct_size=sizeof(options); options.version=FONT_ENGINE_ABI_VERSION;
 /* GRE needs one-bit glyphs; smoothing is handled separately by the hook.
    The engine's TrueType scan converter samples each row/column independently. */
 options.flags=FONT_ENGINE_RENDER_COVERAGE_A8|FONT_ENGINE_RENDER_MONOCHROME|FONT_ENGINE_RENDER_NO_ANTIALIAS;
 options.foreground_rgba=0xffffffffUL; options.palette_index=0xffffffffUL;
 /* Most desktop glyphs fit on the IFI entry stack. A cache hit can instead
    return the engine's pixels directly, including images larger than scratch. */
 if((attr->query&1) && attr->buffer && attr->length) {
   status=api->glyph_image_view(c->file->engine,c->renderFont,g.face_identity,g.glyph_id,
                                &options,&image,scratch,sizeof(scratch),&pixels);
   if(status!=FONT_ENGINE_OK) pixels=0;
 }
 if(!pixels)
   status=api->glyph_image(c->file->engine,c->renderFont,g.face_identity,g.glyph_id,&options,&image,0,0);
 if(status!=FONT_ENGINE_OK && status!=FONT_ENGINE_BUFFER_TOO_SMALL) return -1;
 if(image.width<0 || image.height<0 || image.width>4096 || image.height>4096) return -1;
 /* Color layers are composited by the engine. GRE consumes their alpha mask. */
 if(image.pixel_format!=FONT_ENGINE_PIXEL_COVERAGE_A8 && image.pixel_format!=FONT_ENGINE_PIXEL_RGBA8 &&
    image.pixel_format!=FONT_ENGINE_PIXEL_RGBA8_COLOR) return -1;
 if(image.stride<image.width*(image.pixel_format==FONT_ENGINE_PIXEL_COVERAGE_A8?1:4) ||
    (image.height && (ULONG)image.stride>image.required_bytes/(ULONG)image.height) ||
    (pixels==scratch && image.required_bytes>sizeof(scratch))) return -1;
 stride=((image.width+31)/32)*4; bytes=stride*image.height;
 if((attr->query&4) && metrics) {
   metrics->extent.cx=image.width; metrics->extent.cy=image.height; metrics->ascent=0;
   metrics->origin.x=image.bearing_x*65536L; metrics->origin.y=image.bearing_y*65536L;
 }
 if(!(attr->query&1)) return metrics?sizeof(*metrics):0;
 if(!attr->length) return bytes;
 if(attr->length<bytes || (!attr->buffer && bytes)) return -1;
 if(!bytes) return 0;
 if(!pixels) {
   allocated=efs_ifi_malloc(image.required_bytes); if(!allocated) return -1;
   status=api->glyph_image_view(c->file->engine,c->renderFont,g.face_identity,g.glyph_id,
                                &options,&image,allocated,image.required_bytes,&pixels);
   if(status!=FONT_ENGINE_OK) { efs_ifi_free(allocated); return -1; }
 }
 memset(attr->buffer,0,bytes);
 for(y=0;y<(ULONG)image.height;++y) for(x=0;x<(ULONG)image.width;++x)
   if(pixels[y*image.stride+(image.pixel_format==FONT_ENGINE_PIXEL_COVERAGE_A8?x:x*4+3)]>=128)
     attr->buffer[y*stride+x/8]|=(BYTE)(0x80>>(x&7));
 efs_ifi_free(allocated); return bytes;
}
static LONG full_faces(EfsIfiFile *f,BYTE *buffer,ULONG *length,ULONG *count,ULONG start)
{
 ULONG familyBytes,faceOffset,total,available,limit,required=0,written=0,used=0,i;
 if(!f || !length || !count) return -1;
 available=*length; limit=*count;
 for(i=start;i<f->faceCount;++i) {
   EfsIfiFace *face=f->faces+i;
   familyBytes=(strlen(face->fullFamily)+1+3)&~3UL; faceOffset=8+familyBytes;
   total=(faceOffset+strlen(face->fullFace)+1+3)&~3UL; required+=total;
   if(buffer && written==i-start && written<limit && total<=available-used) {
     memset(buffer+used,0,total); memcpy(buffer+used,&total,4); memcpy(buffer+used+4,&faceOffset,4);
     strcpy((char *)buffer+used+8,face->fullFamily); strcpy((char *)buffer+used+faceOffset,face->fullFace);
     used+=total; ++written;
   }
 }
 *length=required; *count=written; return (LONG)(f->faceCount>start?f->faceCount-start-written:0);
}

typedef struct { ULONG op,a,b,c,d,e,f; } EfsIfiCall;
static LONG execute(EfsIfiCall *r)
{
 switch(r->op) {
 case 0: return load_file((char *)r->a);
 case 1: return query_faces(valid_file((void *)r->a),(EfsIfiMetrics *)r->b,r->c,r->d,r->e);
 case 2: return unload_file(valid_file((void *)r->a));
 case 3: return open_context(valid_file((void *)r->a),r->b);
 case 4: return set_context(valid_context((void *)r->a),(EfsIfiContextInfo *)r->b);
 case 5: return close_context(valid_context((void *)r->a));
 case 6: return face_attr(valid_context((void *)r->a),r->b,(BYTE *)r->c,r->d,(ULONG *)r->e,r->f);
 case 7: return char_attr(valid_context((void *)r->a),(EfsIfiCharAttr *)r->b,(EfsIfiBitmapMetrics *)r->c);
 case 10: return full_faces(valid_file((void *)r->a),(BYTE *)r->b,(ULONG *)r->c,(ULONG *)r->d,r->e);
 }
 return -1;
}
static LONG alternate_stack(void *,LONG (*)(EfsIfiCall *),EfsIfiCall *);
#pragma aux alternate_stack = "push ebx" "mov ebx,esp" "mov esp,eax" "and esp,0xfffffff0" "push ebx" "mov eax,ecx" "call edx" "pop ebx" "mov esp,ebx" "pop ebx" parm [eax] [edx] [ecx] value [eax] modify [eax ecx edx];
static LONG protected_execute(EfsIfiCall *r)
{
 if(setjmp(entryRecovery)) { failed=1; return -1; }
 return execute(r);
}
static LONG dispatch(EfsIfiCall *r)
{
 LONG result;
 if(busy || failed) return -1;
 busy=1;
 if(!entryStack) entryStack=efs_ifi_malloc(EFS_IFI_STACK);
 if(!api) api=font_engine_get_abi(FONT_ENGINE_ABI_VERSION);
 if(!entryStack || !api) { busy=0; return -1; }
 result=alternate_stack(entryStack+EFS_IFI_STACK-32,protected_execute,r); busy=0; return result;
}
static void *APIENTRY efs_load(PSZ path) { EfsIfiCall r; memset(&r,0,sizeof(r)); r.op=0; r.a=(ULONG)path; return (void *)dispatch(&r); }
static LONG APIENTRY efs_faces(void *f,EfsIfiMetrics *m,ULONG size,ULONG count,ULONG first) { EfsIfiCall r; memset(&r,0,sizeof(r)); r.op=1; r.a=(ULONG)f; r.b=(ULONG)m; r.c=size; r.d=count; r.e=first; return dispatch(&r); }
static LONG APIENTRY efs_unload(void *f) { EfsIfiCall r; memset(&r,0,sizeof(r)); r.op=2; r.a=(ULONG)f; return dispatch(&r); }
static void *APIENTRY efs_open(void *f,ULONG index) { EfsIfiCall r; memset(&r,0,sizeof(r)); r.op=3; r.a=(ULONG)f; r.b=index; return (void *)dispatch(&r); }
static LONG APIENTRY efs_set(void *c,EfsIfiContextInfo *info) { EfsIfiCall r; memset(&r,0,sizeof(r)); r.op=4; r.a=(ULONG)c; r.b=(ULONG)info; return dispatch(&r); }
static LONG APIENTRY efs_close(void *c) { EfsIfiCall r; memset(&r,0,sizeof(r)); r.op=5; r.a=(ULONG)c; return dispatch(&r); }
static LONG APIENTRY efs_face_attr(void *c,ULONG query,BYTE *buffer,ULONG size,ULONG *indices,ULONG start) { EfsIfiCall r; memset(&r,0,sizeof(r)); r.op=6; r.a=(ULONG)c; r.b=query; r.c=(ULONG)buffer; r.d=size; r.e=(ULONG)indices; r.f=start; return dispatch(&r); }
static LONG APIENTRY efs_char_attr(void *c,EfsIfiCharAttr *a,EfsIfiBitmapMetrics *m) { EfsIfiCall r; memset(&r,0,sizeof(r)); r.op=7; r.a=(ULONG)c; r.b=(ULONG)a; r.c=(ULONG)m; return dispatch(&r); }
static LONG APIENTRY efs_convert(PSZ a,PSZ b,PSZ c) { (void)a; (void)b; (void)c; return -1; }
static LONG APIENTRY efs_full_faces(void *f,void *b,ULONG *size,ULONG *count,ULONG first) { EfsIfiCall r; memset(&r,0,sizeof(r)); r.op=10; r.a=(ULONG)f; r.b=(ULONG)b; r.c=(ULONG)size; r.d=(ULONG)count; r.e=first; return dispatch(&r); }
static EfsIfiDispatch entries={efs_load,efs_faces,efs_unload,efs_open,efs_set,efs_close,efs_face_attr,efs_char_attr,0,efs_convert,efs_full_faces};
EfsIfiHeader EfsIfiDriverHeader={sizeof(EfsIfiHeader),"OS/2 FONT DRIVER","eFontSmooth Font Engine",21,1,&entries};
ULONG APIENTRY EfsIfiInitialize(ULONG module,ULONG flag)
{
 (void)module;
 if(!flag) ++attachments;
 else if(attachments && !--attachments) {
   efs_ifi_release_allocations();
   files=0; fileClock=0; memset(contexts,0,sizeof(contexts));
   entryStack=0; api=0; busy=0; failed=0;
 }
 return 1;
}
