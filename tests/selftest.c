#include "image.h"

static FILE *log_file;
static int passed,failed;
static void check(BOOL condition,const char *name) {
    fprintf(log_file,"%s  %s\n",condition?"PASS":"FAIL",name);
    if(condition) passed++; else failed++;
}
static BOOL same(const Image *a,const Image *b) {
    return a->pixels && b->pixels && a->width==b->width && a->height==b->height && !memcmp(a->pixels,b->pixels,(SIZE_T)a->width*a->height*4);
}
static void path_join(WCHAR *out,LPCWSTR folder,LPCWSTR name) { _snwprintf(out,32768,L"%ls\\%ls",folder,name); out[32767]=0; }
static unsigned long long file_size(LPCWSTR path) {
    WIN32_FILE_ATTRIBUTE_DATA data;
    if(!GetFileAttributesExW(path,GetFileExInfoStandard,&data)) return 0;
    return ((unsigned long long)data.nFileSizeHigh<<32)|data.nFileSizeLow;
}
static int changed_pixels(const Image *im) { int n=0; SIZE_T i; for(i=0;i<(SIZE_T)im->width*im->height;i++) if(im->pixels[i]) n++; return n; }
static BOOL add_exif_orientation(LPCWSTR input,LPCWSTR output,WORD orientation) {
    BYTE exif[]={0xff,0xe1,0x00,0x22,'E','x','i','f',0,0,'I','I',42,0,8,0,0,0,1,0,
                 0x12,1,3,0,1,0,0,0,1,0,0,0,0,0,0,0};
    FILE *in=_wfopen(input,L"rb"),*out=NULL; BYTE *data=NULL; long size; BOOL ok=FALSE;
    if(!in) return FALSE;
    fseek(in,0,SEEK_END); size=ftell(in); fseek(in,0,SEEK_SET);
    if(size<2) goto done;
    data=allocate((SIZE_T)size); if(!data || fread(data,1,(SIZE_T)size,in)!=(SIZE_T)size) goto done;
    if(data[0]!=0xff || data[1]!=0xd8) goto done;
    out=_wfopen(output,L"wb"); if(!out) goto done;
    exif[28]=(BYTE)orientation;
    ok=fwrite(data,1,2,out)==2 && fwrite(exif,1,sizeof(exif),out)==sizeof(exif) && fwrite(data+2,1,(SIZE_T)size-2,out)==(SIZE_T)size-2;
done:
    if(out && fclose(out)) ok=FALSE;
    fclose(in); release(data); return ok;
}

