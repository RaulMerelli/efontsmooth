/* Forced into the subsystem engine build, including bundled dependencies. */
#ifndef EFS_IFI_MEMORY_H
#define EFS_IFI_MEMORY_H
#include "port/os2/fmin_fmax.h"

#define malloc efs_ifi_malloc
#define calloc efs_ifi_calloc
#define realloc efs_ifi_realloc
#define free efs_ifi_free
#endif
