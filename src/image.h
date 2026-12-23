#ifndef IMAGE_H
#define IMAGE_H
#include "platform.h"
#define PIXEL_ARGB 0x26200a
#define MAX_PIXELS 100000000ULL
typedef struct { int width,height; DWORD *pixels; } Image;
typedef struct { Image image; BOOL dirty; } Snapshot;
#define HISTORY_LIMIT 12
typedef struct { Snapshot entries[HISTORY_LIMIT]; int count; SIZE_T bytes; } History;
void *allocate(SIZE_T size);
void release(void *p);
BOOL image_create(Image *out,int width,int height);
void image_free(Image *image);
BOOL image_clone(const Image *source,Image *out);
BOOL image_load(LPCWSTR path,Image *out,float *dpi);
BOOL image_save(const Image *image,LPCWSTR path,int format,int quality,BOOL white_background);
BOOL image_resize(const Image *image,Image *out,int width,int height);
BOOL image_rotate(const Image *image,Image *out,BOOL clockwise);
BOOL image_crop(const Image *image,Image *out,RECT rect);
void image_mark(Image *image,int tool,float x1,float y1,float x2,float y2,DWORD color,float width);
void image_mosaic(Image *image,const Image *source,int x,int y,int block);
void *image_bitmap(const Image *image);
void history_clear(History *history);
BOOL history_push(History *history,const Image *image,BOOL dirty);
BOOL history_transfer(History *from,History *to,Image *image,BOOL *dirty);
int run_selftest(LPCWSTR folder);
#endif
