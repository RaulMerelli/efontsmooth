#ifndef FE_SFNT_TRUETYPE_HINT_INFO_H
#define FE_SFNT_TRUETYPE_HINT_INFO_H

#include <stdint.h>

/* Internal hint state. This bit describes the selected raster mode, not a
 * public render option. It participates in the existing hint cache key. */
#define FE_TT_HINT_LCD_SYMMETRIC 0x80000000u

int32_t fe_sfnt_truetype_hint_get_info(int32_t selector, uint32_t render_flags);

#endif
