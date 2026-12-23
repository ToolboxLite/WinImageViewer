#define COBJMACROS
#include "image.h"
#include <wincodec.h>

void *allocate(SIZE_T size) { return HeapAlloc(GetProcessHeap(),8,size); }
void release(void *p) { if(p) HeapFree(GetProcessHeap(),0,p); }
void image_free(Image *im) { release(im->pixels); memset(im,0,sizeof(*im)); }
BOOL image_create(Image *out,int w,int h) {
    memset(out,0,sizeof(*out));
    if(w<1 || h<1 || w>100000 || h>100000 || (SIZE_T)w*h>MAX_PIXELS) return FALSE;
    out->pixels=allocate((SIZE_T)w*h*4);
    if(!out->pixels) return FALSE;
    out->width=w; out->height=h; return TRUE;
}
BOOL image_clone(const Image *src,Image *out) {
    if(!image_create(out,src->width,src->height)) return FALSE;
    memcpy(out->pixels,src->pixels,(SIZE_T)src->width*src->height*4); return TRUE;
}
void *image_bitmap(const Image *im) {
    void *bitmap=NULL;
    if(im->pixels) GdipCreateBitmapFromScan0(im->width,im->height,im->width*4,PIXEL_ARGB,(BYTE*)im->pixels,&bitmap);
    return bitmap;
}
static BOOL image_load_wic(LPCWSTR path,Image *out,float *dpi) {
    IWICImagingFactory *factory=NULL; IWICBitmapDecoder *decoder=NULL;
    IWICBitmapFrameDecode *frame=NULL; IWICFormatConverter *converter=NULL;
    HRESULT initialized=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);
    UINT width=0,height=0; double dx=96,dy=96; Image next={0}; BOOL ok=FALSE;
    if(FAILED(initialized) && initialized!=RPC_E_CHANGED_MODE) return FALSE;
    if(FAILED(CoCreateInstance(&CLSID_WICImagingFactory,NULL,CLSCTX_INPROC_SERVER,
                              &IID_IWICImagingFactory,(void**)&factory))) goto done;
    if(FAILED(IWICImagingFactory_CreateDecoderFromFilename(factory,path,NULL,GENERIC_READ,
                                                         WICDecodeMetadataCacheOnDemand,&decoder))) goto done;
    /* Match GIF/TIFF import by reading only the first frame. Use straight
       BGRA so transparency matches the app's existing ARGB pixel buffer. */
    if(FAILED(IWICBitmapDecoder_GetFrame(decoder,0,&frame))) goto done;
    if(FAILED(IWICBitmapFrameDecode_GetSize(frame,&width,&height)) ||
       width>100000 || height>100000 || !image_create(&next,(int)width,(int)height)) goto done;
    if(FAILED(IWICImagingFactory_CreateFormatConverter(factory,&converter))) goto done;
    if(FAILED(IWICFormatConverter_Initialize(converter,(IWICBitmapSource*)frame,&GUID_WICPixelFormat32bppBGRA,
                                           WICBitmapDitherTypeNone,NULL,0,WICBitmapPaletteTypeCustom))) goto done;
    if(FAILED(IWICFormatConverter_CopyPixels(converter,NULL,width*4,width*height*4,(BYTE*)next.pixels))) goto done;
    if(dpi) {
        *dpi=96;
        if(SUCCEEDED(IWICBitmapFrameDecode_GetResolution(frame,&dx,&dy)) && dx>0 && dx<=1000000) *dpi=(float)dx;
    }
    *out=next; memset(&next,0,sizeof(next)); ok=TRUE;
