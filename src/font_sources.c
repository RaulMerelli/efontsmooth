/* Select installed SFNT faces by their own names; capture exact native strikes
   for device/bitmap/private formats. No cross-family fallback is permitted. */
#define INCL_DOS
#define INCL_WIN
#define INCL_GPI
#define INCL_DEV
#include <os2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "font_engine_host.h"
#include "font_sources.h"
#include "codepages.h"
#include "gre.h"
#include "named_instance.h"
#include "fontengine/core/FontEnginePfmCodepage.h"
#include "fontengine/abi/FontEngineReaderAbi.h"

#define NAME_CAP 128
typedef struct {
    char path[CCHMAXPATH];
    unsigned index,weight;
    int italic;
    unsigned short family[NAME_CAP],legacy[NAME_CAP],full[NAME_CAP];
    unsigned fnt_vector,fnt_first,fnt_last,fnt_default,fnt_charset;
    double fnt_em;
    LONG fnt_widths[256];
} InstalledFace;
static InstalledFace *installed;
static unsigned installed_count,installed_capacity;
static int catalog_ready;
static int reserve_face(void)
{
    InstalledFace *grown;
    unsigned capacity;
    if(installed_count<installed_capacity) return 1;
    if(installed_capacity>0x3fffffffU/sizeof(*installed)/2) return 0;
    capacity=installed_capacity?installed_capacity*2:64;
    grown=realloc(installed,(size_t)capacity*sizeof(*installed));
    if(!grown) return 0;
    installed=grown; installed_capacity=capacity; return 1;
}
static unsigned u16be(const unsigned char *p) { return ((unsigned)p[0]<<8)|p[1]; }
static unsigned long u32be(const unsigned char *p) { return ((unsigned long)p[0]<<24)|((unsigned long)p[1]<<16)|((unsigned long)p[2]<<8)|p[3]; }
static int read_at(FILE *f,unsigned long offset,void *out,unsigned long size)
{ return fseek(f,(long)offset,SEEK_SET)==0 && fread(out,1,(size_t)size,f)==size; }
static unsigned short fold(unsigned short c) { return c>='A'&&c<='Z'?(unsigned short)(c+32):c; }
static int same_name(const unsigned short *wide,const char *native)
{
    unsigned i;
    for(i=0;i<32 && native[i];++i) if(fold(wide[i])!=fold(efs_cp850[(unsigned char)native[i]])) return 0;
    return i>0 && (!wide[i] || i==31 || i==32);
}
static void catalog_instances(InstalledFace *face,const EfsVariationDirectory *dir)
{
    unsigned i,j;
    char family[NAME_CAP],full[NAME_CAP];
    EfsCoordinates coords;
    for(j=0;j<NAME_CAP-1 && face->family[j];++j)
        family[j]=face->family[j]<128?(char)face->family[j]:'?';
    family[j]=0;
    for(i=0;i<dir->instances && i<256;++i) {
        if(!efs_instance(dir,i,family,full,sizeof(full),&coords)) continue;
        if(!reserve_face()) break;
        installed[installed_count]=*face;
        for(j=0;full[j];++j) installed[installed_count].full[j]=(unsigned char)full[j];
        installed[installed_count].full[j]=0;
        for(j=0;j<coords.count;++j) if(coords.axis[j].tag==0x77676874UL)
            installed[installed_count].weight=(unsigned)(coords.axis[j].value+0.5);
        ++installed_count;
    }
}
static void sfnt_face(FILE *f,const char *path,unsigned index,unsigned long offset)
{
    unsigned char head[12],record[16],small[64],*names=0;
    unsigned tables,i,count,storage,j,platform,id,length,position,encoding,rank;
    unsigned ranks[3]={0,0,0};
    unsigned long name_off=0,name_size=0,os2_off=0,head_off=0,fvar_off=0,fvar_size=0;
    InstalledFace face;
    unsigned short *dest;
    if(!read_at(f,offset,head,12)) return;
    if(u32be(head)!=0x00010000UL && memcmp(head,"OTTO",4) && memcmp(head,"true",4)) return;
    tables=u16be(head+4); if(tables>128) return;
    for(i=0;i<tables;++i) {
        if(!read_at(f,offset+12+i*16,record,16)) return;
        if(!memcmp(record,"name",4)) { name_off=u32be(record+8); name_size=u32be(record+12); }
        if(!memcmp(record,"fvar",4)) { fvar_off=u32be(record+8); fvar_size=u32be(record+12); }
        if(!memcmp(record,"OS/2",4)) os2_off=u32be(record+8);
        if(!memcmp(record,"head",4)) head_off=u32be(record+8);
    }
    if(!name_off || name_size<6 || name_size>1048576UL) return;
    names=malloc((size_t)name_size); if(!names) return;
    if(!read_at(f,name_off,names,name_size)) { free(names); return; }
    count=u16be(names+2); storage=u16be(names+4);
    if(6UL+count*12UL>name_size) { free(names); return; }
    memset(&face,0,sizeof(face)); strcpy(face.path,path); face.index=index; face.weight=400;
    if(os2_off && read_at(f,os2_off,small,64)) {
        face.weight=u16be(small+4);
        face.italic=(u16be(small+62)&1)!=0;
    } else if(head_off && read_at(f,head_off,small,46)) {
        face.weight=(u16be(small+44)&1)?700:400; face.italic=(u16be(small+44)&2)!=0;
    }
    for(i=0;i<count;++i) {
        unsigned char *p=names+6+i*12;
        platform=u16be(p); encoding=u16be(p+2); id=u16be(p+6); length=u16be(p+8); position=u16be(p+10);
        if(id!=1 && id!=4 && id!=16) continue;
        j=id==1?0:id==16?1:2;
        rank=(platform==3 && (encoding==1 || encoding==10))?4:platform==0?3:platform==1?1:0;
        if(u16be(p+4)==0x409 && rank) ++rank;
        if(!rank || rank<ranks[j] || storage+(unsigned long)position+length>name_size) continue;
        dest=j==0?face.legacy:j==1?face.family:face.full;
        memset(dest,0,NAME_CAP*sizeof(*dest));
        if(platform==0 || platform==3) {
            unsigned n=length/2; if(n>=NAME_CAP) n=NAME_CAP-1;
            for(j=0;j<n;++j) dest[j]=(unsigned short)u16be(names+storage+position+j*2);
        } else {
            unsigned n=length; if(n>=NAME_CAP) n=NAME_CAP-1;
            for(j=0;j<n;++j) dest[j]=names[storage+position+j];
        }
        j=id==1?0:id==16?1:2; ranks[j]=rank;
    }
    if(!face.family[0]) memcpy(face.family,face.legacy,sizeof(face.family));
    if((face.family[0] || face.full[0]) && reserve_face()) installed[installed_count++]=face;
    if(fvar_off && fvar_size>=16 && fvar_size<=1048576UL) {
        unsigned char *v=malloc(fvar_size);
        EfsVariationDirectory dir;
        memset(&dir,0,sizeof(dir)); dir.names=names; dir.names_size=name_size;
        if(v && read_at(f,fvar_off,v,fvar_size) && efs_variation_records(v,fvar_size,&dir)) catalog_instances(&face,&dir);
        free(v);
    }
    free(names);
}
typedef struct { unsigned char *bytes; uint32_t size; } CatalogSource;
static FontEngineStatus catalog_count(void *p,uint32_t *n)
{ (void)p; *n=1; return FONT_ENGINE_OK; }
static FontEngineStatus catalog_at(void *p,uint32_t i,FontEngineHostSource *s)
{ (void)p; if(i) return FONT_ENGINE_NOT_FOUND; s->identity=1; s->flags=FONT_ENGINE_HOST_SOURCE_SYSTEM; return FONT_ENGINE_OK; }
static uint64_t catalog_generation(void *p) { (void)p; return 1; }
static FontEngineStatus catalog_read(void *p,uint64_t id,unsigned char *out,uint32_t cap,uint32_t *n)
{
    CatalogSource *s=p; if(id!=1) return FONT_ENGINE_NOT_FOUND;
    *n=s->size; if(!out && !cap) return FONT_ENGINE_OK;
    if(cap<s->size) return FONT_ENGINE_BUFFER_TOO_SMALL;
    memcpy(out,s->bytes,s->size); return FONT_ENGINE_OK;
}
static void fnt_vector_widths(const CatalogSource *source,unsigned face_index,InstalledFace *face)
{
    const FontEngineReaderAbi *reader=font_engine_reader_get_abi(FONT_ENGINE_READER_ABI_VERSION);
    FontEngineWindowsFntView *view=0; FontEngineWindowsFonView *fon=0;
    FontEngineWindowsFonInfo container; FontEngineWindowsFonResourceInfo resource;
    FontEngineWindowsFntInfo info; uint32_t i,valid=0,n,code; int32_t advance;
    if(!reader) return;
    if(reader->open_windows_fnt(source->bytes,source->size,&view)!=FONT_ENGINE_OK) {
        if(reader->windows_fon.open(source->bytes,source->size,&fon)!=FONT_ENGINE_OK) return;
        memset(&container,0,sizeof(container)); container.struct_size=sizeof(container); container.version=FONT_ENGINE_READER_ABI_VERSION;
        if(reader->windows_fon.info(fon,&container)==FONT_ENGINE_OK) for(i=0;i<container.font_resource_count;++i) {
            memset(&resource,0,sizeof(resource)); resource.struct_size=sizeof(resource); resource.version=FONT_ENGINE_READER_ABI_VERSION;
            if(reader->windows_fon.font_resource(fon,i,&resource)!=FONT_ENGINE_OK || resource.payload_offset>source->size || resource.payload_size>source->size-resource.payload_offset) break;
            if(reader->open_windows_fnt(source->bytes+resource.payload_offset,resource.payload_size,&view)!=FONT_ENGINE_OK) continue;
            if(valid++==face_index) break;
            reader->close_windows_fnt(view); view=0;
        }
    }
    if(view) {
        memset(&info,0,sizeof(info)); info.struct_size=sizeof(info); info.version=FONT_ENGINE_READER_ABI_VERSION;
        if(reader->windows_fnt_info(view,&info)==FONT_ENGINE_OK && info.last_codepoint<256) {
            face->fnt_first=info.first_codepoint; face->fnt_last=info.last_codepoint;
            face->fnt_default=info.default_codepoint; face->fnt_charset=info.character_set; face->fnt_em=info.pixel_height;
            face->fnt_vector=1;
            for(code=info.first_codepoint;code<=info.last_codepoint;++code) {
                FontEngineStatus status=reader->windows_fnt_vector_outline(view,code,0,0,&n,&advance);
                if(status!=FONT_ENGINE_OK && status!=FONT_ENGINE_BUFFER_TOO_SMALL) { face->fnt_vector=0; break; }
                face->fnt_widths[code]=advance;
            }
        }
        reader->close_windows_fnt(view);
    }
    if(fon) reader->windows_fon.close(fon);
}
static void container_faces_on_worker(FILE *f,const char *path)
{
    CatalogSource source; FontEngineHostAbi host; FontEngine *engine;
    FontEngineFaceInfo info; uint32_t count=0,i,n; long size;
    const FontEngineAbi *api=font_engine_get_abi(FONT_ENGINE_ABI_VERSION);
    if(!api || fseek(f,0,SEEK_END) || (size=ftell(f))<12 || size>64L*1024*1024) return;
    source.size=(uint32_t)size; source.bytes=malloc((size_t)size); if(!source.bytes) return;
    rewind(f); if(fread(source.bytes,1,(size_t)size,f)!=(size_t)size) { free(source.bytes); return; }
    memset(&host,0,sizeof(host)); host.struct_size=sizeof(host); host.version=FONT_ENGINE_HOST_ABI_VERSION;
    host.context=&source; host.source_count=catalog_count; host.source_at=catalog_at; host.read_source=catalog_read;
    host.catalog_generation=catalog_generation;
    engine=api->create(&host);
    if(engine && api->source_face_count(engine,1,&count)==FONT_ENGINE_OK && count<=256) {
        for(i=0;i<count;++i) {
            InstalledFace face;
            memset(&info,0,sizeof(info)); info.struct_size=sizeof(info); info.version=FONT_ENGINE_ABI_VERSION;
            if(api->source_face_info(engine,1,i,&info)!=FONT_ENGINE_OK || !(info.flags&FONT_ENGINE_FACE_INFO_OUTLINE)) continue;
            memset(&face,0,sizeof(face)); strcpy(face.path,path); face.index=i;
            face.weight=info.weight; face.italic=info.style!=FONT_ENGINE_STYLE_NORMAL;
            if(api->source_face_name(engine,1,i,FONT_ENGINE_NAME_FAMILY,face.family,NAME_CAP-1,&n)!=FONT_ENGINE_OK) continue;
            memcpy(face.legacy,face.family,sizeof(face.family));
            api->source_face_name(engine,1,i,FONT_ENGINE_NAME_FULL,face.full,NAME_CAP-1,&n);
            fnt_vector_widths(&source,i,&face);
            if(!reserve_face()) break;
            installed[installed_count++]=face;
            if(info.flags&FONT_ENGINE_FACE_INFO_VARIABLE) {
                unsigned char *decoded=0; EfsVariationDirectory dir;
                if(efs_variations(source.bytes,source.size,i,&dir,&decoded)) catalog_instances(&face,&dir);
                free(decoded);
            }
        }
    }
    if(engine) api->destroy(engine); free(source.bytes);
}
typedef struct { FILE *file; const char *path; } CatalogJob;
static int catalog_work(void *arg)
{
    CatalogJob *job=arg;
    container_faces_on_worker(job->file,job->path);
    return 1;
}
static void container_faces(FILE *f,const char *path)
{
    CatalogJob job;
    /* Container readers and decompressors must not run on the application's
       small GUI stack. The hook mutex serializes catalog construction; this
       worker uses only file/engine APIs, so it cannot call back into PM. */
    job.file=f; job.path=path;
    efs_engine_work(catalog_work,&job);
}
static void catalog_file(const char *path)
{
    FILE *f;
    unsigned char head[12],word[4];
    unsigned long count,i,offset;
    const char *suffix=strrchr(path,'.');
    if(!suffix || (stricmp(suffix,".ttf") && stricmp(suffix,".otf") && stricmp(suffix,".ttc") &&
       stricmp(suffix,".otc") && stricmp(suffix,".woff") && stricmp(suffix,".woff2") &&
       stricmp(suffix,".eot") && stricmp(suffix,".fon") && stricmp(suffix,".fnt"))) return;
    for(i=0;i<installed_count;++i) if(!stricmp(installed[i].path,path)) return;
    f=fopen(path,"rb"); if(!f) return;
    if(read_at(f,0,head,12)) {
        if(!memcmp(head,"ttcf",4)) {
            count=u32be(head+8); if(count>256) count=0;
            for(i=0;i<count;++i) {
                if(!read_at(f,12+i*4,word,4)) break;
                offset=u32be(word); sfnt_face(f,path,(unsigned)i,offset);
            }
        } else if(!memcmp(head,"wOFF",4) || !memcmp(head,"wOF2",4) || !stricmp(suffix,".eot") ||
                  !stricmp(suffix,".fon") || !stricmp(suffix,".fnt")) container_faces(f,path);
        else sfnt_face(f,path,0,0);
    }
    fclose(f);
}
static void build_catalog(void)
{
    ULONG size=0;
    char *keys,*p,path[CCHMAXPATH];
    installed_count=0; catalog_ready=1;
    if(!PrfQueryProfileSize(HINI_USERPROFILE,"PM_Fonts",0,&size) || !size || size>1048576UL) return;
    keys=calloc((size_t)size+2,1); if(!keys) return;
    PrfQueryProfileString(HINI_USERPROFILE,"PM_Fonts",0,"",keys,size+1);
    for(p=keys; *p && p<keys+size; p+=strlen(p)+1) {
        if(PrfQueryProfileString(HINI_USERPROFILE,"PM_Fonts",p,"",path,sizeof(path))>1) catalog_file(path);
    }
    free(keys);
}
static unsigned native_weight(const FONTMETRICS *fm)
{
    static const unsigned weights[]={400,100,200,300,350,400,600,700,800,900};
    if(fm->fsSelection&FM_SEL_BOLD) return 700;
    return fm->usWeightClass<10?weights[fm->usWeightClass]:400;
}
static int fnt_width_match(HDC dc,const FONTMETRICS *fm,const InstalledFace *face)
{
    static char text[223]; static POINTL positions[224]; POINTL start={0,0};
    unsigned i,code,scalar,source; double expected,actual;
    if(!face->fnt_vector || face->fnt_em<=0) return 0;
    for(i=0;i<223;++i) text[i]=(char)(i+32+(i>=95));
    if(!GreQueryCharPositions(dc,&start,CHS_START_XY,223,text,0,positions)) return 0;
    for(i=0;i<223;++i) {
        scalar=fm->usCodePage==437?efs_cp437[(unsigned char)text[i]]:efs_cp850[(unsigned char)text[i]];
        source=face->fnt_default;
        for(code=face->fnt_first;code<=face->fnt_last;++code)
            if(font_engine_windows_fnt_codepoint(face->fnt_charset,850,code)==scalar) {source=code; break;}
        expected=face->fnt_widths[source]*fm->lEmHeight/face->fnt_em;
        actual=positions[i+1].x-positions[i].x;
        if(actual<expected-1.05 || actual>expected+1.05 || positions[i+1].y!=positions[i].y) return 0;
    }
    return 1;
}
static int public_font_match(LONG match)
{
    HPS ps=WinGetPS(HWND_DESKTOP); FONTMETRICS *fonts=0; LONG count=0,total,i; int found=0;
    if(!ps) return 0;
    total=GpiQueryFonts(ps,QF_PUBLIC,0,&count,sizeof(FONTMETRICS),0);
    if(total>0 && total<65536) fonts=malloc((size_t)total*sizeof(*fonts));
    if(fonts) {
        count=total; GpiQueryFonts(ps,QF_PUBLIC,0,&count,sizeof(*fonts),fonts);
        for(i=0;i<count;++i) if(fonts[i].lMatch==match) { found=1; break; }
        free(fonts);
    }
    WinReleasePS(ps); return found;
}
static int installed_source(HDC dc,const FONTMETRICS *fm,NativeFontSource *out)
{
    unsigned i,weight=native_weight(fm);
    int score,best=-1,best_score=-100000,ambiguous=0,italic=(fm->fsSelection&FM_SEL_ITALIC)!=0;
    FILE *f;
    long length;
    if(!catalog_ready) build_catalog();
    for(i=0;i<installed_count;++i) {
        InstalledFace *face=&installed[i];
        int full=same_name(face->full,fm->szFacename);
        if(!full && !same_name(face->family,fm->szFamilyname) && !same_name(face->legacy,fm->szFamilyname)) continue;
        score=(full?10000:1000)-abs((int)weight-(int)face->weight)-(italic!=face->italic?1000:0);
        if(score>best_score) { best=(int)i; best_score=score; ambiguous=0; }
        else if(score==best_score && best>=0 && (stricmp(installed[best].path,face->path) || installed[best].index!=face->index)) ambiguous=1;
    }
    if(best<0) return 0;
    if(installed[best].fnt_vector && !public_font_match(fm->lMatch)) return 0;
    if(ambiguous) {
        int selected=-1;
        /* Disambiguate vector resources using their complete current-codepage
           advance table. Ties remain native; no arbitrary version is chosen. */
        for(i=0;i<installed_count;++i) {
            InstalledFace *face=installed+i;
            int full=same_name(face->full,fm->szFacename);
            if(!full && !same_name(face->family,fm->szFamilyname) && !same_name(face->legacy,fm->szFamilyname)) continue;
            score=(full?10000:1000)-abs((int)weight-(int)face->weight)-(italic!=face->italic?1000:0);
            if(score!=best_score || !fnt_width_match(dc,fm,face)) continue;
            if(selected>=0) return 0;
            selected=i;
        }
        if(selected<0) return 0;
        best=selected;
    }
    f=fopen(installed[best].path,"rb"); if(!f) return 0;
    if(fseek(f,0,SEEK_END) || (length=ftell(f))<12 || length>64L*1024*1024) { fclose(f); return 0; }
    rewind(f); out->bytes=malloc((size_t)length);
    if(!out->bytes || fread(out->bytes,1,(size_t)length,f)!=(size_t)length) {
        if(out->bytes) free(out->bytes); out->bytes=0; fclose(f); return 0;
    }
    fclose(f); out->size=(unsigned long)length; out->face_index=installed[best].index;
    out->bitmap=0; out->request_em=fm->lEmHeight; out->weight=weight; out->italic=italic;
    sprintf(out->description,"%s:%s#%u",installed[best].fnt_vector?"fnt-vector":"sfnt",installed[best].path,installed[best].index);
    return 1;
}

