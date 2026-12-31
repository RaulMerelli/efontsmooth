/* Subsystem allocation: no application CRT heap or process-owned file handles. */
#define INCL_DOS
#include <os2.h>
#include <stddef.h>
#include <string.h>
ULONG APIENTRY EfsSSAllocMem(void *,ULONG,ULONG);
ULONG APIENTRY EfsSSFreeMem(void *);
typedef struct EfsIfiAllocation {
 ULONG bytes,guard; struct EfsIfiAllocation *previous,*next; double alignment;
} EfsIfiAllocation;
static EfsIfiAllocation *allocations;
void *efs_ifi_malloc(size_t size)
{
 EfsIfiAllocation *a=0;
 if(size>0x3fffffffUL-sizeof(*a)) return 0;
 if(EfsSSAllocMem(&a,(ULONG)size+sizeof(*a),0)) return 0;
 a->bytes=size; a->guard=0x45465349UL; a->previous=0; a->next=allocations;
 if(allocations) allocations->previous=a;
 allocations=a; return a+1;
}
void efs_ifi_free(void *p)
{
 EfsIfiAllocation *a;
 if(!p) return;
 a=(EfsIfiAllocation *)p-1;
 if(a->guard!=0x45465349UL) return;
 if(a->previous) a->previous->next=a->next; else allocations=a->next;
 if(a->next) a->next->previous=a->previous;
 a->guard=0; EfsSSFreeMem(a);
}
/* No foreign heap or process file handle survives the last DLL detach. */
void efs_ifi_release_allocations(void)
{
 EfsIfiAllocation *a;
 while(allocations) { a=allocations; allocations=a->next; a->guard=0; EfsSSFreeMem(a); }
}
void *efs_ifi_calloc(size_t count,size_t size)
{
 void *p;
 if(size && count>0x3fffffffUL/size) return 0;
 p=efs_ifi_malloc(count*size); if(p) memset(p,0,count*size); return p;
}
void *efs_ifi_realloc(void *old,size_t size)
{
 EfsIfiAllocation *a; void *p;
 if(!old) return efs_ifi_malloc(size);
 if(!size) { efs_ifi_free(old); return 0; }
 a=(EfsIfiAllocation *)old-1;
 if(a->guard!=0x45465349UL) return 0;
 p=efs_ifi_malloc(size); if(!p) return 0;
 memcpy(p,old,size<a->bytes?size:a->bytes); efs_ifi_free(old); return p;
}
/* Engine calls execute on a separately allocated subsystem stack. */
void *malloc(size_t n) { return efs_ifi_malloc(n); }
void *calloc(size_t n,size_t size) { return efs_ifi_calloc(n,size); }
void *realloc(void *p,size_t n) { return efs_ifi_realloc(p,n); }
void free(void *p) { efs_ifi_free(p); }
void __stdcall efs_ifi_stack_check(ULONG);
#pragma aux efs_ifi_stack_check "__CHK";
void __stdcall efs_ifi_stack_check(ULONG bytes) { (void)bytes; }
