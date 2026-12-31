/* IBM PM_ED_HOOKS display extension with native fallback. */
#define INCL_DOS
#define INCL_WIN
#define INCL_GPI
#define INCL_DEV
#include <os2.h>
#include <stdio.h>
#include <string.h>
#include "gre.h"

typedef EfsNativeStringFn STRINGFN;
typedef LONG (APIENTRY *SHORTSTRINGFN)(HDC,LONG,PCH,PVOID,ULONG);
typedef struct { ULONG version; USHORT engine32; USHORT driver32; } HOOKVERSION;
typedef struct { PULONG engine; PULONG driver; } HOOKTABLES;
typedef struct {
    ULONG magic;
    STRINGFN engine_pos,driver_pos;
    SHORTSTRINGFN engine_short,driver_short;
    ULONG trace_budget;
} SharedDispatch;
/* GRE installs hooks once, then loads this DLL into other GUI processes.
   Their private data must not lose the saved native dispatch addresses. */
#pragma data_seg("EFS_SHARED","EFSSHARE")
static SharedDispatch shared_dispatch={0x45465331UL,0,0,0,0,0};
#pragma data_seg()
#define original_engine_pos shared_dispatch.engine_pos
#define original_driver_pos shared_dispatch.driver_pos
#define original_engine_short shared_dispatch.engine_short
#define original_driver_short shared_dispatch.driver_short
extern void efs_engine_shutdown(void);
static ULONG calls;
static ULONG *engine_table;
static ULONG *driver_table;
static HMTX render_mutex;
static ULONG smoothed_calls;
static ULONG seen_reasons;
static int opaque_seen;
static volatile TID render_owner;
static ULONG render_enabled=1;

unsigned APIENTRY LibMain(unsigned module,unsigned termination)
{
    (void)module;
    if(!termination) DosCreateMutexSem(0,&render_mutex,0,FALSE);
    else { efs_engine_shutdown(); if(render_mutex) DosCloseMutexSem(render_mutex); }
    return 1;
}

unsigned char OS2_PM_DRV_ENABLE_LEVELS[]={3,3,3,3,3,3,3,3,3,3,3,3,3,0};
unsigned char OS2_PM_DRV_RING_LEVELS[]={0};

static void trace_route(const char *route,HDC dc,ULONG flags,ULONG function,LONG count,PCH text,int rendered,int reason,ULONG pid,TID tid,TID previous_owner)
{
    FONTMETRICS fm; LONG bits=0; FILE *f;
    if(!shared_dispatch.trace_budget || count<=0 || count>256) return;
    --shared_dispatch.trace_budget;
    memset(&fm,0,sizeof(fm)); GreQueryFontAttributes(dc,&fm); GreDeviceBits(dc,&bits);
    f=fopen("C:\\EFSROUTE.LOG","a");
    if(f) {
        fprintf(f,"pid=%lu tid=%lu owner=%lu %s dc=%lx fn=%lx flags=%lx aa=%d reason=%d bpp=%ld face=%s em=%ld text=%.*s\n",pid,tid,previous_owner,route,dc,function,flags,rendered,reason,bits,fm.szFacename,fm.lEmHeight,(int)(count<40?count:40),text);
        fclose(f);
    }
}

static int try_render(const char *route,HDC dc,PPOINTL start,PRECTL rect,ULONG flags,LONG count,PCH text,PLONG advances,PVOID attrs,ULONG function,PVOID instance,STRINGFN native)
{
    FILE *f;
    int rendered=0,reason=0;
    PTIB tib; PPIB pib; TID tid,previous_owner;
    if(!render_enabled) return 0;
    DosGetInfoBlocks(&tib,&pib); tid=tib->tib_ptib2->tib2_ultid;
    if(render_owner==tid) return 0;
    previous_owner=render_owner;
    ++calls;
    if(calls<=16) {
        f=fopen("C:\\EFSHOOK.LOG","a");
        if(f) { fprintf(f,"%s string #%lu dc=%lx n=%ld flags=%lx fn=%lx\n",route,calls,dc,count,flags,function); fclose(f); }
    }
    /* IBM COM_DRAW and COM_TRANSFORM are present on ordinary text calls.
       Correlation, bounds, paths and recording remain native. */
    if(!(function&EFS_FN_DRAW) || (function&0xffff0000UL&~EFS_FN_PAINT_ALLOWED)) {
        trace_route(route,dc,flags,function,count,text,0,30,pib->pib_ulpid,tid,previous_owner); return 0;
    }
    if((function&EFS_FN_BOUNDS) && !native) return 0;
    if(render_mutex && DosRequestMutexSem(render_mutex,SEM_INDEFINITE_WAIT)==0) {
        render_owner=tid;
        rendered=efs_render_string(dc,start,rect,flags,count,text,advances,attrs,instance,function,native);
        reason=efs_render_reason;
        render_owner=0;
        DosReleaseMutexSem(render_mutex);
    }
    trace_route(route,dc,flags,function,count,text,rendered,reason,pib->pib_ulpid,tid,previous_owner);
    if(rendered) {
        ++smoothed_calls;
        if(smoothed_calls<=8 || !(smoothed_calls%128) || ((flags&CHS_OPAQUE) && !opaque_seen)) {
            f=fopen("C:\\EFSDRAW.LOG","a");
            if(f) { fprintf(f,"EFS grayscale composited calls=%lu bytes=%ld opaque=%u alt_bounds=%u\n",smoothed_calls,count,(flags&CHS_OPAQUE)!=0,(function&0x00080000UL)!=0); fclose(f); }
        }
        if(flags&CHS_OPAQUE) opaque_seen=1;
        return 1;
    }
    if(reason>0 && reason<32 && !(seen_reasons&(1UL<<reason))) {
        seen_reasons|=1UL<<reason;
        f=fopen("C:\\EFSREJECT.LOG","a");
        if(f) { fprintf(f,"reason=%d flags=%lx em=%ld mix=%u back=%u dir=%u angle=%ld,%ld\n",reason,flags,efs_render_em,efs_render_bundle.usMixMode,efs_render_bundle.usBackMixMode,efs_render_bundle.usDirection,efs_render_bundle.ptlAngle.x,efs_render_bundle.ptlAngle.y); fclose(f); }
    }
    return 0;
}

