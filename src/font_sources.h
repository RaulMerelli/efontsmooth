#ifndef EFONTSMOOTH_SOURCES_H
#define EFONTSMOOTH_SOURCES_H
typedef struct {
    unsigned char *bytes;
    unsigned long size;
    unsigned long face_index;
    int bitmap;
    unsigned char captured[256];
    double request_em;
    unsigned weight;
    int italic;
    char description[300];
} NativeFontSource;
int native_font_source(HDC dc,const FONTMETRICS *metrics,const unsigned char *requested,NativeFontSource *out);
#endif