typedef struct { char *bytes; size_t length,capacity; } TextBuffer;
static int append(TextBuffer *b,const char *fmt,...)
{
    char temp[1024]; size_t n; char *grown; va_list args;
    va_start(args,fmt); vsprintf(temp,fmt,args); va_end(args); n=strlen(temp);
    if(b->length+n+1>b->capacity) {
        size_t cap=b->capacity?b->capacity*2:32768;
        while(cap<b->length+n+1) cap*=2;
        if(cap>4UL*1024*1024) return 0;
        grown=realloc(b->bytes,cap); if(!grown) return 0;
        b->bytes=grown; b->capacity=cap;
    }
    memcpy(b->bytes+b->length,temp,n+1); b->length+=n; return 1;
}
static int same_metrics(const FONTMETRICS *a,const FONTMETRICS *b)
{
    return !stricmp(a->szFamilyname,b->szFamilyname) && !stricmp(a->szFacename,b->szFacename) &&
           a->lEmHeight==b->lEmHeight && a->lAveCharWidth==b->lAveCharWidth &&
           a->lMaxBaselineExt==b->lMaxBaselineExt &&
           !((a->fsSelection^b->fsSelection)&(FM_SEL_BOLD|FM_SEL_ITALIC));
}
static int capture_source(HDC original,const FONTMETRICS *fm,const unsigned char *requested,NativeFontSource *out)
{
    HAB hab=WinQueryAnchorBlock(HWND_DESKTOP);
    HDC dc=0; HPS ps=0; HBITMAP bitmap=0,previous=0;
    BITMAPINFOHEADER2 header;
    static BITMAPINFO2 bmi;
    FONTMETRICS actual; FATTRS attrs; SIZEF box; SIZEL size;
    TextBuffer text={0,0,0};
    unsigned char *bits=0,ch,byte;
    LONG w,h,stride,baseline,x,y,left,right,bottom,top,advance,row,columns,col;
    POINTL start,positions[2]; RECTL rect;
    unsigned c,code,glyph_count=0; int ok=0;
    FILE *log;
    const char *stage="initial";
    c=0;
    if(!hab || fm->lEmHeight<5 || fm->lEmHeight>96) return 0;
    for(c=32;c<256;++c) if(c!=127 && requested[c]) ++glyph_count;
    if(!glyph_count) return 0;
    c=0;
    w=fm->lMaxCharInc+16; h=fm->lMaxBaselineExt+8;
    if(w<16) w=16;
    if(h<fm->lEmHeight+8) h=fm->lEmHeight+8;
    if(w>256 || h>256) return 0;
    baseline=fm->lMaxDescender+4; stride=(w*3+3)&~3L;
    stage="DevOpenDC"; dc=DevOpenDC(hab,OD_MEMORY,"*",0,0,original); if(!dc) goto done;
    size.cx=w; size.cy=h;
    stage="GpiCreatePS"; ps=GpiCreatePS(hab,dc,&size,PU_PELS|GPIF_DEFAULT|GPIT_MICRO|GPIA_ASSOC); if(!ps) goto done;
    /* Capture through the normal color-device path. PM's monochrome memory
       blitter does not handle every native raster-font realization safely. */
    memset(&header,0,sizeof(header)); header.cbFix=sizeof(header); header.cx=w; header.cy=h; header.cPlanes=1; header.cBitCount=24;
    stage="GpiCreateBitmap"; bitmap=GpiCreateBitmap(ps,&header,0,0,0); if(!bitmap) goto done;
    previous=GpiSetBitmap(ps,bitmap);
    if(previous==HBM_ERROR) goto done;
    memset(&attrs,0,sizeof(attrs)); attrs.usRecordLength=sizeof(attrs); attrs.lMatch=fm->lMatch;
    strncpy(attrs.szFacename,fm->szFacename,FACESIZE-1); attrs.usCodePage=fm->usCodePage;
    attrs.fsSelection=fm->fsSelection&(FM_SEL_BOLD|FM_SEL_ITALIC);
    attrs.lMaxBaselineExt=fm->lMaxBaselineExt; attrs.lAveCharWidth=fm->lAveCharWidth;
    if(fm->fsDefn&FM_DEFN_OUTLINE) attrs.fsFontUse=FATTR_FONTUSE_OUTLINE;
    stage="GpiCreateLogFont"; if(GpiCreateLogFont(ps,0,1,&attrs)==GPI_ERROR || !GpiSetCharSet(ps,1)) goto done;
    if(fm->fsDefn&FM_DEFN_OUTLINE) {
        box.cx=MAKEFIXED(fm->lEmInc>0?fm->lEmInc:fm->lEmHeight,0); box.cy=MAKEFIXED(fm->lEmHeight,0);
        if(!GpiSetCharBox(ps,&box)) goto done;
    }
    stage="font metrics"; memset(&actual,0,sizeof(actual));
    if(!GpiQueryFontMetrics(ps,sizeof(actual),&actual) || !same_metrics(fm,&actual)) {
        log=fopen("C:\\EFSFONTS.LOG","a");
        if(log) { fprintf(log,"capture rejected requested=%s/%s em=%ld ave=%ld got=%s/%s em=%ld ave=%ld\n",fm->szFamilyname,fm->szFacename,fm->lEmHeight,fm->lAveCharWidth,actual.szFamilyname,actual.szFacename,actual.lEmHeight,actual.lAveCharWidth); fclose(log); }
        goto done;
    }
    bits=malloc((size_t)(stride*h)); if(!bits) goto done;
    if(!append(&text,"STARTFONT 2.1\nFONT OS2_NATIVE_BITMAP\nSIZE %ld 96 96\nFONTBOUNDINGBOX %ld %ld 0 %ld\nSTARTPROPERTIES 5\nFONT_ASCENT %ld\nFONT_DESCENT %ld\nPIXEL_SIZE %ld\nCHARSET_REGISTRY \"ISO10646\"\nCHARSET_ENCODING \"1\"\nENDPROPERTIES\nCHARS %u\n",h*72/96,w,h,-baseline,h-baseline,baseline,h,glyph_count)) goto done;
    rect.xLeft=rect.yBottom=0; rect.xRight=w; rect.yTop=h;
    start.x=4; start.y=baseline;
    for(c=32;c<256;++c) {
        /* Capture only the printable characters actually requested. Native
           fallback for an unused character must not affect this draw. */
        if(c==127 || !requested[c]) continue;
        stage="glyph capture";
        ch=(unsigned char)c;
        if(!WinFillRect(ps,&rect,CLR_BLACK) || GpiSetColor(ps,CLR_WHITE)==CLR_ERROR) goto done;
        GpiSetBackMix(ps,BM_LEAVEALONE); GpiSetMix(ps,FM_OVERPAINT);
        if(!GpiQueryCharStringPosAt(ps,&start,0,1,(PCH)&ch,0,positions)) goto done;
        advance=positions[1].x-positions[0].x;
        if(GpiCharStringAt(ps,&start,1,(PCH)&ch)==GPI_ERROR) goto done;
        memset(&bmi,0,sizeof(bmi)); memcpy(&bmi,&header,sizeof(header));
        if(GpiQueryBitmapBits(ps,0,h,bits,&bmi)!=h) goto done;
        left=w; right=-1; bottom=h; top=-1;
        for(y=0;y<h;++y) for(x=0;x<w;++x) if(bits[y*stride+x*3] || bits[y*stride+x*3+1] || bits[y*stride+x*3+2]) {
            if(x<left) left=x; if(x>right) right=x;
            if(y<bottom) bottom=y; if(y>top) top=y;
        }
        code=fm->usCodePage==437?efs_cp437[c]:efs_cp850[c];
        if(right<left) { left=4; right=3; bottom=baseline; top=baseline-1; }
        if(!append(&text,"STARTCHAR U%04X\nENCODING %u\nSWIDTH %ld 0\nDWIDTH %ld 0\nBBX %ld %ld %ld %ld\nBITMAP\n",code,code,advance*1000/h,advance,right-left+1,top-bottom+1,left-4,bottom-baseline)) goto done;
        columns=(right-left+8)/8;
        for(row=top;row>=bottom;--row) {
            for(col=0;col<columns;++col) {
                byte=0;
                for(x=0;x<8;++x) {
                    LONG px=left+col*8+x;
                    if(px<=right && (bits[row*stride+px*3] || bits[row*stride+px*3+1] || bits[row*stride+px*3+2])) byte|=(unsigned char)(0x80>>x);
                }
                if(!append(&text,"%02X",byte)) goto done;
            }
            if(!append(&text,"\n")) goto done;
        }
        if(!append(&text,"ENDCHAR\n")) goto done;
        out->captured[c]=1;
    }
    if(!append(&text,"ENDFONT\n")) goto done;
    out->bytes=(unsigned char *)text.bytes; out->size=(unsigned long)text.length; text.bytes=0;
    out->face_index=0; out->bitmap=1; out->request_em=h;
    out->weight=native_weight(fm); out->italic=(fm->fsSelection&FM_SEL_ITALIC)!=0;
    sprintf(out->description,"native-strike:%s match=%ld em=%ld glyphs=%u",fm->szFacename,fm->lMatch,fm->lEmHeight,glyph_count);
    ok=1;
done:
    if(!ok) {
        log=fopen("C:\\EFSFONTS.LOG","a");
        if(log) { fprintf(log,"capture failed face=%s stage=%s char=%u error=%lx\n",fm->szFacename,stage,c,hab?(ULONG)WinGetLastError(hab):0); fclose(log); }
    }
    if(bits) free(bits); if(text.bytes) free(text.bytes);
    if(ps) { GpiSetCharSet(ps,0); GpiDeleteSetId(ps,1); if(bitmap && previous!=HBM_ERROR) GpiSetBitmap(ps,previous); }
    if(bitmap) GpiDeleteBitmap(bitmap);
    if(ps) GpiDestroyPS(ps); if(dc) DevCloseDC(dc);
    return ok;
}
int native_font_source(HDC dc,const FONTMETRICS *fm,const unsigned char *requested,NativeFontSource *out)
{
    memset(out,0,sizeof(*out));
    if((fm->fsDefn&FM_DEFN_OUTLINE) && installed_source(dc,fm,out)) return 1;
    return capture_source(dc,fm,requested,out);
}
