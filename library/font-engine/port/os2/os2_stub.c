int WideCharToMultiByte(unsigned int cp, unsigned int flags, const void *src, int s, void *dst, int d, const void *def, void *ctx) { (void)cp; (void)flags; (void)src; (void)s; (void)dst; (void)d; (void)def; (void)ctx; return 0; }
int MultiByteToWideChar(unsigned int cp, unsigned int flags, const void *src, int s, void *dst, int d, void *def, void *ctx) { (void)cp; (void)flags; (void)src; (void)s; (void)dst; (void)d; (void)def; (void)ctx; return 0; }
int IsValidCodePage(unsigned int cp) { (void)cp; return 0; }
float fabsf(float x) { return x < 0 ? -x : x; }
int fe_pal_decode_host_charset(const unsigned char *data, unsigned int data_length, const unsigned char *encoding, unsigned int encoding_length, unsigned int codepage, int strict, unsigned short **out_text, unsigned int *out_length) { (void)data; (void)data_length; (void)encoding; (void)encoding_length; (void)codepage; (void)strict; (void)out_text; (void)out_length; return 0; }