int run_selftest(LPCWSTR folder) {
    WCHAR *path=allocate(32768*sizeof(WCHAR));
    Image a={0},b={0},c={0},d={0},source={0},decoded={0}; History undo={0},redo={0};
    BOOL dirty=FALSE; int i,x,y; float dpi=0; unsigned long long compressed_size=0,large=0;
    if(!path) return 2;
    path_join(path,folder,L"selftest.txt"); log_file=_wfopen(path,L"wb");
    if(!log_file) { release(path); return 2; }
    passed=failed=0;
    check(!image_create(&a,0,10),"reject zero width");
    check(!image_create(&a,-1,10),"reject negative width");
    check(!image_create(&a,100001,1),"reject excessive dimension");
    check(!image_create(&a,20000,20000),"reject more than 100 million pixels");
    if(!image_create(&a,3,2)) goto out;
    for(i=0;i<6;i++) a.pixels[i]=0xff000001+(DWORD)i;
    check(image_clone(&a,&b) && same(&a,&b),"clone copies pixels");
    if(b.pixels) { b.pixels[0]=0; check(a.pixels[0]!=b.pixels[0],"clone owns independent pixels"); } image_free(&b);
    check(image_rotate(&a,&b,TRUE),"clockwise rotation succeeds");
    if(b.pixels) {
        check(b.width==2 && b.height==3,"rotation swaps dimensions");
        check(b.pixels[0]==a.pixels[3] && b.pixels[1]==a.pixels[0] && b.pixels[5]==a.pixels[2],"clockwise rotation maps pixels");
        check(image_rotate(&b,&c,FALSE) && same(&a,&c),"inverse rotation restores image");
    }
    image_free(&b); image_free(&c);
    image_clone(&a,&b);
    for(i=0;i<4;i++) { if(!image_rotate(&b,&c,TRUE)) break; image_free(&b); b=c; memset(&c,0,sizeof(c)); }
    check(same(&a,&b),"four rotations preserve pixels"); image_free(&b);
    {
        RECT r={1,0,3,2},invalid={-1,0,2,2},empty={1,1,1,2};
        check(image_crop(&a,&b,r),"crop succeeds");
        if(b.pixels) check(b.width==2 && b.height==2 && b.pixels[0]==a.pixels[1] && b.pixels[3]==a.pixels[5],"crop selects exact pixels");
        image_free(&b); check(!image_crop(&a,&b,invalid),"crop rejects out of bounds");
        check(!image_crop(&a,&b,empty),"crop rejects empty selection");
    }
    check(image_resize(&a,&b,3,2) && same(&a,&b),"identity resize preserves pixels"); image_free(&b);
    image_create(&b,2,2); if(!b.pixels) goto out;
    b.pixels[0]=0xffff0000; b.pixels[1]=0xff00ff00; b.pixels[2]=0xff0000ff; b.pixels[3]=0xffffffff;
    check(image_resize(&b,&c,1,1),"downsample succeeds");
    if(c.pixels) check(c.pixels[0]==0xff808080,"area downsample averages colors");
    image_free(&c);
    b.pixels[0]=0xffff0000; b.pixels[1]=0x0000ff00; b.pixels[2]=0xffff0000; b.pixels[3]=0x000000ff;
    check(image_resize(&b,&c,1,1),"transparent downsample succeeds");
    if(c.pixels) check(c.pixels[0]==0x80ff0000,"alpha weighted downsample avoids color fringe");
    image_free(&c);
    check(image_resize(&b,&c,7,9) && c.width==7 && c.height==9,"bilinear enlargement succeeds"); image_free(&b); image_free(&c);

    check(history_push(&undo,&a,FALSE),"history stores snapshot");
    a.pixels[0]=0xffabcdef; dirty=TRUE;
    check(history_transfer(&undo,&redo,&a,&dirty) && !dirty && a.pixels[0]==0xff000001,"undo restores pixels and clean state");
    check(history_transfer(&redo,&undo,&a,&dirty) && dirty && a.pixels[0]==0xffabcdef,"redo restores edited state");
    for(i=0;i<20;i++) history_push(&undo,&a,TRUE);
    check(undo.count==HISTORY_LIMIT,"history enforces step limit");
    check(undo.bytes==(SIZE_T)HISTORY_LIMIT*3*2*4,"history accounts allocated bytes");
    history_clear(&undo); history_clear(&redo);
    check(!undo.count && !undo.bytes,"history clears memory accounting");

    image_create(&b,64,64); if(!b.pixels) goto out;
    for(i=1;i<=4;i++) {
        memset(b.pixels,0,64*64*4);
        image_mark(&b,i,8.5f,8.5f,50.5f,50.5f,0xffff0000,4);
        check(changed_pixels(&b)>30,i==1?"paint brush writes pixels":i==2?"line writes pixels":i==3?"rectangle writes pixels":"ellipse writes pixels");
        if(i>=3) check(b.pixels[32*64+32]==0,"outlined shape preserves center");
    }
    image_free(&b);
    image_create(&source,128,96); if(!source.pixels) goto out;
    for(y=0;y<source.height;y++) for(x=0;x<source.width;x++) {
        DWORD hash=(DWORD)(x*1664525u+y*1013904223u);
        source.pixels[(SIZE_T)y*source.width+x]=0xff000000|(hash&0xffffff);
    }
    image_clone(&source,&b);
    if(!b.pixels) goto out;
    image_mosaic(&b,&source,32,32,8); image_clone(&b,&c); image_mosaic(&b,&source,32,32,8);
    check(same(&b,&c),"mosaic is stable across repeated stroke samples");
    check(b.pixels[32*128+32]==b.pixels[39*128+39],"mosaic produces uniform blocks");
    check(b.pixels[0]==source.pixels[0],"mosaic preserves pixels outside brush");
    check(b.pixels[32*128+32]!=source.pixels[32*128+32],"mosaic modifies source pixels");
    image_free(&b); image_free(&c);

    for(i=0;i<5;i++) {
        static LPCWSTR names[]={L"sample-01.png",L"sample-02.jpg",L"sample-03.bmp",L"sample-04.gif",L"sample-05.tiff"};
        static const char *save_names[]={"PNG encoding","JPEG encoding","BMP encoding","GIF encoding","TIFF encoding"};
        static const char *load_names[]={"PNG decoding","JPEG decoding","BMP decoding","GIF decoding","TIFF decoding"};
        path_join(path,folder,names[i]); check(image_save(&source,path,i,90,FALSE),save_names[i]);
        check(image_load(path,&decoded,&dpi),load_names[i]);
        if(decoded.pixels) {
            check(decoded.width==128 && decoded.height==96,"format conversion preserves dimensions");
            if(i==0 || i==2 || i==4) check(same(&source,&decoded),"lossless format preserves opaque pixels");
        }
        image_free(&decoded);
    }
    {
        WCHAR *input=allocate(32768*sizeof(WCHAR));
        if(input) {
            path_join(input,folder,L"sample-02.jpg"); path_join(path,folder,L"orientation-6.jpg");
            check(add_exif_orientation(input,path,6),"create EXIF orientation fixture");
            check(image_load(input,&b,NULL) && image_rotate(&b,&c,TRUE) && image_load(path,&decoded,NULL) && same(&c,&decoded),"EXIF orientation 6 rotates JPEG upright");
            image_free(&b); image_free(&c); image_free(&decoded); release(input);
        } else check(FALSE,"allocate EXIF fixture path");
    }
    path_join(path,folder,L"示例-中文路径.png");
    check(image_save(&source,path,0,90,FALSE) && image_load(path,&decoded,NULL) && same(&source,&decoded),"Unicode path round trip");
    image_free(&decoded);
    path_join(path,folder,L"quality-25.jpg"); check(image_save(&source,path,1,25,FALSE),"JPEG quality 25 encoding"); compressed_size=file_size(path);
    path_join(path,folder,L"quality-95.jpg"); check(image_save(&source,path,1,95,FALSE),"JPEG quality 95 encoding"); large=file_size(path);
    check(compressed_size>0 && compressed_size<large,"JPEG quality changes actual compressed size");

    image_create(&b,16,16); if(!b.pixels) goto out;
    for(i=0;i<256;i++) b.pixels[i]=0x80ff0000;
    path_join(path,folder,L"alpha.png"); check(image_save(&b,path,0,90,FALSE) && image_load(path,&c,NULL) && same(&b,&c),"PNG preserves partial alpha"); image_free(&c);
    path_join(path,folder,L"alpha-white.png");
    check(image_save(&b,path,0,90,TRUE) && image_load(path,&c,NULL),"optional white background encoding");
    if(c.pixels) check(c.pixels[0]==0xffff7f7f,"white background composites alpha correctly");
    image_free(&c);
    path_join(path,folder,L"alpha-white.bmp");
    check(image_save(&b,path,2,90,FALSE) && image_load(path,&c,NULL),"BMP composites white background");
    if(c.pixels) check(c.pixels[0]==0xffff7f7f,"BMP output has opaque blended pixels");
    image_free(&c);
    path_join(path,folder,L"this-file-does-not-exist.png"); check(!image_load(path,&c,NULL),"missing image is rejected");
    check(!image_save(&source,path,9,90,FALSE),"invalid encoder index is rejected");
out:
    if(!source.pixels) check(FALSE,"test allocation succeeds");
    image_free(&a); image_free(&b); image_free(&c); image_free(&d); image_free(&source); image_free(&decoded);
    history_clear(&undo); history_clear(&redo);
    fprintf(log_file,"\n%d passed, %d failed\n",passed,failed); fclose(log_file); release(path); return failed?1:0;
}