static LONG APIENTRY engine_pos(HDC dc,PPOINTL start,PRECTL rect,ULONG flags,LONG count,PCH text,PLONG advances,PVOID attrs,PVOID instance,ULONG function)
{
    if(try_render("engine-pos",dc,start,rect,flags,count,text,advances,attrs,function,instance,original_engine_pos)) return GPI_OK;
    return original_engine_pos(dc,start,rect,flags,count,text,advances,attrs,instance,function);
}
static LONG APIENTRY driver_pos(HDC dc,PPOINTL start,PRECTL rect,ULONG flags,LONG count,PCH text,PLONG advances,PVOID attrs,PVOID instance,ULONG function)
{
    if(try_render("driver-pos",dc,start,rect,flags,count,text,advances,attrs,function,instance,original_driver_pos)) return GPI_OK;
    return original_driver_pos(dc,start,rect,flags,count,text,advances,attrs,instance,function);
}
static LONG APIENTRY engine_short(HDC dc,LONG count,PCH text,PVOID instance,ULONG function)
{
    if(try_render("engine-short",dc,0,0,0,count,text,0,0,function,instance,0)) return GPI_OK;
    return original_engine_short(dc,count,text,instance,function);
}
static LONG APIENTRY driver_short(HDC dc,LONG count,PCH text,PVOID instance,ULONG function)
{
    if(try_render("driver-short",dc,0,0,0,count,text,0,0,function,instance,0)) return GPI_OK;
    return original_driver_short(dc,count,text,instance,function);
}

LONG APIENTRY OS2_PM_DRV_ENABLE(ULONG subfunction,HOOKVERSION *version,HOOKTABLES *tables)
{
    FILE *f;
    if(subfunction!=12 || !version || !tables || !version->engine32) return 0;
    engine_table=tables->engine; driver_table=tables->driver;
    if(!engine_table) return 0;
    if(engine_table[0x36]!=(ULONG)engine_pos) {
        original_engine_pos=(STRINGFN)engine_table[0x36];
        engine_table[0x36]=(ULONG)engine_pos;
    }
    if(engine_table[0x35]!=(ULONG)engine_short) {
        original_engine_short=(SHORTSTRINGFN)engine_table[0x35];
        engine_table[0x35]=(ULONG)engine_short;
    }
    if(version->driver32 && driver_table) {
        if(driver_table[0x36]!=(ULONG)driver_pos) {
            original_driver_pos=(STRINGFN)driver_table[0x36];
            if(original_driver_pos==engine_pos) original_driver_pos=original_engine_pos;
            driver_table[0x36]=(ULONG)driver_pos;
        }
        if(driver_table[0x35]!=(ULONG)driver_short) {
            original_driver_short=(SHORTSTRINGFN)driver_table[0x35];
            if(original_driver_short==engine_short) original_driver_short=original_engine_short;
            driver_table[0x35]=(ULONG)driver_short;
        }
    }
    f=fopen("C:\\EFSHOOK.LOG","a");
    if(f) { fprintf(f,"ENABLE build=redraw-v6 version=%lx engine32=%u driver32=%u engine=%p driver=%p E35=%p E36=%p D35=%p D36=%p\n",version->version,version->engine32,version->driver32,engine_table,driver_table,original_engine_short,original_engine_pos,original_driver_short,original_driver_pos); fclose(f); }
    return 0;
}

ULONG APIENTRY EfsHookCalls(void) { return calls; }
ULONG APIENTRY EfsSmoothedCalls(void) { return smoothed_calls; }
ULONG APIENTRY EfsSetEnabled(ULONG enabled) { ULONG previous=render_enabled; render_enabled=enabled!=0; return previous; }
ULONG APIENTRY EfsTraceSet(ULONG budget) { ULONG previous=shared_dispatch.trace_budget; shared_dispatch.trace_budget=budget>16384?16384:budget; return previous; }
