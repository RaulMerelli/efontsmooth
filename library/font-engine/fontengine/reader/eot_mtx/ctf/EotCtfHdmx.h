#ifndef FE_EOT_CTF_HDMX_H
#define FE_EOT_CTF_HDMX_H

#include <libeot/libeot.h>

#include "SFNTContainer.h"
#include "parseTTF.h"

enum EOTError fe_eot_ctf_unpack_hdmx(struct SFNTTable *table, const struct SFNTTable *head,
                                      const struct TTFmaxpData *maxp, const struct SFNTTable *hhea,
                                      const struct SFNTTable *hmtx);

#endif
