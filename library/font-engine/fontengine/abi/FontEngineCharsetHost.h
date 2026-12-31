#ifndef FONT_ENGINE_CHARSET_HOST_H
#define FONT_ENGINE_CHARSET_HOST_H

/* Optional platform charset decoder. Return -1 when unsupported. */
int fe_pal_decode_host_charset(const unsigned char *data, unsigned int data_length,
                                const unsigned char *encoding, unsigned int encoding_length,
                                unsigned int codepage, int strict, unsigned short **out_text,
                                unsigned int *out_length);

#endif
