/* Bind EFS to the font selected in the native presentation space. */
#define INCL_DOS
#define INCL_DOSERRORS
#define INCL_WIN
#define INCL_GPI
#include <os2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <process.h>
#include "font_engine_host.h"
#include "font_sources.h"
#include "named_instance.h"
const FontEngineAbi *efs_api;
FontEngine *efs_engine;

typedef struct {
    int used;
    unsigned long identity;
    FONTMETRICS native;
    NativeFontSource source;
    FontEngineHostAbi host;
    FontEngine *engine;
    FontEngineFont *font;
    uint64_t primary;
} FontBinding;
typedef struct {
    uint32_t codepoint,epoch,foreground;
    unsigned long binding;
    double advance;
    FontEngineGlyphImageInfo info;
    unsigned char *pixels;
} CachedGlyph;
static FontBinding bindings[16];
static FontBinding *current;
static unsigned next_binding,next_glyph;
static unsigned long next_identity=1;
static uint32_t cache_epoch=1;
static CachedGlyph glyph_cache[512];
static FontEngineStatus source_count(void *ctx,uint32_t *count)
{ (void)ctx; *count=1; return FONT_ENGINE_OK; }
static FontEngineStatus source_at(void *ctx,uint32_t index,FontEngineHostSource *source)
{
    (void)ctx; if(index) return FONT_ENGINE_NOT_FOUND;
    source->identity=1; source->flags=FONT_ENGINE_HOST_SOURCE_SYSTEM; return FONT_ENGINE_OK;
}
static FontEngineStatus read_source(void *ctx,uint64_t identity,unsigned char *out,uint32_t cap,uint32_t *required)
{
    FontBinding *b=(FontBinding *)ctx;
    if(identity!=1 || !b->source.bytes) return FONT_ENGINE_NOT_FOUND;
    *required=(uint32_t)b->source.size;
    if(!out && !cap) return FONT_ENGINE_OK;
    if(cap<*required) return FONT_ENGINE_BUFFER_TOO_SMALL;
    memcpy(out,b->source.bytes,*required); return FONT_ENGINE_OK;
}
static uint64_t generation(void *ctx) { (void)ctx; return 1; }
int efs_engine_init(void)
{
    if(!efs_api) efs_api=font_engine_get_abi(FONT_ENGINE_ABI_VERSION);
    return efs_api && efs_api->create && efs_api->set_face_properties && efs_api->font_info;
}
static void release_binding(FontBinding *b)
{
    if(b->font) efs_api->release_font(b->engine,b->font);
    if(b->engine) efs_api->destroy(b->engine);
    if(b->source.bytes) free(b->source.bytes);
    memset(b,0,sizeof(*b));
}
static int release_binding_work(void *arg)
{
    release_binding((FontBinding *)arg); return 1;
}
static int prepare_binding_work(void *arg)
{
    /* Internal identity key isolates one face in a TTC/resource, without
       substituting any other font. Source bytes are verified separately. */
    static const uint16_t key[]={'O','S','2',' ','S','e','l','e','c','t','e','d',' ','F','a','c','e'};
    FontBinding *b=arg;
    const FONTMETRICS *metrics=&b->native;
    FontEngineFaceProperties properties;
    FontEngineFontRequest request;
    FontEngineFontInfo info;
    FontEngineFamily family;
    unsigned char *decoded=0;
    EfsVariationDirectory dir;
    EfsCoordinates coords;
    char full[128];
    unsigned idx;
    b->host.struct_size=sizeof(b->host); b->host.version=FONT_ENGINE_HOST_ABI_VERSION;
    b->host.context=b; b->host.source_count=source_count; b->host.source_at=source_at;
    b->host.read_source=read_source; b->host.catalog_generation=generation;
    b->engine=efs_api->create(&b->host); if(!b->engine) goto fail;
    memset(&properties,0,sizeof(properties)); properties.struct_size=sizeof(properties); properties.version=FONT_ENGINE_ABI_VERSION;
    properties.flags=FONT_ENGINE_FACE_HAS_FAMILY; properties.family=key; properties.family_length=sizeof(key)/sizeof(key[0]);
    if(b->source.bitmap) {
        /* These styles are already baked into the exact native strike. */
        properties.flags|=FONT_ENGINE_FACE_HAS_WEIGHT_RANGE|FONT_ENGINE_FACE_HAS_STYLE;
        properties.weight_min=properties.weight_max=b->source.weight;
        properties.style=b->source.italic?FONT_ENGINE_STYLE_ITALIC:FONT_ENGINE_STYLE_NORMAL;
    }
    if(efs_api->set_face_properties(b->engine,1,b->source.face_index,&properties)) goto fail;
    memset(&request,0,sizeof(request)); request.struct_size=sizeof(request); request.version=FONT_ENGINE_ABI_VERSION;
    family.name=key; family.name_length=sizeof(key)/sizeof(key[0]);
    request.families=&family; request.family_count=1; request.em_size=b->source.request_em;
    request.weight=b->source.weight; request.style=b->source.italic?FONT_ENGINE_STYLE_ITALIC:FONT_ENGINE_STYLE_NORMAL;
    request.device_pixels_per_unit=1.0; request.code_page=metrics->usCodePage;
    request.point_size=metrics->sNominalPointSize/10.0; request.flags=FONT_ENGINE_FONT_NO_OPTIONAL_LIGATURES;
    if(efs_variations(b->source.bytes,b->source.size,b->source.face_index,&dir,&decoded)) {
        for(idx=0;idx<dir.instances;++idx) {
            if(efs_instance(&dir,idx,metrics->szFamilyname,full,sizeof(full),&coords) &&
               !strnicmp(full,metrics->szFacename,31)) {
                request.variation_axes=coords.axis; request.variation_axis_count=coords.count;
                request.flags|=FONT_ENGINE_FONT_NO_SYNTHETIC_WEIGHT;
                break;
            }
        }
    }
    free(decoded);
    if(efs_api->resolve_font(b->engine,&request,&b->font) || !b->font) goto fail;
    memset(&info,0,sizeof(info)); info.struct_size=sizeof(info); info.version=FONT_ENGINE_ABI_VERSION;
    if(efs_api->font_info(b->engine,b->font,&info) || info.matched_family_index!=0) goto fail;
    b->primary=info.primary_face_identity; b->identity=next_identity++; b->used=1;
    return 1;
fail:
    return 0;
}
int efs_engine_select(HDC dc,const FONTMETRICS *metrics,LONG count,const char *text)
{
    static unsigned char requested[256];
    FontBinding *b=0; unsigned i,j,index; LONG n; FILE *log;
    if(!efs_engine_init()) return 0;
    if(count<=0 || count>256 || !text) return 0;
    memset(requested,0,sizeof(requested));
    for(n=0;n<count;++n) {
        unsigned ch=(unsigned char)text[n];
        if(ch<32 || ch==127) return 0;
        requested[ch]=1;
    }
    for(i=0;i<16;++i) if(bindings[i].used && !memcmp(&bindings[i].native,metrics,sizeof(*metrics))) {
        b=&bindings[i];
        if(b->source.bitmap) {
            for(j=0;j<256;++j) if(requested[j] && !b->source.captured[j]) break;
        } else j=256;
        if(j==256) { current=b; efs_engine=b->engine; return 1; }
        /* Grow this exact strike's repertoire only when a later draw needs it.
           Probing unrelated code-page characters can enter GRE fallback paths
           that the application never requested. */
        for(j=0;j<256;++j) requested[j]|=b->source.captured[j];
        break;
    }
    if(!b) { index=next_binding++%16; b=&bindings[index]; }
    if(current==b) current=0;
    if(!efs_engine_work(release_binding_work,b)) return 0;
    b->native=*metrics;
    /* Native capture needs the caller's PM context. All engine parsing and
       font preparation, including compressed containers, use the worker. */
    if(!native_font_source(dc,metrics,requested,&b->source)) return 0;
    if(!efs_engine_work(prepare_binding_work,b)) goto fail;
    current=b; efs_engine=b->engine;
    log=fopen("C:\\EFSFONTS.LOG","a");
    if(log) {
        fprintf(log,"BIND native_family=%s native_face=%s em=%ld weight=%u italic=%u source=%s bitmap=%u matched=exact native_positions=1\n",metrics->szFamilyname,metrics->szFacename,metrics->lEmHeight,b->source.weight,b->source.italic,b->source.description,b->source.bitmap); fclose(log);
    }
    return 1;
fail:
    log=fopen("C:\\EFSFONTS.LOG","a");
    if(log) { fprintf(log,"EFS source rejected face=%s source=%s\n",metrics->szFacename,b->source.description); fclose(log); }
    efs_engine_work(release_binding_work,b); return 0;
}
void efs_engine_begin_run(void)
{
    unsigned i;
    if(!++cache_epoch) { for(i=0;i<512;++i) glyph_cache[i].epoch=0; cache_epoch=1; }
}
static void smooth_bitmap(CachedGlyph *entry)
{
    FontEngineGlyphImageInfo *info=&entry->info;
    unsigned char *out,*pixels=entry->pixels;
    int x,y,w=info->width,h=info->height;
    unsigned i,n,s,e,west,center;
    if(!pixels || !w || !h) return;
    for(i=0;i<info->required_bytes;++i) if(pixels[i]!=0 && pixels[i]!=255) return;
    out=calloc((size_t)(w+2)*(h+2),1); if(!out) return;
    for(y=-1;y<=h;++y) for(x=-1;x<=w;++x) {
        center=(x>=0&&x<w&&y>=0&&y<h)?pixels[y*info->stride+x]:0;
        n=(x>=0&&x<w&&y>0&&y<=h)?pixels[(y-1)*info->stride+x]:0;
        s=(x>=0&&x<w&&y>=-1&&y<h-1)?pixels[(y+1)*info->stride+x]:0;
        west=(x>0&&x<=w&&y>=0&&y<h)?pixels[y*info->stride+x-1]:0;
        e=(x>=-1&&x<w-1&&y>=0&&y<h)?pixels[y*info->stride+x+1]:0;
        /* Corner coverage keeps every original bitmap pel at threshold 128.
           Neither advances nor baseline are changed. */
        out[(y+1)*(w+2)+x+1]=(unsigned char)((n!=s&&west!=e)?(center?191:64):center);
    }
    free(pixels); entry->pixels=out; info->width=w+2; info->height=h+2; info->stride=w+2;
    --info->bearing_x; ++info->bearing_y; info->required_bytes=(w+2)*(h+2);
}
static int glyph_on_worker(uint32_t codepoint,double em_size,ULONG foreground,FontEngineGlyphImageInfo *info,const unsigned char **pixels,double *advance)
{
    unsigned i,index;
    int supported=0,status;
    FontEngineGlyph glyph;
    FontEngineGlyphRun run;
    FontEngineShapeRequest shape;
    FontEngineGlyphRenderOptions options;
    CachedGlyph *entry;
    unsigned char *coverage;
    LONG x,y;

    if(!current || em_size!=current->native.lEmHeight) return 0;
    for(i=0;i<512;++i) {
        entry=&glyph_cache[i];
        if(entry->binding==current->identity && entry->codepoint==codepoint && entry->foreground==foreground) {
            entry->epoch=cache_epoch; *info=entry->info; *pixels=entry->pixels; *advance=entry->advance; return 1;
        }
    }
    if(efs_api->supports_character(current->engine,current->font,codepoint,&supported) || !supported) return 0;
    memset(&run,0,sizeof(run)); run.struct_size=sizeof(run); run.version=FONT_ENGINE_ABI_VERSION;
    run.glyphs=&glyph; run.glyph_capacity=1;
    memset(&shape,0,sizeof(shape)); shape.struct_size=sizeof(shape); shape.version=FONT_ENGINE_ABI_VERSION; shape.direction=FONT_ENGINE_DIRECTION_LTR;
    status=efs_api->shape_unicode(current->engine,current->font,&codepoint,1,&shape,&run);
    if(status || run.glyph_count!=1 || glyph.face_identity!=current->primary) return 0;
    for(i=0;i<512;++i) { index=next_glyph++%512; if(glyph_cache[index].epoch!=cache_epoch) break; }
    if(i==512) return 0;
    entry=&glyph_cache[index]; if(entry->pixels) free(entry->pixels); memset(entry,0,sizeof(*entry));
    entry->info.struct_size=sizeof(entry->info); entry->info.version=FONT_ENGINE_ABI_VERSION;
    memset(&options,0,sizeof(options)); options.struct_size=sizeof(options); options.version=FONT_ENGINE_ABI_VERSION;
    options.flags=FONT_ENGINE_RENDER_GRAYSCALE|FONT_ENGINE_RENDER_COVERAGE_A8;
    options.foreground_rgba=(foreground<<8)|255; options.palette_index=0xffffffffUL;
    status=efs_api->glyph_image(current->engine,current->font,glyph.face_identity,glyph.glyph_id,&options,&entry->info,0,0);
    if(status || (entry->info.pixel_format!=FONT_ENGINE_PIXEL_COVERAGE_A8 && entry->info.pixel_format!=FONT_ENGINE_PIXEL_RGBA8 && entry->info.pixel_format!=FONT_ENGINE_PIXEL_RGBA8_COLOR) || entry->info.required_bytes>65536) return 0;
    if(entry->info.required_bytes) {
        entry->pixels=malloc(entry->info.required_bytes); if(!entry->pixels) return 0;
        status=efs_api->glyph_image(current->engine,current->font,glyph.face_identity,glyph.glyph_id,&options,&entry->info,entry->pixels,entry->info.required_bytes);
        if(status) { free(entry->pixels); entry->pixels=0; return 0; }
    }
    if(entry->info.pixel_format==FONT_ENGINE_PIXEL_RGBA8) {
        coverage=0;
        if(entry->info.width && entry->info.height) {
            coverage=malloc((size_t)entry->info.width*entry->info.height);
            if(!coverage) { free(entry->pixels); entry->pixels=0; return 0; }
            for(y=0;y<entry->info.height;++y) for(x=0;x<entry->info.width;++x)
                coverage[y*entry->info.width+x]=entry->pixels[y*entry->info.stride+x*4+3];
        }
        if(entry->pixels) free(entry->pixels); entry->pixels=coverage;
        entry->info.stride=entry->info.width; entry->info.required_bytes=entry->info.width*entry->info.height;
        entry->info.pixel_format=FONT_ENGINE_PIXEL_COVERAGE_A8;
    }
    if(current->source.bitmap && entry->info.pixel_format==FONT_ENGINE_PIXEL_COVERAGE_A8) smooth_bitmap(entry);
    entry->foreground=foreground;
    entry->binding=current->identity; entry->codepoint=codepoint; entry->epoch=cache_epoch; entry->advance=run.advance_x;
    *info=entry->info; *pixels=entry->pixels; *advance=entry->advance; return 1;
}

