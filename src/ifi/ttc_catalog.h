#ifndef EFS_TTC_CATALOG_H
#define EFS_TTC_CATALOG_H
#include "ifi_contract.h"
#include "fontengine/abi/FontEngineReaderAbi.h"
#include "fontengine/core/FontEngineFaceCatalog.h"

typedef int (*EfsTtcFace)(void *,ULONG,ULONG,const FontEngineCachedFace *,
                          const BYTE *,const BYTE *,const BYTE *);
int efs_ifi_sfnt_catalog(HFILE file,ULONG size,const BYTE *header,ULONG limit,
                        EfsTtcFace accept,void *context);
#endif
