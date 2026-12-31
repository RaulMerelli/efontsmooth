/* IFI has no application stdio environment. Font bytes enter through the
 * host callback in driver.c. Non-font stream entry points, retained by
 * optional image readers in the complete engine, are unavailable here.
 * This file belongs only to the subsystem adapter, not the reusable engine.
 */
#include <stdio.h>
#include <stdarg.h>
#include <stddef.h>
#include <time.h>
#include <sys/stat.h>
#include <io.h>
#include <stdlib.h>
#undef putchar

static int subsystem_errno;
FILE __iob[20];
int *__get_errno_ptr(void) { return &subsystem_errno; }
FILE *__get_iob_ptr(void) { return __iob; }
FILE *fopen(const char *path,const char *mode) { (void)path; (void)mode; return 0; }
FILE *freopen(const char *path,const char *mode,FILE *f) { (void)path; (void)mode; (void)f; return 0; }
int fclose(FILE *f) { (void)f; return EOF; }
int fflush(FILE *f) { (void)f; return 0; }
size_t fread(void *p,size_t size,size_t n,FILE *f) { (void)p; (void)size; (void)n; (void)f; return 0; }
size_t fwrite(const void *p,size_t size,size_t n,FILE *f) { (void)p; (void)size; (void)n; (void)f; return 0; }
int fseek(FILE *f,long offset,int origin) { (void)f; (void)offset; (void)origin; return -1; }
long ftell(FILE *f) { (void)f; return -1; }
int fgetc(FILE *f) { (void)f; return EOF; }
int fputc(int c,FILE *f) { (void)c; (void)f; return EOF; }
int fputs(const char *p,FILE *f) { (void)p; (void)f; return EOF; }
char *fgets(char *p,int n,FILE *f) { (void)p; (void)n; (void)f; return 0; }
int fprintf(FILE *f,const char *format,...) { (void)f; (void)format; return -1; }
int vfprintf(FILE *f,const char *format,va_list args) { (void)f; (void)format; (void)args; return -1; }
int printf(const char *format,...) { (void)format; return -1; }
int vprintf(const char *format,va_list args) { (void)format; (void)args; return -1; }
int puts(const char *text) { (void)text; return EOF; }
int putchar(int c) { (void)c; return EOF; }
int open(const char *path,int flags,...) { (void)path; (void)flags; return -1; }
int sopen(const char *path,int flags,int sharing,...) { (void)path; (void)flags; (void)sharing; return -1; }
int close(int h) { (void)h; return -1; }
int read(int h,void *p,unsigned n) { (void)h; (void)p; (void)n; return -1; }
int write(int h,const void *p,unsigned n) { (void)h; (void)p; (void)n; return -1; }
long lseek(int h,long offset,int origin) { (void)h; (void)offset; (void)origin; return -1; }
int fstat(int h,struct stat *s) { (void)h; (void)s; return -1; }
char *strerror(int error) { (void)error; return "No subsystem stream"; }
char *getenv(const char *name) { (void)name; return 0; }
time_t time(time_t *out) { if(out) *out=(time_t)0; return (time_t)0; }

extern void efs_ifi_abort_entry(void);
void abort(void) { efs_ifi_abort_entry(); }
void exit(int status) { (void)status; efs_ifi_abort_entry(); }
void _exit(int status) { (void)status; efs_ifi_abort_entry(); }