/* GRE can be entered deep inside an application's modal font dialog. Keep
   font preparation, container decoding and rasterization off that stack.
   The caller retains the render mutex until the synchronous job completes;
   all GPI and screen operations remain on the caller's original thread. */
static HEV glyph_ready,glyph_done;
static TID glyph_thread;
static volatile int worker_stop;
static struct {
    uint32_t codepoint; double em; ULONG foreground;
    FontEngineGlyphImageInfo *info;
    const unsigned char **pixels; double *advance;
} glyph_job;
static struct {
    int (*work)(void *);
    void *context;
    int result;
} engine_job;
static APIRET wait_engine_event(HEV event)
{
    APIRET result;
    do { result=DosWaitEventSem(event,SEM_INDEFINITE_WAIT); } while(result==ERROR_INTERRUPT);
    return result;
}
static void glyph_worker(void *unused)
{
    ULONG posts;
    (void)unused;
    for(;;) {
        if(wait_engine_event(glyph_ready)) break;
        DosResetEventSem(glyph_ready,&posts);
        if(worker_stop) break;
        engine_job.result=engine_job.work(engine_job.context);
        DosPostEventSem(glyph_done);
    }
    _endthread();
}
int efs_engine_work(int (*work)(void *),void *context)
{
    ULONG posts;
    int tid;
    if(!work) return 0;
    if(!glyph_thread) {
        if(DosCreateEventSem(0,&glyph_ready,0,FALSE)) return 0;
        if(DosCreateEventSem(0,&glyph_done,0,FALSE)) { DosCloseEventSem(glyph_ready); glyph_ready=0; return 0; }
        worker_stop=0;
        tid=_beginthread(glyph_worker,0,1024UL*1024UL,0);
        if(tid==-1) { DosCloseEventSem(glyph_ready); DosCloseEventSem(glyph_done); glyph_ready=glyph_done=0; return 0; }
        glyph_thread=(TID)tid;
    }
    engine_job.work=work; engine_job.context=context; engine_job.result=0;
    DosResetEventSem(glyph_done,&posts);
    if(DosPostEventSem(glyph_ready) || wait_engine_event(glyph_done)) return 0;
    return engine_job.result;
}
static int glyph_work(void *unused)
{
    (void)unused;
    return glyph_on_worker(glyph_job.codepoint,glyph_job.em,glyph_job.foreground,
                           glyph_job.info,glyph_job.pixels,glyph_job.advance);
}
int efs_engine_glyph(uint32_t codepoint,double em_size,ULONG foreground,FontEngineGlyphImageInfo *info,const unsigned char **pixels,double *advance)
{
    glyph_job.codepoint=codepoint; glyph_job.em=em_size; glyph_job.foreground=foreground;
    glyph_job.info=info; glyph_job.pixels=pixels; glyph_job.advance=advance;
    return efs_engine_work(glyph_work,0);
}
void efs_engine_shutdown(void)
{
    if(!glyph_thread) return;
    worker_stop=1; DosPostEventSem(glyph_ready);
    DosWaitThread(&glyph_thread,DCWW_WAIT); glyph_thread=0;
    DosCloseEventSem(glyph_ready); DosCloseEventSem(glyph_done); glyph_ready=glyph_done=0;
}
int efs_engine_smoke(const char *logfile)
{
    HPS ps=WinGetPS(HWND_DESKTOP);
    FONTMETRICS fm;
    FontEngineGlyphImageInfo info;
    const unsigned char *pixels;
    double advance;
    unsigned i,partial=0;
    FILE *log=fopen(logfile,"w");
    int ok=0;
    if(!log) return 0;
    if(ps && GpiQueryFontMetrics(ps,sizeof(fm),&fm) && efs_engine_select(GpiQueryDevice(ps),&fm,1,"S")) {
        efs_engine_begin_run(); ok=efs_engine_glyph('S',fm.lEmHeight,0,&info,&pixels,&advance);
        if(ok) for(i=0;i<info.required_bytes;++i) if(pixels[i] && pixels[i]<255) ++partial;
        fprintf(log,"native family=%s face=%s em=%ld partial=%u\n",fm.szFamilyname,fm.szFacename,fm.lEmHeight,partial);
    }
    if(ps) WinReleasePS(ps); fprintf(log,"%s\n",ok&&partial?"PASS":"FAIL"); fclose(log); return ok&&partial;
}