done:
    image_free(&next);
    if(converter) IWICFormatConverter_Release(converter);
    if(frame) IWICBitmapFrameDecode_Release(frame);
    if(decoder) IWICBitmapDecoder_Release(decoder);
    if(factory) IWICImagingFactory_Release(factory);
    if(SUCCEEDED(initialized)) CoUninitialize();
    return ok;
}
BOOL image_load(LPCWSTR path,Image *out,float *dpi) {
    void *bitmap=NULL; UINT w=0,h=0; BitmapData data; int y;
    memset(out,0,sizeof(*out));
    if(GdipCreateBitmapFromFile(path,&bitmap)!=0) {
        if(bitmap) GdipDisposeImage(bitmap);
        return image_load_wic(path,out,dpi);
    }
    {
        UINT bytes=0;
        if(!GdipGetPropertyItemSize(bitmap,0x112,&bytes) && bytes>=sizeof(PropertyItem)) {
            PropertyItem *item=allocate(bytes);
            if(item && !GdipGetPropertyItem(bitmap,0x112,bytes,item) && item->value && item->length>=2) {
                static const int transform[]={0,0,4,2,6,5,1,7,3};
                WORD orientation=*(WORD*)item->value;
                if(orientation>=2 && orientation<=8) GdipImageRotateFlip(bitmap,transform[orientation]);
            }
            release(item);
        }
    }
    GdipGetImageWidth(bitmap,&w); GdipGetImageHeight(bitmap,&h);
    if(dpi) { *dpi=96; GdipGetImageHorizontalResolution(bitmap,dpi); if(*dpi<=0 || *dpi>1000000) *dpi=96; }
    if(!image_create(out,(int)w,(int)h)) { GdipDisposeImage(bitmap); return FALSE; }
    memset(&data,0,sizeof(data));
    if(GdipBitmapLockBits(bitmap,NULL,1,PIXEL_ARGB,&data)!=0) {
        image_free(out); GdipDisposeImage(bitmap); return FALSE;
    }
    for(y=0;y<(int)h;y++) memcpy(out->pixels+(SIZE_T)y*w,(BYTE*)data.Scan0+(LONG_PTR)y*data.Stride,(SIZE_T)w*4);
    GdipBitmapUnlockBits(bitmap,&data); GdipDisposeImage(bitmap); return TRUE;
}
BOOL image_save(const Image *im,LPCWSTR path,int format,int quality,BOOL white_background) {
    static LPCWSTR mime[]={L"image/png",L"image/jpeg",L"image/bmp",L"image/gif",L"image/tiff"};
    static const GUID quality_id={0x1d5be4b5,0xfa4a,0x452d,{0x9c,0xdd,0x5d,0xb3,0x51,0x05,0xe7,0xeb}};
    Image flat={0}; void *bitmap; ImageCodecInfo *codecs; UINT n=0,size=0,i; BOOL ok=FALSE; DWORD q=(DWORD)quality;
    EncoderParameters params;
    if(format<0 || format>4) return FALSE;
    if(white_background || format==1 || format==2) {
        SIZE_T p,total=(SIZE_T)im->width*im->height;
        if(!image_clone(im,&flat)) return FALSE;
        for(p=0;p<total;p++) {
            DWORD v=flat.pixels[p],a=v>>24;
            DWORD b=((v&255)*a+255*(255-a)+127)/255;
            DWORD g=(((v>>8)&255)*a+255*(255-a)+127)/255;
            DWORD r=(((v>>16)&255)*a+255*(255-a)+127)/255;
            flat.pixels[p]=0xff000000|(r<<16)|(g<<8)|b;
        }
    }
    bitmap=image_bitmap(flat.pixels?&flat:im);
    GdipGetImageEncodersSize(&n,&size); codecs=allocate(size);
    if(bitmap && codecs && !GdipGetImageEncoders(n,size,codecs)) {
        for(i=0;i<n;i++) if(!wcscmp(codecs[i].MimeType,mime[format])) {
            memset(&params,0,sizeof(params)); params.Count=1;
            params.Parameter[0].Guid=quality_id; params.Parameter[0].NumberOfValues=1;
            params.Parameter[0].Type=4; params.Parameter[0].Value=&q;
            ok=GdipSaveImageToFile(bitmap,path,&codecs[i].Clsid,format==1?&params:NULL)==0; break;
        }
    }
    if(bitmap) GdipDisposeImage(bitmap);
    release(codecs); image_free(&flat); return ok;
}
BOOL image_resize(const Image *im,Image *out,int w,int h) {
    int x,y; double sx=(double)im->width/w,sy=(double)im->height/h;
    if(!image_create(out,w,h)) return FALSE;
    /* Area sampling for reduction. Alpha is accumulated premultiplied to
       preserve transparent edges. Bilinear interpolation for enlargement. */
    for(y=0;y<h;y++) for(x=0;x<w;x++) {
        double a=0,r=0,g=0,b=0,weight=0;
        if(sx>=1.0 && sy>=1.0) {
            double l=x*sx,t=y*sy,rr=(x+1)*sx,bb=(y+1)*sy; int xx,yy;
            for(yy=(int)t;yy<(int)(bb+0.999999)&&yy<im->height;yy++) {
                double wy=((yy+1)<bb?(yy+1):bb)-(yy>t?yy:t);
                for(xx=(int)l;xx<(int)(rr+0.999999)&&xx<im->width;xx++) {
                    double wx=((xx+1)<rr?(xx+1):rr)-(xx>l?xx:l),wt=wx*wy;
                    DWORD p=im->pixels[(SIZE_T)yy*im->width+xx]; double av=(p>>24)*wt;
                    weight+=wt; a+=av; r+=((p>>16)&255)*av; g+=((p>>8)&255)*av; b+=(p&255)*av;
                }
            }
        } else {
            double fx=(x+0.5)*sx-0.5,fy=(y+0.5)*sy-0.5; int x0,y0,dx,dy;
            if(fx<0) fx=0;
            if(fy<0) fy=0;
            x0=(int)fx; y0=(int)fy;
            for(dy=0;dy<2;dy++) for(dx=0;dx<2;dx++) {
                int xx=x0+dx,yy=y0+dy; double wt=(dx?fx-x0:1-fx+x0)*(dy?fy-y0:1-fy+y0);
                DWORD p; double av;
                if(xx>=im->width) xx=im->width-1;
                if(yy>=im->height) yy=im->height-1;
                p=im->pixels[(SIZE_T)yy*im->width+xx]; av=(p>>24)*wt;
                weight+=wt; a+=av; r+=((p>>16)&255)*av; g+=((p>>8)&255)*av; b+=(p&255)*av;
            }
        }
        out->pixels[(SIZE_T)y*w+x]=a>0?((DWORD)(a/weight+0.5)<<24)|((DWORD)(r/a+0.5)<<16)|((DWORD)(g/a+0.5)<<8)|(DWORD)(b/a+0.5):0;
    }
    return TRUE;
}
BOOL image_rotate(const Image *im,Image *out,BOOL cw) {
    int x,y;
    if(!image_create(out,im->height,im->width)) return FALSE;
    for(y=0;y<im->height;y++) for(x=0;x<im->width;x++) {
        int nx=cw?im->height-1-y:y,ny=cw?x:im->width-1-x;
        out->pixels[(SIZE_T)ny*out->width+nx]=im->pixels[(SIZE_T)y*im->width+x];
    }
    return TRUE;
}
BOOL image_crop(const Image *im,Image *out,RECT r) {
    int y;
    if(r.left<0 || r.top<0 || r.right>im->width || r.bottom>im->height || !image_create(out,r.right-r.left,r.bottom-r.top)) return FALSE;
    for(y=0;y<out->height;y++) memcpy(out->pixels+(SIZE_T)y*out->width,im->pixels+(SIZE_T)(y+r.top)*im->width+r.left,(SIZE_T)out->width*4);
    return TRUE;
}
void image_mark(Image *im,int tool,float x1,float y1,float x2,float y2,DWORD color,float width) {
    void *bitmap=image_bitmap(im),*g=NULL,*pen=NULL; float x=x1<x2?x1:x2,y=y1<y2?y1:y2,w=x1<x2?x2-x1:x1-x2,h=y1<y2?y2-y1:y1-y2;
    if(!bitmap) return;
    if(!GdipGetImageGraphicsContext(bitmap,&g)) {
        GdipSetSmoothingMode(g,4); GdipCreatePen1(color,width,2,&pen);
        if(pen) {
            GdipSetPenStartCap(pen,2); GdipSetPenEndCap(pen,2);
            if(tool==3) GdipDrawRectangle(g,pen,x,y,w,h);
            else if(tool==4) GdipDrawEllipse(g,pen,x,y,w,h);
            else GdipDrawLine(g,pen,x1,y1,x2,y2);
            GdipDeletePen(pen);
        }
        GdipDeleteGraphics(g);
    }
    GdipDisposeImage(bitmap);
}
void image_mosaic(Image *im,const Image *src,int x,int y,int block) {
    int bx,by,xx,yy;
    /* A stroke covers a 3 x 3 block brush. Sample immutable pre-stroke data. */
    for(by=(y/block-1)*block;by<=(y/block+1)*block;by+=block) for(bx=(x/block-1)*block;bx<=(x/block+1)*block;bx+=block) {
        unsigned long long a=0,r=0,g=0,b=0,n=0; DWORD pixel;
        if(bx<0 || by<0 || bx>=im->width || by>=im->height) continue;
        for(yy=by;yy<by+block && yy<im->height;yy++) for(xx=bx;xx<bx+block && xx<im->width;xx++) {
            DWORD p=src->pixels[(SIZE_T)yy*src->width+xx]; unsigned av=p>>24;
            a+=av; r+=((p>>16)&255)*av; g+=((p>>8)&255)*av; b+=(p&255)*av; n++;
        }
        pixel=a?((DWORD)(a/n)<<24)|((DWORD)(r/a)<<16)|((DWORD)(g/a)<<8)|(DWORD)(b/a):0;
        for(yy=by;yy<by+block && yy<im->height;yy++) for(xx=bx;xx<bx+block && xx<im->width;xx++) im->pixels[(SIZE_T)yy*im->width+xx]=pixel;
    }
}
void history_clear(History *h) { int i; for(i=0;i<h->count;i++) image_free(&h->entries[i].image); memset(h,0,sizeof(*h)); }
static void history_drop_first(History *h) {
    int i; h->bytes-=(SIZE_T)h->entries[0].image.width*h->entries[0].image.height*4;
    image_free(&h->entries[0].image);
    for(i=1;i<h->count;i++) h->entries[i-1]=h->entries[i];
    h->count--;
}
BOOL history_push(History *h,const Image *im,BOOL dirty) {
    Image copy; SIZE_T bytes=(SIZE_T)im->width*im->height*4;
    if(!image_clone(im,&copy)) return FALSE;
    while(h->count && (h->count>=HISTORY_LIMIT || h->bytes+bytes>256ULL*1024*1024)) history_drop_first(h);
    h->entries[h->count].image=copy; h->entries[h->count].dirty=dirty; h->count++; h->bytes+=bytes; return TRUE;
}
BOOL history_transfer(History *from,History *to,Image *im,BOOL *dirty) {
    Snapshot *s;
    if(!from->count || !history_push(to,im,*dirty)) return FALSE;
    s=&from->entries[--from->count]; from->bytes-=(SIZE_T)s->image.width*s->image.height*4;
    image_free(im); *im=s->image; *dirty=s->dirty; memset(s,0,sizeof(*s)); return TRUE;
}
