#ifndef EFS_COMPOSITOR_H
#define EFS_COMPOSITOR_H
int efs_read_rgb(HDC dc,LONG left,LONG bottom,LONG width,LONG height,unsigned char *bits);
int efs_compose(HDC dc,LONG left,LONG bottom,LONG width,LONG height,const unsigned char *mask,const unsigned char *ink,ULONG color,ULONG flags,unsigned char *bits);
void efs_compose_commit(HDC dc,LONG left,LONG bottom,LONG width,LONG height);
#endif
