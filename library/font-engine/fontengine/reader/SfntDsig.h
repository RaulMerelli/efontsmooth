#ifndef FE_SFNT_DSIG_H
#define FE_SFNT_DSIG_H

#include <stdint.h>

/* Validate the DSIG container. Signature authentication belongs to the host. */
int fe_sfnt_dsig_validate(const unsigned char *bytes, uint32_t length);

#endif
