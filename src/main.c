#include "image.h"
#include "resource.h"
#include "icons.h"
#include "theme.h"
#include <uxtheme.h>

#define PATH_CAP 32768
#define TOOL_PAN 0
#define TOOL_PEN 1
#define TOOL_LINE 2
#define TOOL_RECT 3
#define TOOL_ELLIPSE 4
#define TOOL_MOSAIC 5
#define TOOL_CROP 6
#define INK theme.ink
#define MUTED theme.muted
#define ACCENT theme.accent
#define CANVAS theme.canvas
#define BAR theme.bar
#define BORDER theme.border
#define HOVER theme.hover
#define SELECTED theme.selected
#define DISABLED theme.disabled
#define HEADER_HEIGHT 56
#define FOOTER_HEIGHT 44

typedef struct { RECT rect; int id; LPCWSTR text; BOOL primary,selected,enabled; } Button;
typedef struct {
    HWND window,tooltip; HINSTANCE instance; HFONT font,font_small,title,hero,icons,icons_small,icons_chevron,icons_hero;
    double ui,zoom,pan_x,pan_y; BOOL fit,dirty,dragging,panning,crop_ready,stroke_changed;
    int width,height,tool,mark_tool,pen_width,mosaic_block,hover;
    BOOL adjusting_parameter,parameter_focused;
    int parameter_tool,parameter_original;
    RECT parameter_slider;
    POINT start,last,current; RECT crop;
    Image image; History undo,redo;
    WCHAR path[PATH_CAP],status[512];
    WCHAR **files; int file_count,file_index,file_capacity;
    unsigned long long file_size; float dpi;
    DWORD color; Button buttons[40]; int button_count;
    ULONG_PTR gdiplus; HMENU menu;
} App;
static App app;
static void command(int id);
static BOOL save_document(int mode);
static void rebuild_files(void);
static void show_menu(int id);
static void refresh_theme(void);

static int dip(int n) { return (int)(n*app.ui+0.5); }
static int min_i(int a,int b) { return a<b?a:b; }
static int max_i(int a,int b) { return a>b?a:b; }
static int clamp(int x,int a,int b) { return x<a?a:x>b?b:x; }
static BOOL inside(RECT r,int x,int y) { return x>=r.left && x<r.right && y>=r.top && y<r.bottom; }
static void copy_text(WCHAR *out,SIZE_T cap,LPCWSTR in) { if(cap) { _snwprintf(out,cap,L"%ls",in); out[cap-1]=0; } }
static LPCWSTR filename(LPCWSTR path) { const WCHAR *p=wcsrchr(path,L'\\'); return p?p+1:path; }
static LPCWSTR extension(LPCWSTR path) { const WCHAR *p=wcsrchr(filename(path),L'.'); return p?p:L""; }
static int format_from_path(LPCWSTR path) {
    LPCWSTR e=extension(path);
    if(!_wcsicmp(e,L".png")) return 0;
    if(!_wcsicmp(e,L".jpg") || !_wcsicmp(e,L".jpeg") || !_wcsicmp(e,L".jfif")) return 1;
    if(!_wcsicmp(e,L".bmp") || !_wcsicmp(e,L".dib")) return 2;
    if(!_wcsicmp(e,L".gif")) return 3;
    if(!_wcsicmp(e,L".tif") || !_wcsicmp(e,L".tiff")) return 4;
    if(!_wcsicmp(e,L".webp")) return 5;
    return -1;
}
static void redraw(void) { InvalidateRect(app.window,NULL,FALSE); }
static void notice(LPCWSTR text) { copy_text(app.status,COUNT(app.status),text); SetTimer(app.window,1,6000,NULL); redraw(); }
static void error(LPCWSTR text) { theme_message_box(app.window,text,L"WinImageViewer",MB_OK|MB_ICONERROR); }
static void update_title(void) {
    WCHAR title[1024];
    if(app.image.pixels) _snwprintf(title,COUNT(title),L"%ls%ls  ·  WinImageViewer",app.dirty?L"* ":L"",filename(app.path));
    else copy_text(title,COUNT(title),L"WinImageViewer · 图片工作台");
    title[COUNT(title)-1]=0; SetWindowTextW(app.window,title);
}
static RECT canvas_rect(void) { RECT r={0,dip(HEADER_HEIGHT),app.width,app.height-dip(FOOTER_HEIGHT)}; return r; }
static double fit_zoom(void) {
    RECT r=canvas_rect(); double x,y;
    if(!app.image.pixels) return 1;
    x=(double)max_i(1,r.right-r.left-dip(184))/app.image.width;
    y=(double)max_i(1,r.bottom-r.top-dip(88))/app.image.height;
    return x<y?x:y;
}
static double current_zoom(void) { return app.fit?fit_zoom():app.zoom; }
static void image_origin(double *x,double *y) {
    RECT r=canvas_rect(); double z=current_zoom();
    *x=(r.right-app.image.width*z)*0.5+app.pan_x;
    *y=r.top+(r.bottom-r.top-app.image.height*z)*0.5+app.pan_y;
}
static POINT image_point(int x,int y,BOOL edge) {
    double ox,oy,z=current_zoom(); POINT p;
    image_origin(&ox,&oy);
    p.x=clamp((int)floor((x-ox)/z),0,max_i(0,app.image.width-(edge?0:1)));
    p.y=clamp((int)floor((y-oy)/z),0,max_i(0,app.image.height-(edge?0:1))); return p;
}
static BOOL on_image(int x,int y) {
    double ox,oy,z=current_zoom(); image_origin(&ox,&oy);
    return app.image.pixels && inside(canvas_rect(),x,y) && x>=dip(76) && x<app.width-dip(76) && x>=ox && y>=oy && x<ox+app.image.width*z && y<oy+app.image.height*z;
}
static void reset_view(void) { app.fit=TRUE; app.pan_x=app.pan_y=0; app.crop_ready=FALSE; app.dragging=app.panning=FALSE; }
static void set_zoom(double zoom,int anchor_x,int anchor_y) {
    double ox,oy,old=current_zoom(),ix,iy; RECT r=canvas_rect();
    if(!app.image.pixels) return;
    image_origin(&ox,&oy); ix=(anchor_x-ox)/old; iy=(anchor_y-oy)/old;
    app.zoom=zoom<0.01?0.01:zoom>32?32:zoom; app.fit=FALSE;
    app.pan_x=anchor_x-ix*app.zoom-(r.right-app.image.width*app.zoom)*0.5;
    app.pan_y=anchor_y-iy*app.zoom-r.top-(r.bottom-r.top-app.image.height*app.zoom)*0.5;
    redraw();
}
static void free_file_list(void) {
    int i; for(i=0;i<app.file_count;i++) release(app.files[i]);
    release(app.files); app.files=NULL; app.file_count=app.file_capacity=0; app.file_index=-1;
}
static BOOL add_file(LPCWSTR path) {
    WCHAR *s; SIZE_T bytes=(wcslen(path)+1)*sizeof(WCHAR);
    if(app.file_count==app.file_capacity) {
        int capacity=app.file_capacity?app.file_capacity*2:64;
        WCHAR **list=allocate((SIZE_T)capacity*sizeof(*list));
        if(!list) return FALSE;
        if(app.files) memcpy(list,app.files,(SIZE_T)app.file_count*sizeof(*list));
        release(app.files); app.files=list; app.file_capacity=capacity;
    }
    s=allocate(bytes); if(!s) return FALSE;
    memcpy(s,path,bytes); app.files[app.file_count++]=s; return TRUE;
}
static int __cdecl compare_paths(const void *a,const void *b) {
    return StrCmpLogicalW(*(const WCHAR *const*)a,*(const WCHAR *const*)b);
}
static void rebuild_files(void) {
    WCHAR *folder=allocate(PATH_CAP*sizeof(WCHAR)),*full=allocate(PATH_CAP*sizeof(WCHAR));
    WIN32_FIND_DATAW data; HANDLE find; WCHAR *slash; int i;
    free_file_list();
    if(!folder || !full) { release(folder); release(full); return; }
    copy_text(folder,PATH_CAP,app.path); slash=wcsrchr(folder,L'\\');
    if(!slash) { release(folder); release(full); return; } slash[1]=0;
    _snwprintf(full,PATH_CAP,L"%ls*",folder); find=FindFirstFileW(full,&data);
    if(find!=INVALID_HANDLE_VALUE) {
        do {
            if(!(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) && format_from_path(data.cFileName)>=0) {
                if(wcslen(folder)+wcslen(data.cFileName)+1>=PATH_CAP) continue;
                _snwprintf(full,PATH_CAP,L"%ls%ls",folder,data.cFileName);
                if(!add_file(full)) break;
            }
        } while(FindNextFileW(find,&data)); FindClose(find);
    }
    for(i=0;i<app.file_count;i++) if(!_wcsicmp(app.files[i],app.path)) break;
    if(i==app.file_count) add_file(app.path);
    if(app.file_count) qsort(app.files,(SIZE_T)app.file_count,sizeof(*app.files),compare_paths);
    for(i=0;i<app.file_count;i++) if(!_wcsicmp(app.files[i],app.path)) { app.file_index=i; break; }
    release(folder); release(full);
}
static void refresh_file_size(void) {
    WIN32_FILE_ATTRIBUTE_DATA data; app.file_size=0;
    if(GetFileAttributesExW(app.path,GetFileExInfoStandard,&data)) app.file_size=((unsigned long long)data.nFileSizeHigh<<32)|data.nFileSizeLow;
}
static BOOL confirm_discard(void) {
    int result;
    if(!app.dirty) return TRUE;
    result=theme_message_box(app.window,L"当前图片有未保存的编辑。\n\n是否先另存为？",L"保存编辑",MB_YESNOCANCEL|MB_ICONQUESTION);
    if(result==IDCANCEL) return FALSE;
    return result!=IDYES || save_document(0);
}
static BOOL load_path(LPCWSTR path,BOOL rebuild) {
    WCHAR *absolute=allocate(PATH_CAP*sizeof(WCHAR)); Image next={0}; float dpi=96; BOOL ok=FALSE;
    if(!absolute) return FALSE;
    {
        DWORD length=GetFullPathNameW(path,PATH_CAP,absolute,NULL);
        if(!length || length>=PATH_CAP) { error(L"图片路径过长或无效。"); release(absolute); return FALSE; }
    }
    if(!confirm_discard()) { release(absolute); return FALSE; }
    SetCursor(LoadCursorW(NULL,IDC_WAIT));
    if(image_load(absolute,&next,&dpi)) {
        image_free(&app.image); app.image=next; app.dpi=dpi; app.dirty=FALSE;
        history_clear(&app.undo); history_clear(&app.redo);
        copy_text(app.path,COUNT(app.path),absolute); refresh_file_size();
        if(rebuild) rebuild_files();
        reset_view(); update_title(); notice(L"滚轮缩放 · 拖动平移 · 顶部选择编辑工具"); ok=TRUE;
    } else if(format_from_path(absolute)==5) error(L"无法读取此 WebP 图片。\n\n请确认系统已安装 Microsoft「WebP 图像扩展」，并检查文件是否损坏或超过 1 亿像素。");
    else error(L"无法读取此图片。\n\n支持 PNG、JPEG、BMP、GIF、TIFF、WebP。请检查文件是否损坏或超过 1 亿像素。\nWebP 需要系统 WebP 解码器。HEIC、AVIF 暂不支持。");
    SetCursor(LoadCursorW(NULL,IDC_ARROW)); release(absolute); return ok;
}
static UINT_PTR CALLBACK file_dialog_hook(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    (void)wp;
    if(message==WM_NOTIFY && ((NMHDR*)lp)->code==CDN_INITDONE) theme_center_window(GetParent(window));
    return 0;
}
static UINT_PTR CALLBACK color_dialog_hook(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    (void)wp; (void)lp;
    if(message==WM_INITDIALOG) theme_center_window(window);
    return 0;
}
static void open_dialog(void) {
    OPENFILENAMEW dialog={0}; WCHAR *path=allocate(PATH_CAP*sizeof(WCHAR));
    if(!path) return;
    dialog.lStructSize=sizeof(dialog); dialog.hwndOwner=app.window;
    dialog.lpstrFilter=L"常见图片 (*.png;*.jpg;*.jpeg;*.jfif;*.bmp;*.dib;*.gif;*.tif;*.tiff;*.webp)\0*.png;*.jpg;*.jpeg;*.jfif;*.bmp;*.dib;*.gif;*.tif;*.tiff;*.webp\0WebP 图片 (*.webp)\0*.webp\0所有文件\0*.*\0";
    dialog.lpstrFile=path; dialog.nMaxFile=PATH_CAP; dialog.lpstrTitle=L"打开图片";
    dialog.Flags=OFN_EXPLORER|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_ENABLEHOOK;
    dialog.lpfnHook=file_dialog_hook;
    if(GetOpenFileNameW(&dialog)) load_path(path,TRUE);
    release(path);
}
static BOOL begin_edit(void) {
    if(!history_push(&app.undo,&app.image,app.dirty)) { error(L"内存不足，无法保存撤销记录。此次编辑未执行。"); return FALSE; }
    history_clear(&app.redo); return TRUE;
}
static void edited(void) { app.dirty=TRUE; update_title(); redraw(); }
static BOOL commit_image(Image *next) {
    if(!begin_edit()) { image_free(next); return FALSE; }
    image_free(&app.image); app.image=*next; memset(next,0,sizeof(*next)); reset_view(); edited(); return TRUE;
}

typedef struct { int width,height; BOOL updating; } ResizeOptions;
static INT_PTR CALLBACK resize_proc(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    INT_PTR themed;
    ResizeOptions *o=(ResizeOptions*)GetWindowLongPtrW(window,DWLP_USER);
    if(theme_dialog_message(window,message,wp,lp,&themed)) return themed;
    if(message==WM_INITDIALOG) {
        theme_dialog_init(window);
        o=(ResizeOptions*)lp; SetWindowLongPtrW(window,DWLP_USER,(LONG_PTR)o);
        SetDlgItemInt(window,IDC_WIDTH,(UINT)o->width,FALSE); SetDlgItemInt(window,IDC_HEIGHT,(UINT)o->height,FALSE);
        SendDlgItemMessageW(window,IDC_WIDTH,EM_SETLIMITTEXT,6,0); SendDlgItemMessageW(window,IDC_HEIGHT,EM_SETLIMITTEXT,6,0);
        CheckDlgButton(window,IDC_LOCK,BST_CHECKED); return TRUE;
    }
    if(message==WM_COMMAND && o) {
        int id=LOWORD(wp);
        if(id==IDCANCEL) { EndDialog(window,0); return TRUE; }
        if(id==IDOK) {
            UINT w=GetDlgItemInt(window,IDC_WIDTH,NULL,FALSE),h=GetDlgItemInt(window,IDC_HEIGHT,NULL,FALSE);
            if(!w || !h || w>100000 || h>100000 || (SIZE_T)w*h>MAX_PIXELS) { theme_message_box(window,L"宽度和高度须为 1–100000 的整数，总像素不能超过 1 亿。",L"分辨率无效",MB_OK|MB_ICONWARNING); return TRUE; }
            o->width=(int)w; o->height=(int)h; EndDialog(window,1); return TRUE;
        }
        if((id==IDC_WIDTH || id==IDC_HEIGHT) && HIWORD(wp)==EN_CHANGE && !o->updating && IsDlgButtonChecked(window,IDC_LOCK)==BST_CHECKED) {
            UINT value=GetDlgItemInt(window,id,NULL,FALSE); double ratio=(double)app.image.width/app.image.height;
            if(value) {
                double paired=id==IDC_WIDTH?value/ratio:value*ratio;
                if(paired>100000) paired=100000;
                o->updating=TRUE;
                SetDlgItemInt(window,id==IDC_WIDTH?IDC_HEIGHT:IDC_WIDTH,(UINT)max_i(1,(int)(paired+0.5)),FALSE);
                o->updating=FALSE;
            }
        }
    }
    return FALSE;
}
typedef struct { int format,quality; BOOL white,compress; } ExportOptions;
static void update_quality(HWND window,int format) {
    WCHAR label[64];
    int quality=(int)SendDlgItemMessageW(window,IDC_QUALITY,TBM_GETPOS,0,0);
    EnableWindow(GetDlgItem(window,IDC_QUALITY),format==1);
    _snwprintf(label,COUNT(label),format==1?L"%d / 100":L"不适用",quality);
    SetDlgItemTextW(window,IDC_QUALITY_VALUE,label);
    InvalidateRect(GetDlgItem(window,IDC_QUALITY),NULL,TRUE);
}
static INT_PTR CALLBACK export_proc(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    INT_PTR themed;
    ExportOptions *o=(ExportOptions*)GetWindowLongPtrW(window,DWLP_USER);
    if(theme_dialog_message(window,message,wp,lp,&themed)) return themed;
    if(message==WM_INITDIALOG) {
        theme_dialog_init(window);
        static LPCWSTR names[]={L"PNG · 无损 / 透明",L"JPEG · 有损压缩",L"BMP · 位图",L"GIF · 256 色",L"TIFF · 高质量"}; int i;
        o=(ExportOptions*)lp; SetWindowLongPtrW(window,DWLP_USER,(LONG_PTR)o);
        for(i=0;i<5;i++) SendDlgItemMessageW(window,IDC_FORMAT,CB_ADDSTRING,0,(LPARAM)names[i]);
        SendDlgItemMessageW(window,IDC_FORMAT,CB_SETCURSEL,(WPARAM)o->format,0);
        SendDlgItemMessageW(window,IDC_QUALITY,TBM_SETRANGE,TRUE,MAKELPARAM(1,100));
        SendDlgItemMessageW(window,IDC_QUALITY,TBM_SETPAGESIZE,0,5);
        SendDlgItemMessageW(window,IDC_QUALITY,TBM_SETPOS,TRUE,o->quality);
        update_quality(window,o->format);
        if(o->compress) { SetWindowTextW(window,L"压缩图片"); SetDlgItemTextW(window,IDC_NOTE,L"拖动滑块调整 JPEG 质量，建议 70–85。质量越低压缩越强，文件大小取决于图片内容。"); }
        return TRUE;
    }
    if(message==WM_HSCROLL && o && (HWND)lp==GetDlgItem(window,IDC_QUALITY)) {
        update_quality(window,(int)SendDlgItemMessageW(window,IDC_FORMAT,CB_GETCURSEL,0,0)); return TRUE;
    }
    if(message==WM_COMMAND && o) {
        int id=LOWORD(wp);
        if(id==IDCANCEL) { EndDialog(window,0); return TRUE; }
        if(id==IDC_FORMAT && HIWORD(wp)==CBN_SELCHANGE) {
            int f=(int)SendDlgItemMessageW(window,IDC_FORMAT,CB_GETCURSEL,0,0);
            update_quality(window,f); return TRUE;
        }
        if(id==IDOK) {
            o->format=(int)SendDlgItemMessageW(window,IDC_FORMAT,CB_GETCURSEL,0,0);
            o->quality=(int)SendDlgItemMessageW(window,IDC_QUALITY,TBM_GETPOS,0,0);
            if(o->format==1 && (o->quality<1 || o->quality>100)) { theme_message_box(window,L"JPEG 质量请输入 1 到 100。",L"质量无效",MB_OK|MB_ICONWARNING); return TRUE; }
            o->white=IsDlgButtonChecked(window,IDC_WHITE)==BST_CHECKED;
            EndDialog(window,1); return TRUE;
        }
    }
    return FALSE;
}
static BOOL save_document(int mode) {
    static LPCWSTR suffix[]={L"png",L"jpg",L"bmp",L"gif",L"tiff"};
    static LPCWSTR filters[]={L"PNG 图片\0*.png\0",L"JPEG 图片\0*.jpg;*.jpeg\0",L"BMP 图片\0*.bmp\0",L"GIF 图片\0*.gif\0",L"TIFF 图片\0*.tiff;*.tif\0"};
    OPENFILENAMEW dialog={0}; ExportOptions o={0,85,FALSE,FALSE};
    WCHAR *path=NULL,*temp=NULL,*folder=NULL,*dot,*slash; BOOL ok=FALSE; int i;
    unsigned long long before=app.file_size;
    int source_format=format_from_path(app.path),default_format=source_format>=0 && source_format<5?source_format:0;
    if(!app.image.pixels) return FALSE;
    if(mode) {
        o.format=mode==2?1:default_format; o.compress=mode==2; o.quality=mode==2?78:90;
        if(DialogBoxParamW(app.instance,MAKEINTRESOURCEW(IDD_EXPORT),app.window,export_proc,(LPARAM)&o)!=1) return FALSE;
    } else o.format=default_format;
    path=allocate(PATH_CAP*sizeof(WCHAR)); temp=allocate(PATH_CAP*sizeof(WCHAR)); folder=allocate(PATH_CAP*sizeof(WCHAR));
    if(!path || !temp || !folder) goto done;
    copy_text(path,PATH_CAP,app.path); dot=wcsrchr((WCHAR*)filename(path),L'.'); if(dot) *dot=0;
    if(wcslen(path)+32>=PATH_CAP) goto done;
    {
        SIZE_T n=wcslen(path); _snwprintf(path+n,PATH_CAP-n,L"-%ls.%ls",mode==2?L"compressed":L"edited",suffix[o.format]);
    }
    dialog.lStructSize=sizeof(dialog); dialog.hwndOwner=app.window; dialog.lpstrFile=path; dialog.nMaxFile=PATH_CAP;
    dialog.lpstrFilter=filters[o.format]; dialog.lpstrDefExt=suffix[o.format]; dialog.lpstrTitle=mode==2?L"保存压缩图片":L"另存为";
    dialog.Flags=OFN_EXPLORER|OFN_PATHMUSTEXIST|OFN_OVERWRITEPROMPT|OFN_NOCHANGEDIR|OFN_ENABLEHOOK;
    dialog.lpfnHook=file_dialog_hook;
    if(!GetSaveFileNameW(&dialog)) goto done;
    if(format_from_path(path)!=o.format) { error(L"文件扩展名与导出格式不一致。请重新保存，并使用所选格式的扩展名。"); goto done; }
    copy_text(folder,PATH_CAP,path); slash=wcsrchr(folder,L'\\'); if(!slash) goto done; slash[1]=0;
    /* Encode beside the destination, then replace it atomically. */
    if(!GetTempFileNameW(folder,L"wiv",0,temp)) { error(L"无法创建临时文件，请检查保存目录的写入权限。"); goto done; }
    SetCursor(LoadCursorW(NULL,IDC_WAIT));
    ok=image_save(&app.image,temp,o.format,o.quality,o.white);
    if(ok) ok=MoveFileExW(temp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    if(!ok) { DeleteFileW(temp); error(L"保存失败。请检查磁盘空间、目录权限，或关闭正在占用目标文件的程序。"); }
    else {
        WCHAR text[512];
        copy_text(app.path,COUNT(app.path),path); refresh_file_size(); rebuild_files(); app.dpi=96;
        app.dirty=FALSE;
        for(i=0;i<app.undo.count;i++) app.undo.entries[i].dirty=TRUE;
        for(i=0;i<app.redo.count;i++) app.redo.entries[i].dirty=TRUE;
        _snwprintf(text,COUNT(text),L"已保存 · %.1f KB → %.1f KB（%ls）",before/1024.0,app.file_size/1024.0,suffix[o.format]);
        update_title(); notice(text);
    }
    SetCursor(LoadCursorW(NULL,IDC_ARROW));
done:
    release(path); release(temp); release(folder); return ok;
}

static void fill(HDC dc,RECT r,COLORREF color) { HBRUSH b=CreateSolidBrush(color); FillRect(dc,&r,b); DeleteObject(b); }
static void text(HDC dc,LPCWSTR value,RECT r,HFONT font,COLORREF color,UINT align) {
    HGDIOBJ old=SelectObject(dc,font); SetBkMode(dc,TRANSPARENT); SetTextColor(dc,color);
    DrawTextW(dc,value,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX|align); SelectObject(dc,old);
}
static RECT rect(int x,int y,int w,int h) { RECT r={dip(x),dip(y),dip(x+w),dip(y+h)}; return r; }
static void round_box(HDC dc,RECT r,COLORREF color,COLORREF border,int radius) {
    HBRUSH brush=CreateSolidBrush(color); HPEN pen=CreatePen(PS_SOLID,1,border);
    HGDIOBJ ob=SelectObject(dc,brush),op=SelectObject(dc,pen);
    RoundRect(dc,r.left,r.top,r.right,r.bottom,dip(radius),dip(radius));
    SelectObject(dc,ob); SelectObject(dc,op); DeleteObject(brush); DeleteObject(pen);
}
static BOOL enabled_command(int id) {
    if(id==ID_OPEN || id==ID_HELP || id==ID_EXIT || id==ID_MENU_FILE) return TRUE;
    if(!app.image.pixels) return FALSE;
    if(id==ID_UNDO) return app.undo.count>0;
    if(id==ID_REDO) return app.redo.count>0;
    if(id==ID_PREV) return app.file_index>0;
    if(id==ID_NEXT) return app.file_index>=0 && app.file_index<app.file_count-1;
    if(id==ID_APPLY_CROP) return app.crop_ready;
    return TRUE;
}
static void update_tooltip_bounds(int id,RECT bounds) {
    TOOLINFOW tip={0};
    if(!app.tooltip) return;
    tip.cbSize=sizeof(tip); tip.hwnd=app.window; tip.uId=(UINT_PTR)id;
    if(!SendMessageW(app.tooltip,TTM_GETTOOLINFOW,0,(LPARAM)&tip) || EqualRect(&tip.rect,&bounds)) return;
    tip.rect=bounds;
    SendMessageW(app.tooltip,TTM_NEWTOOLRECTW,0,(LPARAM)&tip);
}
static COLORREF button_foreground(int id,BOOL primary,BOOL selected) {
    return !enabled_command(id)?DISABLED:primary || (theme.high_contrast && (selected || app.hover==id))?theme.accent_text:selected?ACCENT:INK;
}
static void glyph(HDC dc,LPCWSTR value,RECT bounds,HFONT font,COLORREF color) {
    HGDIOBJ old=SelectObject(dc,font);
    SetBkMode(dc,TRANSPARENT); SetTextColor(dc,color);
    DrawTextW(dc,value,-1,&bounds,DT_SINGLELINE|DT_VCENTER|DT_CENTER|DT_NOPREFIX);
    SelectObject(dc,old);
}
static void button_at(HDC dc,int id,LPCWSTR label,RECT bounds,BOOL primary,BOOL selected) {
    Button *b=&app.buttons[app.button_count++]; COLORREF color,border;
    b->rect=bounds; b->id=id; b->text=label; b->primary=primary; b->selected=selected; b->enabled=enabled_command(id);
    color=primary?ACCENT:selected?SELECTED:app.hover==id?HOVER:BAR;
    if(!b->enabled) color=BAR;
    border=selected && b->enabled?theme.selected_border:color;
    round_box(dc,bounds,color,border,6);
    text(dc,label,bounds,app.font,button_foreground(id,primary,selected),DT_CENTER);
    update_tooltip_bounds(id,bounds);
}
static void button(HDC dc,int id,LPCWSTR label,int x,int y,int w,BOOL primary,BOOL selected) {
    button_at(dc,id,label,rect(x,y,w,36),primary,selected);
}
static LPCWSTR command_glyph(int id) {
    switch(id) {
    case ID_CROP: return ICON_CROP;
    case ID_ROTATE: return ICON_ROTATE;
    case ID_ANNOTATE: return ICON_EDIT;
    case ID_UNDO: return ICON_UNDO;
    case ID_REDO: return ICON_REDO;
    case ID_ZOOMIN: return ICON_ZOOM_IN;
    case ID_ZOOMOUT: return ICON_ZOOM_OUT;
    case ID_FIT: return ICON_FIT;
    default: return L"";
    }
}
static void icon_button_at(HDC dc,int id,RECT bounds,BOOL selected,BOOL small) {
    button_at(dc,id,L"",bounds,FALSE,selected);
    if(id==ID_MOSAIC) {
        /* Four shades of square pixels make the mosaic action recognizable. */
        static const BYTE shades[16]={255,110,210,75,145,235,85,190,220,80,165,245,100,195,255,130};
        COLORREF fg=button_foreground(id,FALSE,selected),bg=selected?SELECTED:app.hover==id?HOVER:BAR;
        int row,col,size=dip(20),cell=dip(4),gap=(size-cell*4)/3;
        int extent=cell*4+gap*3,left=(bounds.left+bounds.right-extent)/2,top=(bounds.top+bounds.bottom-extent)/2;
        for(row=0;row<4;row++) for(col=0;col<4;col++) {
            int a=theme.high_contrast?255:shades[row*4+col]; RECT pixel={left+col*(cell+gap),top+row*(cell+gap),left+col*(cell+gap)+cell,top+row*(cell+gap)+cell};
            COLORREF color=RGB((GetRValue(fg)*a+GetRValue(bg)*(255-a))/255,(GetGValue(fg)*a+GetGValue(bg)*(255-a))/255,(GetBValue(fg)*a+GetBValue(bg)*(255-a))/255);
            fill(dc,pixel,color);
        }
    } else glyph(dc,command_glyph(id),bounds,small?app.icons_small:app.icons,button_foreground(id,FALSE,selected));
}
static void icon_button(HDC dc,int id,int x,BOOL selected) {
    icon_button_at(dc,id,rect(x,10,36,36),selected,FALSE);
}
static void dropdown_button(HDC dc,int id,LPCWSTR label,int x,int width) {
    RECT bounds=rect(x,10,width,36),label_bounds=bounds,arrow_bounds=bounds;
    COLORREF color=button_foreground(id,FALSE,FALSE);
    button_at(dc,id,L"",bounds,FALSE,FALSE);
    label_bounds.left+=dip(12); label_bounds.right-=dip(24);
    arrow_bounds.left=arrow_bounds.right-dip(24); arrow_bounds.right-=dip(8);
    text(dc,label,label_bounds,app.font,color,DT_CENTER);
    glyph(dc,ICON_DOWN,arrow_bounds,app.icons_chevron,color);
}
static void create_tooltips(void) {
    static const int ids[]={ID_MENU_FILE,ID_CROP,ID_ROTATE,ID_ANNOTATE,ID_MOSAIC,ID_UNDO,ID_REDO,
                            ID_PREV,ID_NEXT,ID_ZOOMOUT,ID_ZOOMIN,ID_FIT,ID_ACTUAL,ID_COLOR,ID_MENU_TOOLS,ID_APPLY_CROP};
    static LPCWSTR labels[]={L"文件",L"剪裁",L"向右旋转 90° (R)",L"标注",L"马赛克",L"撤销 (Ctrl+Z)",L"重做 (Ctrl+Y)",
                             L"上一张 (←)",L"下一张 (→)",L"缩小 (−)",L"放大 (+)",L"适应窗口 (0)",L"实际像素 (1)",L"标注颜色",L"标注形状",L"确认剪裁 (Enter)"};
    TOOLINFOW tip={0}; int i;
    app.tooltip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,NULL,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,
                               CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,app.window,NULL,app.instance,NULL);
    if(!app.tooltip) return;
    tip.cbSize=sizeof(tip); tip.uFlags=TTF_SUBCLASS; tip.hwnd=app.window;
    for(i=0;i<(int)COUNT(ids);i++) {
        tip.uId=(UINT_PTR)ids[i]; tip.lpszText=(LPWSTR)labels[i];
        SendMessageW(app.tooltip,TTM_ADDTOOLW,0,(LPARAM)&tip);
    }
    SendMessageW(app.tooltip,WM_SETFONT,(WPARAM)app.font_small,TRUE);
    SendMessageW(app.tooltip,TTM_SETDELAYTIME,TTDT_INITIAL,450);
}
static void refresh_theme(void) {
    theme_refresh();
    if(app.window) theme_window(app.window);
    theme_menu(app.menu);
    if(app.tooltip) {
        SetWindowTheme(app.tooltip,theme.dark?L"":NULL,theme.dark?L"":NULL);
        SendMessageW(app.tooltip,TTM_SETTIPBKCOLOR,theme.bar,0);
        SendMessageW(app.tooltip,TTM_SETTIPTEXTCOLOR,theme.ink,0);
    }
    if(app.window) redraw();
}
static void toolbar_separator(HDC dc,int x) {
    fill(dc,rect(x,18,1,20),BORDER);
}
static BOOL on_parameter_slider(int x,int y) {
    RECT hit=app.parameter_slider;
    if(!app.image.pixels || IsRectEmpty(&hit)) return FALSE;
    InflateRect(&hit,dip(8),0);
    return inside(hit,x,y);
}
static void set_parameter(int value,int tool) {
    if(tool==TOOL_MOSAIC) app.mosaic_block=clamp(value,4,64);
    else app.pen_width=clamp(value,1,100);
    redraw();
}
static void drag_parameter(int x) {
    int minimum=app.parameter_tool==TOOL_MOSAIC?4:1,maximum=app.parameter_tool==TOOL_MOSAIC?64:100;
    int width=app.parameter_slider.right-app.parameter_slider.left;
    if(width>0) set_parameter(minimum+MulDiv(clamp(x-app.parameter_slider.left,0,width),maximum-minimum,width),app.parameter_tool);
}
static void paint_parameter_slider(HDC dc,int x,BOOL mosaic) {
    int minimum=mosaic?4:1,maximum=mosaic?64:100,value=mosaic?app.mosaic_block:app.pen_width;
    int cy=dip(28),thumb; WCHAR number[32]; RECT rail,active,knob;
    text(dc,mosaic?L"色块":L"线宽",rect(x,10,36,36),app.font_small,MUTED,DT_LEFT);
    app.parameter_slider=rect(x+44,10,112,36);
    rail=app.parameter_slider; rail.top=cy-dip(2); rail.bottom=cy+dip(2);
    thumb=rail.left+MulDiv(value-minimum,rail.right-rail.left,maximum-minimum);
    round_box(dc,rail,theme.rail,theme.rail,4);
    active=rail; active.right=thumb;
    if(active.right>active.left) round_box(dc,active,ACCENT,ACCENT,4);
    knob.left=thumb-dip(8); knob.right=thumb+dip(8); knob.top=cy-dip(8); knob.bottom=cy+dip(8);
    round_box(dc,knob,theme.thumb,app.parameter_focused || app.hover==ID_WIDTH?ACCENT:theme.thumb_border,16);
    InflateRect(&knob,-dip(3),-dip(3)); round_box(dc,knob,ACCENT,ACCENT,8);
    _snwprintf(number,COUNT(number),L"%d px",value);
    text(dc,number,rect(x+168,10,48,36),app.font_small,INK,DT_LEFT);
}
static void paint_toolbar(HDC dc) {
    int t=app.tool,x=388; BOOL marking=t>=TOOL_PEN && t<=TOOL_ELLIPSE;
    static LPCWSTR marks[]={L"",L"画笔",L"直线",L"矩形",L"椭圆"};
    RECT top={0,0,app.width,dip(HEADER_HEIGHT)};
    RECT empty={0};
    fill(dc,top,BAR);
    SetRectEmpty(&app.parameter_slider);
    /* Clear bounds for context controls that may have disappeared. */
    if(!marking) { update_tooltip_bounds(ID_COLOR,empty); update_tooltip_bounds(ID_MENU_TOOLS,empty); }
    if(!app.crop_ready) update_tooltip_bounds(ID_APPLY_CROP,empty);
    dropdown_button(dc,ID_MENU_FILE,L"文件",12,72);
    toolbar_separator(dc,96);
    icon_button(dc,ID_CROP,108,t==TOOL_CROP);
    icon_button(dc,ID_ROTATE,148,FALSE);
    icon_button(dc,ID_ANNOTATE,188,marking);
    icon_button(dc,ID_MOSAIC,228,t==TOOL_MOSAIC);
    toolbar_separator(dc,276);
    icon_button(dc,ID_UNDO,288,FALSE);
    icon_button(dc,ID_REDO,328,FALSE);
    if(marking) {
        toolbar_separator(dc,376);
        dropdown_button(dc,ID_MENU_TOOLS,marks[t],x,72); x+=80;
        button(dc,ID_COLOR,L"",x,10,36,FALSE,FALSE);
        {
            COLORREF color=RGB((app.color>>16)&255,(app.color>>8)&255,app.color&255);
            round_box(dc,rect(x+9,19,18,18),color,theme.thumb_border,18);
        }
        x+=48; paint_parameter_slider(dc,x,FALSE);
    }
    if(t==TOOL_MOSAIC) {
        toolbar_separator(dc,376); paint_parameter_slider(dc,x,TRUE);
    }
    if(app.crop_ready) {
        RECT label=rect(x+30,10,72,36);
        button(dc,ID_APPLY_CROP,L"",x,10,112,TRUE,FALSE);
        glyph(dc,ICON_CHECK,rect(x+10,10,20,36),app.icons_small,theme.accent_text);
        text(dc,L"确认剪裁",label,app.font,theme.accent_text,DT_CENTER);
    }
    top.top=dip(HEADER_HEIGHT)-1; fill(dc,top,BORDER);
}
static void paint_navigation(HDC dc) {
    RECT area=canvas_rect(); int i,cy=(area.top+area.bottom)/2;
    if(!app.image.pixels) return;
    for(i=0;i<2;i++) {
        int id=i?ID_NEXT:ID_PREV;
        Button *b=&app.buttons[app.button_count++];
        COLORREF bg=app.hover==id && enabled_command(id)?HOVER:theme.card;
        b->rect.left=i?app.width-dip(60):dip(16); b->rect.right=b->rect.left+dip(44);
        b->rect.top=cy-dip(24); b->rect.bottom=cy+dip(24);
        b->id=id; b->enabled=enabled_command(id);
        b->text=L""; b->primary=b->selected=FALSE;
        round_box(dc,b->rect,bg,BORDER,6);
        glyph(dc,i?ICON_RIGHT:ICON_LEFT,b->rect,app.icons,button_foreground(id,FALSE,FALSE));
        update_tooltip_bounds(id,b->rect);
    }
}
static void draw_shape_preview(HDC dc,double ox,double oy,double z) {
    void *g=NULL,*pen=NULL; float x1=(float)(ox+app.start.x*z),y1=(float)(oy+app.start.y*z);
    float x2=(float)(ox+app.current.x*z),y2=(float)(oy+app.current.y*z);
    if(!GdipCreateFromHDC(dc,&g)) {
        GdipSetSmoothingMode(g,4); GdipCreatePen1(app.color,(float)max_i(1,(int)(app.pen_width*z)),2,&pen);
        if(pen) {
            if(app.tool==TOOL_RECT) GdipDrawRectangle(g,pen,x1<x2?x1:x2,y1<y2?y1:y2,(float)fabs(x2-x1),(float)fabs(y2-y1));
            else if(app.tool==TOOL_ELLIPSE) GdipDrawEllipse(g,pen,x1<x2?x1:x2,y1<y2?y1:y2,(float)fabs(x2-x1),(float)fabs(y2-y1));
            else GdipDrawLine(g,pen,x1,y1,x2,y2);
            GdipDeletePen(pen);
        }
        GdipDeleteGraphics(g);
    }
}
static RECT selection_rect(void) {
    RECT r={min_i(app.start.x,app.current.x),min_i(app.start.y,app.current.y),max_i(app.start.x,app.current.x),max_i(app.start.y,app.current.y)}; return r;
}
static void paint_canvas(HDC dc) {
    RECT area=canvas_rect(); int saved; double ox,oy,z=current_zoom();
    app.button_count=0;
    fill(dc,area,CANVAS); saved=SaveDC(dc); IntersectClipRect(dc,area.left,area.top,area.right,area.bottom);
    if(!app.image.pixels) {
        int cx=app.width/2,cy=(area.top+area.bottom)/2;
        Button *open=&app.buttons[app.button_count++]; RECT r;
        open->rect.left=cx-dip(230); open->rect.right=cx+dip(230);
        open->rect.top=cy-dip(144); open->rect.bottom=cy+dip(144);
        open->id=ID_OPEN; open->enabled=TRUE;
        round_box(dc,open->rect,app.hover==ID_OPEN?theme.card_hover:theme.card,theme.card_border,12);
        r=open->rect; r.top=cy-dip(105); r.bottom=cy-dip(49);
        glyph(dc,ICON_OPEN,r,app.icons_hero,theme.high_contrast && app.hover==ID_OPEN?theme.accent_text:ACCENT);
        r.top=cy-dip(28); r.bottom=cy+dip(12);
        text(dc,L"打开图片",r,app.hero,theme.high_contrast && app.hover==ID_OPEN?theme.accent_text:INK,DT_CENTER);
        r.top=cy+dip(24); r.bottom=cy+dip(52);
        text(dc,L"拖入图片到这里，或点击选择文件",r,app.font,theme.high_contrast && app.hover==ID_OPEN?theme.accent_text:MUTED,DT_CENTER);
        r.top=cy+dip(76); r.bottom=cy+dip(100);
        text(dc,L"PNG    JPEG    BMP    GIF    TIFF    WebP",r,app.font_small,theme.high_contrast && app.hover==ID_OPEN?theme.accent_text:MUTED,DT_CENTER);
    } else {
        void *bitmap,*g=NULL; RECT bounds,shadow; int x,y,cell=dip(12),left,top,right,bottom;
        IntersectClipRect(dc,dip(76),area.top,app.width-dip(76),area.bottom);
        image_origin(&ox,&oy);
        bounds.left=(int)ox; bounds.top=(int)oy; bounds.right=(int)(ox+app.image.width*z+0.5); bounds.bottom=(int)(oy+app.image.height*z+0.5);
        shadow=bounds; OffsetRect(&shadow,dip(3),dip(4)); fill(dc,shadow,theme.shadow);
        /* Visible checkerboard tiles keep alpha display bounded at any zoom. */
        left=max_i(bounds.left,area.left); top=max_i(bounds.top,area.top);
        right=min_i(bounds.right,area.right); bottom=min_i(bounds.bottom,area.bottom);
        if(right>left && bottom>top) {
            HBRUSH checker=CreateSolidBrush(theme.checker);
            RECT visible={left,top,right,bottom}; fill(dc,visible,theme.checker_alt);
            for(y=top;y<bottom;y+=cell) for(x=left;x<right;x+=cell) if(((x-left)/cell+(y-top)/cell)%2) {
                RECT tile={x,y,min_i(x+cell,right),min_i(y+cell,bottom)}; FillRect(dc,&tile,checker);
            }
            DeleteObject(checker);
            bitmap=image_bitmap(&app.image);
            if(bitmap && !GdipCreateFromHDC(dc,&g)) {
                GdipSetInterpolationMode(g,z>=3?5:7); GdipSetPixelOffsetMode(g,4);
                GdipDrawImageRectI(g,bitmap,bounds.left,bounds.top,max_i(1,bounds.right-bounds.left),max_i(1,bounds.bottom-bounds.top)); GdipDeleteGraphics(g);
            }
            if(bitmap) GdipDisposeImage(bitmap);
        }
        if(app.dragging && app.tool>=TOOL_LINE && app.tool<=TOOL_ELLIPSE) draw_shape_preview(dc,ox,oy,z);
        if(app.tool==TOOL_CROP && (app.dragging || app.crop_ready)) {
            RECT c=app.dragging?selection_rect():app.crop,screen; WCHAR label[100]; HPEN pen; HGDIOBJ old,brush;
            screen.left=(LONG)(ox+c.left*z); screen.top=(LONG)(oy+c.top*z);
            screen.right=(LONG)(ox+c.right*z); screen.bottom=(LONG)(oy+c.bottom*z);
            pen=CreatePen(PS_SOLID,dip(2),ACCENT); old=SelectObject(dc,pen); brush=SelectObject(dc,GetStockObject(HOLLOW_BRUSH));
            Rectangle(dc,screen.left,screen.top,screen.right,screen.bottom); SelectObject(dc,brush); SelectObject(dc,old); DeleteObject(pen);
            _snwprintf(label,COUNT(label),L"%ld × %ld  ·  Enter 确认",c.right-c.left,c.bottom-c.top);
            {
                RECT bubble={screen.left,max_i(area.top+dip(4),screen.top-dip(32)),screen.left+dip(235),max_i(area.top+dip(4),screen.top-dip(32))+dip(27)};
                round_box(dc,bubble,ACCENT,ACCENT,5); text(dc,label,bubble,app.font_small,theme.accent_text,DT_CENTER);
            }
        }
        {
            RECT r={dip(18),area.bottom-dip(35),app.width-dip(18),area.bottom-dip(10)};
            static LPCWSTR hints[]={L"拖动图片平移 · 滚轮或右下角控件缩放",L"画笔 · 拖动绘制，在工具栏选择形状、颜色并拖动滑块调整线宽",L"直线 · 拖动确定起点和终点",L"矩形 · 拖动绘制边框",L"椭圆 · 拖动绘制边框",L"马赛克 · 按住拖动涂抹，拖动工具栏滑块调整色块大小",L"剪裁 · 拖出选区，Enter / 双击确认，Esc 取消"};
            text(dc,app.status[0]?app.status:hints[app.tool],r,app.font_small,MUTED,DT_CENTER);
        }
    }
    RestoreDC(dc,saved);
    paint_navigation(dc);
}
static void paint_footer(HDC dc) {
    RECT bar={0,app.height-dip(FOOTER_HEIGHT),app.width,app.height},r=bar,control;
    WCHAR info[1024],number[64]; int x=app.width-dip(352),top=bar.top+dip(6);
    fill(dc,bar,BAR); r.bottom=r.top+1; fill(dc,r,BORDER); r=bar;
    if(app.image.pixels) {
        LPCWSTR formats[]={L"PNG",L"JPEG",L"BMP",L"GIF",L"TIFF",L"WebP"}; int f=format_from_path(app.path);
        _snwprintf(info,COUNT(info),L"%ls    ·    %d × %d px    ·    %ls    ·    %.1f KB    ·    %.0f DPI%ls",filename(app.path),app.image.width,app.image.height,f>=0?formats[f]:L"图片",app.file_size/1024.0,app.dpi,app.dirty?L"    ·    未保存":L"");
    } else copy_text(info,COUNT(info),L"点击选择图片，或直接拖入图片");
    info[COUNT(info)-1]=0; r.left=dip(20); r.right=x-dip(16);
    text(dc,info,r,app.font_small,MUTED,DT_LEFT);
    if(app.image.pixels) _snwprintf(number,COUNT(number),L"%d / %d",app.file_index>=0?app.file_index+1:1,max_i(1,app.file_count));
    else copy_text(number,COUNT(number),L"— / —");
    r.left=x; r.right=x+dip(64); text(dc,number,r,app.font_small,MUTED,DT_CENTER);
    control.left=x+dip(76); control.right=control.left+1; control.top=top+dip(6); control.bottom=top+dip(26); fill(dc,control,BORDER);
    control.left=x+dip(88); control.right=control.left+dip(32); control.top=top; control.bottom=top+dip(32);
    icon_button_at(dc,ID_ZOOMOUT,control,FALSE,TRUE);
    _snwprintf(number,COUNT(number),L"%.0f%%",app.image.pixels?current_zoom()*100:100);
    r.left=x+dip(124); r.right=x+dip(184); text(dc,number,r,app.font_small,app.image.pixels?INK:DISABLED,DT_CENTER);
    control.left=x+dip(188); control.right=control.left+dip(32); icon_button_at(dc,ID_ZOOMIN,control,FALSE,TRUE);
    r.left=x+dip(232); r.right=r.left+1; r.top=top+dip(6); r.bottom=top+dip(26); fill(dc,r,BORDER);
    control.left=x+dip(244); control.right=control.left+dip(32); icon_button_at(dc,ID_FIT,control,app.fit,TRUE);
    control.left=x+dip(284); control.right=control.left+dip(48);
    button_at(dc,ID_ACTUAL,L"1:1",control,FALSE,!app.fit && app.zoom==1);
}
static void paint(HWND window) {
    PAINTSTRUCT ps; HDC target=BeginPaint(window,&ps),dc=CreateCompatibleDC(target); HBITMAP buffer=CreateCompatibleBitmap(target,max_i(1,app.width),max_i(1,app.height));
    HGDIOBJ old;
    if(!dc || !buffer) {
        if(buffer) DeleteObject(buffer);
        if(dc) DeleteDC(dc);
        paint_canvas(target); paint_toolbar(target); paint_footer(target); EndPaint(window,&ps); return;
    }
    old=SelectObject(dc,buffer);
    paint_canvas(dc); paint_toolbar(dc); paint_footer(dc);
    BitBlt(target,0,0,app.width,app.height,dc,0,0,SRCCOPY);
    SelectObject(dc,old); DeleteObject(buffer); DeleteDC(dc); EndPaint(window,&ps);
}
static void choose_color(void) {
    static COLORREF custom[16]; CHOOSECOLORW dialog={0};
    dialog.lStructSize=sizeof(dialog); dialog.hwndOwner=app.window; dialog.lpCustColors=custom;
    dialog.rgbResult=RGB((app.color>>16)&255,(app.color>>8)&255,app.color&255);
    dialog.Flags=CC_FULLOPEN|CC_RGBINIT|CC_ENABLEHOOK;
    dialog.lpfnHook=color_dialog_hook;
    if(ChooseColorW(&dialog)) {
        DWORD c=dialog.rgbResult;
        app.color=0xff000000|((c&255)<<16)|(c&0xff00)|((c>>16)&255); redraw();
    }
}
static void apply_crop(void) {
    Image next={0};
    if(!app.crop_ready) return;
    if(image_crop(&app.image,&next,app.crop)) { if(commit_image(&next)) notice(L"剪裁完成 · Ctrl+Z 撤销"); }
    else error(L"剪裁失败，请检查选区和可用内存。");
}
static void select_tool(int tool) {
    if(tool>=TOOL_PEN && tool<=TOOL_ELLIPSE) app.mark_tool=tool;
    app.tool=tool; app.parameter_focused=FALSE; SetRectEmpty(&app.parameter_slider);
    app.crop_ready=FALSE; app.status[0]=0; redraw();
}
static void command(int id) {
    Image next={0}; RECT area=canvas_rect();
    if(app.dragging || app.panning || app.adjusting_parameter) return;
    if(!enabled_command(id)) return;
    if(app.parameter_focused && id!=ID_WIDTH) { app.parameter_focused=FALSE; redraw(); }
    switch(id) {
    case ID_MENU_FILE: case ID_MENU_IMAGE: case ID_MENU_TOOLS: show_menu(id); break;
    case ID_OPEN: open_dialog(); break;
    case ID_SAVE: save_document(0); break;
    case ID_EXPORT: save_document(1); break;
    case ID_COMPRESS: save_document(2); break;
    case ID_PREV: case ID_NEXT: {
        int index=app.file_index+(id==ID_PREV?-1:1);
        /* Saving a dirty document may rebuild the folder list. */
        WCHAR *path=allocate(PATH_CAP*sizeof(WCHAR));
        if(path) { copy_text(path,PATH_CAP,app.files[index]); if(load_path(path,TRUE)) notice(L"已切换图片 · ← / → 浏览同文件夹"); release(path); }
        break;
    }
    case ID_ZOOMIN: case ID_ZOOMOUT: set_zoom(current_zoom()*(id==ID_ZOOMIN?1.25:0.8),app.width/2,(area.top+area.bottom)/2); break;
    case ID_FIT: app.fit=TRUE; app.pan_x=app.pan_y=0; redraw(); break;
    case ID_ACTUAL: app.fit=FALSE; app.zoom=1; app.pan_x=app.pan_y=0; redraw(); break;
    case ID_ROTATE: case ID_ROTATE_LEFT:
        if(image_rotate(&app.image,&next,id==ID_ROTATE)) commit_image(&next); else error(L"旋转失败，可用内存不足。"); break;
    case ID_RESIZE: {
        ResizeOptions o={app.image.width,app.image.height,FALSE};
        if(DialogBoxParamW(app.instance,MAKEINTRESOURCEW(IDD_RESIZE),app.window,resize_proc,(LPARAM)&o)==1 && (o.width!=app.image.width || o.height!=app.image.height)) {
            SetCursor(LoadCursorW(NULL,IDC_WAIT));
            if(image_resize(&app.image,&next,o.width,o.height)) commit_image(&next); else error(L"调整分辨率失败，可用内存不足。");
            SetCursor(LoadCursorW(NULL,IDC_ARROW));
        }
        break;
    }
    case ID_CROP: select_tool(TOOL_CROP); break;
    case ID_APPLY_CROP: apply_crop(); break;
    case ID_PAN: select_tool(TOOL_PAN); break;
    case ID_PEN: select_tool(TOOL_PEN); break;
    case ID_LINE: select_tool(TOOL_LINE); break;
    case ID_RECT: select_tool(TOOL_RECT); break;
    case ID_ELLIPSE: select_tool(TOOL_ELLIPSE); break;
    case ID_ANNOTATE:
        select_tool(app.tool>=TOOL_PEN && app.tool<=TOOL_ELLIPSE?TOOL_PAN:app.mark_tool); break;
    case ID_MOSAIC: select_tool(app.tool==TOOL_MOSAIC?TOOL_PAN:TOOL_MOSAIC); break;
    case ID_COLOR: choose_color(); break;
    case ID_WIDTH:
        if(!IsRectEmpty(&app.parameter_slider)) { app.parameter_focused=TRUE; SetFocus(app.window); redraw(); }
        break;
    case ID_UNDO: case ID_REDO:
        if(history_transfer(id==ID_UNDO?&app.undo:&app.redo,id==ID_UNDO?&app.redo:&app.undo,&app.image,&app.dirty)) { app.crop_ready=FALSE; update_title(); redraw(); } break;
    case ID_EXIT: PostMessageW(app.window,WM_CLOSE,0,0); break;
    case ID_HELP:
        theme_message_box(app.window,L"WinImageViewer · 纯 C Windows 图片查看器\n\nCtrl+O   打开图片\nCtrl+S   另存为\nCtrl+Shift+S   导出 / 格式转换\nCtrl+Z / Ctrl+Y   撤销 / 重做\n← / →   上一张 / 下一张\n+ / − 或滚轮   缩放\n0   适应窗口       1   实际像素\nR / Shift+R   向右 / 向左旋转 90°\nEsc   取消选区 / 返回移动工具\nEnter / 双击   确认剪裁\n空格 + 拖动 / 鼠标中键   平移\n[ / ]   减小 / 增大线宽或马赛克色块\n\n支持 PNG、JPEG、BMP、GIF、TIFF、WebP。\nWebP 使用系统解码器，需安装 Microsoft「WebP 图像扩展」。\nWebP 默认另存为 PNG，也可转换为其他现有格式，暂不导出 WebP。\nGIF / 多页 TIFF / 动画 WebP 仅编辑首帧。导出不保留动画和原始元数据。\nJPEG / BMP 自动以白色铺底。撤销最多 12 步，并受内存预算限制。",L"使用帮助",MB_OK|MB_ICONINFORMATION); break;
    }
}
static void add_menu(HMENU parent,LPCWSTR name,const int *ids,const WCHAR *const *labels,int count) {
    HMENU menu=CreatePopupMenu(); int i;
    for(i=0;i<count;i++) {
        MENUITEMINFOW item={0};
        AppendMenuW(menu,ids[i]?MF_STRING:MF_SEPARATOR,(UINT_PTR)ids[i],labels[i]);
        item.cbSize=sizeof(item); item.fMask=MIIM_FTYPE|MIIM_DATA;
        item.fType=MFT_OWNERDRAW|(ids[i]?0:MFT_SEPARATOR); item.dwItemData=(ULONG_PTR)labels[i];
        SetMenuItemInfoW(menu,(UINT)i,TRUE,&item);
    }
    AppendMenuW(parent,MF_POPUP,(UINT_PTR)menu,name);
}
static HMENU create_menu(void) {
    HMENU menu=CreateMenu();
    const int file[]={ID_OPEN,0,ID_SAVE,ID_EXPORT,ID_COMPRESS,0,ID_RESIZE,ID_ROTATE_LEFT,0,ID_HELP,ID_EXIT};
    const WCHAR *file_labels[]={L"打开图片(&O)…\tCtrl+O",L"",L"另存为(&S)…\tCtrl+S",L"格式转换(&E)…\tCtrl+Shift+S",L"压缩图片(&C)…",L"",L"调整分辨率…",L"向左旋转 90°\tShift+R",L"",L"使用帮助\tF1",L"退出(&X)"};
    const int image[]={ID_ROTATE,ID_ROTATE_LEFT,ID_RESIZE,ID_CROP,ID_APPLY_CROP,0,ID_UNDO,ID_REDO};
    const WCHAR *image_labels[]={L"顺时针旋转 90°\tR",L"逆时针旋转 90°\tShift+R",L"调整分辨率…",L"选择剪裁区域",L"确认剪裁\tEnter",L"",L"撤销\tCtrl+Z",L"重做\tCtrl+Y"};
    const int tools[]={ID_PEN,ID_LINE,ID_RECT,ID_ELLIPSE};
    const WCHAR *tool_labels[]={L"画笔",L"直线",L"矩形",L"椭圆"};
    const int help[]={ID_HELP}; const WCHAR *help_labels[]={L"使用帮助与快捷键"};
    add_menu(menu,L"文件(&F)",file,file_labels,(int)COUNT(file));
    add_menu(menu,L"图像(&I)",image,image_labels,(int)COUNT(image));
    add_menu(menu,L"标注(&A)",tools,tool_labels,(int)COUNT(tools));
    add_menu(menu,L"帮助(&H)",help,help_labels,(int)COUNT(help)); return menu;
}
static void update_menus(void) {
    int i,j;
    for(j=0;j<GetMenuItemCount(app.menu);j++)
        for(i=ID_OPEN;i<=ID_HELP;i++) EnableMenuItem(GetSubMenu(app.menu,j),(UINT)i,MF_BYCOMMAND|(enabled_command(i)?MF_ENABLED:MF_GRAYED));
    CheckMenuItem(app.menu,ID_PAN,MF_BYCOMMAND|(app.tool==TOOL_PAN?MF_CHECKED:MF_UNCHECKED));
    CheckMenuItem(app.menu,ID_CROP,MF_BYCOMMAND|(app.tool==TOOL_CROP?MF_CHECKED:MF_UNCHECKED));
    CheckMenuItem(app.menu,ID_FIT,MF_BYCOMMAND|(app.fit?MF_CHECKED:MF_UNCHECKED));
    CheckMenuItem(app.menu,ID_ACTUAL,MF_BYCOMMAND|(!app.fit && app.zoom==1?MF_CHECKED:MF_UNCHECKED));
    for(i=ID_PEN;i<=ID_MOSAIC;i++) CheckMenuItem(app.menu,(UINT)i,MF_BYCOMMAND|(app.tool==i-ID_PEN+1?MF_CHECKED:MF_UNCHECKED));
}
static void show_menu(int id) {
    POINT p={dip(12),dip(48)}; RECT anchor={0}; int i,selected;
    for(i=0;i<app.button_count;i++) if(app.buttons[i].id==id) { anchor=app.buttons[i].rect; p.x=anchor.left; p.y=anchor.bottom+dip(4); break; }
    update_menus(); ClientToScreen(app.window,&p);
    selected=TrackPopupMenuEx(GetSubMenu(app.menu,id==ID_MENU_FILE?0:id==ID_MENU_IMAGE?1:2),TPM_LEFTALIGN|TPM_TOPALIGN|TPM_RETURNCMD,p.x,p.y,app.window,NULL);
    app.hover=0; redraw();
    if(selected) command(selected);
}
static void draw_stroke(POINT p) {
    if(app.tool==TOOL_MOSAIC) {
        int dx=p.x-app.last.x,dy=p.y-app.last.y,steps=max_i(abs(dx),abs(dy)),i;
        int step=max_i(1,app.mosaic_block/2); const Image *src=&app.undo.entries[app.undo.count-1].image;
        for(i=0;i<=steps;i+=step) image_mosaic(&app.image,src,app.last.x+(steps?dx*i/steps:0),app.last.y+(steps?dy*i/steps:0),app.mosaic_block);
        image_mosaic(&app.image,src,p.x,p.y,app.mosaic_block);
    } else image_mark(&app.image,TOOL_PEN,app.last.x+0.5f,app.last.y+0.5f,p.x+0.5f,p.y+0.5f,app.color,(float)app.pen_width);
    app.last=p; app.stroke_changed=TRUE; edited();
}
static void cancel_drag(void) {
    if(app.adjusting_parameter) {
        set_parameter(app.parameter_original,app.parameter_tool);
        app.adjusting_parameter=FALSE;
    }
    if(app.dragging && (app.tool==TOOL_PEN || app.tool==TOOL_MOSAIC) && app.undo.count) {
        Snapshot *s=&app.undo.entries[--app.undo.count];
        app.undo.bytes-=(SIZE_T)s->image.width*s->image.height*4;
        image_free(&app.image); app.image=s->image; app.dirty=s->dirty; memset(s,0,sizeof(*s)); update_title();
    }
    app.dragging=app.panning=FALSE; app.crop_ready=FALSE;
    if(GetCapture()==app.window) ReleaseCapture();
    redraw();
}
static void pointer_down(int x,int y,BOOL middle) {
    int i;
    if(app.dragging || app.panning || app.adjusting_parameter) return;
    SetFocus(app.window);
    if(!middle && on_parameter_slider(x,y)) {
        app.parameter_focused=TRUE; app.parameter_tool=app.tool;
        app.parameter_original=app.tool==TOOL_MOSAIC?app.mosaic_block:app.pen_width;
        app.adjusting_parameter=TRUE; SetCapture(app.window); drag_parameter(x); return;
    }
    if(app.parameter_focused) { app.parameter_focused=FALSE; redraw(); }
    if(!middle) for(i=0;i<app.button_count;i++) if(inside(app.buttons[i].rect,x,y)) { command(app.buttons[i].id); return; }
    if(!app.image.pixels || !inside(canvas_rect(),x,y)) return;
    if(middle || app.tool==TOOL_PAN || (GetKeyState(VK_SPACE)&0x8000)) {
        app.panning=TRUE; app.last.x=x; app.last.y=y; SetCapture(app.window); return;
    }
    if(!on_image(x,y)) return;
    if(app.tool==TOOL_CROP && app.crop_ready) {
        POINT p=image_point(x,y,TRUE);
        if(inside(app.crop,p.x,p.y)) return;
    }
    app.crop_ready=FALSE; app.start=app.last=app.current=image_point(x,y,app.tool==TOOL_CROP);
    if((app.tool==TOOL_PEN || app.tool==TOOL_MOSAIC) && !begin_edit()) return;
    app.dragging=TRUE; app.stroke_changed=FALSE; SetCapture(app.window);
    if(app.tool==TOOL_PEN || app.tool==TOOL_MOSAIC) draw_stroke(app.current);
    redraw();
}
static void pointer_move(int x,int y) {
    int i,hover=0;
    TRACKMOUSEEVENT tracking={sizeof(tracking),TME_LEAVE,app.window,0};
    TrackMouseEvent(&tracking);
    if(app.adjusting_parameter) { drag_parameter(x); return; }
    for(i=0;i<app.button_count;i++) if(app.buttons[i].enabled && inside(app.buttons[i].rect,x,y)) hover=app.buttons[i].id;
    if(on_parameter_slider(x,y)) hover=ID_WIDTH;
    if(app.hover!=hover) { app.hover=hover; redraw(); }
    if(app.panning) {
        app.pan_x+=x-app.last.x; app.pan_y+=y-app.last.y; app.last.x=x; app.last.y=y; redraw();
    } else if(app.dragging) {
        app.current=image_point(x,y,app.tool==TOOL_CROP);
        if(app.tool==TOOL_PEN || app.tool==TOOL_MOSAIC) draw_stroke(app.current);
        redraw();
    }
}
static void pointer_up(int x,int y) {
    if(app.adjusting_parameter) {
        drag_parameter(x); app.adjusting_parameter=FALSE;
        if(GetCapture()==app.window) ReleaseCapture();
        redraw(); return;
    }
    if(app.dragging) {
        app.current=image_point(x,y,app.tool==TOOL_CROP);
        if(app.tool==TOOL_CROP) {
            app.crop=selection_rect(); app.crop_ready=app.crop.right>app.crop.left && app.crop.bottom>app.crop.top;
        } else if(app.tool>=TOOL_LINE && app.tool<=TOOL_ELLIPSE) {
            if((app.current.x!=app.start.x || app.current.y!=app.start.y) && begin_edit()) {
                image_mark(&app.image,app.tool,app.start.x+0.5f,app.start.y+0.5f,app.current.x+0.5f,app.current.y+0.5f,app.color,(float)app.pen_width); edited();
            }
        } else draw_stroke(app.current);
    }
    app.dragging=app.panning=FALSE;
    if(GetCapture()==app.window) ReleaseCapture();
    redraw();
}
static void key_down(WPARAM key) {
    BOOL ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0,shift=(GetKeyState(VK_SHIFT)&0x8000)!=0;
    if(key==VK_ESCAPE) {
        BOOL parameter=app.adjusting_parameter || app.parameter_focused;
        cancel_drag(); app.parameter_focused=FALSE;
        if(!parameter) select_tool(TOOL_PAN);
        redraw(); return;
    }
    if(app.dragging || app.panning || app.adjusting_parameter) return;
    if(app.parameter_focused && !ctrl && !IsRectEmpty(&app.parameter_slider) &&
       (key==VK_LEFT || key==VK_DOWN || key==VK_RIGHT || key==VK_UP || key==VK_HOME || key==VK_END || key==VK_TAB)) {
        int value=app.tool==TOOL_MOSAIC?app.mosaic_block:app.pen_width;
        if(key==VK_LEFT || key==VK_DOWN) value--;
        else if(key==VK_RIGHT || key==VK_UP) value++;
        else if(key==VK_HOME) value=app.tool==TOOL_MOSAIC?4:1;
        else if(key==VK_END) value=app.tool==TOOL_MOSAIC?64:100;
        else if(key==VK_TAB) { app.parameter_focused=FALSE; redraw(); return; }
        set_parameter(value,app.tool); return;
    }
    if(ctrl) {
        if(key=='O') command(ID_OPEN);
        else if(key=='S') command(shift?ID_EXPORT:ID_SAVE);
        else if(key=='Z') command(shift?ID_REDO:ID_UNDO);
        else if(key=='Y') command(ID_REDO);
    } else {
        if(key==VK_LEFT || key==VK_PRIOR) command(ID_PREV);
        else if(key==VK_RIGHT || key==VK_NEXT) command(ID_NEXT);
        else if(key==VK_ADD || key==VK_OEM_PLUS) command(ID_ZOOMIN);
        else if(key==VK_SUBTRACT || key==VK_OEM_MINUS) command(ID_ZOOMOUT);
        else if(key=='0' || key==VK_NUMPAD0) command(ID_FIT);
        else if(key=='1' || key==VK_NUMPAD1) command(ID_ACTUAL);
        else if(key=='R') command(shift?ID_ROTATE_LEFT:ID_ROTATE);
        else if(key==VK_RETURN) command(ID_APPLY_CROP);
        else if(key==VK_F1) command(ID_HELP);
        else if(key==VK_F10) command(ID_MENU_FILE);
        else if(key==VK_UP) { app.pan_y+=dip(40); redraw(); }
        else if(key==VK_DOWN) { app.pan_y-=dip(40); redraw(); }
        else if(key==VK_OEM_4 || key==VK_OEM_6) {
            int d=key==VK_OEM_4?-1:1;
            if(app.tool==TOOL_MOSAIC) app.mosaic_block=clamp(app.mosaic_block+d*2,4,64);
            else app.pen_width=clamp(app.pen_width+d,1,100);
            redraw();
        }
    }
}
static LRESULT CALLBACK window_proc(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    switch(message) {
    case WM_CREATE: {
        RECT client;
        app.window=window;
        refresh_theme();
        GetClientRect(window,&client);
        app.width=client.right; app.height=client.bottom;
        DragAcceptFiles(window,TRUE); return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO *m=(MINMAXINFO*)lp; m->ptMinTrackSize.x=dip(980); m->ptMinTrackSize.y=dip(540); return 0;
    }
    case WM_SIZE: app.width=LOWORD(lp); app.height=HIWORD(lp); redraw(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SETTINGCHANGE: case WM_THEMECHANGED: case WM_SYSCOLORCHANGE: refresh_theme(); return 0;
    case WM_MEASUREITEM: if(theme_measure_menu((MEASUREITEMSTRUCT*)lp)) return TRUE; break;
    case WM_DRAWITEM: if(theme_draw_menu((DRAWITEMSTRUCT*)lp)) return TRUE; break;
    case WM_MENUCHAR: return theme_menu_char((HMENU)lp,(WCHAR)LOWORD(wp));
    case WM_TIMER: if(wp==1) { KillTimer(window,1); app.status[0]=0; redraw(); } return 0;
    case WM_PAINT: paint(window); return 0;
    case WM_PRINT:
    case WM_PRINTCLIENT: paint_canvas((HDC)wp); paint_toolbar((HDC)wp); paint_footer((HDC)wp); return 0;
    case WM_COMMAND: command(LOWORD(wp)); return 0;
    case WM_INITMENUPOPUP: update_menus(); return 0;
    case WM_LBUTTONDOWN: pointer_down(GET_X(lp),GET_Y(lp),FALSE); return 0;
    case WM_MBUTTONDOWN: pointer_down(GET_X(lp),GET_Y(lp),TRUE); return 0;
    case WM_MOUSEMOVE: pointer_move(GET_X(lp),GET_Y(lp)); return 0;
    case WM_MOUSELEAVE: app.hover=0; redraw(); return 0;
    case WM_LBUTTONUP: case WM_MBUTTONUP: pointer_up(GET_X(lp),GET_Y(lp)); return 0;
    case WM_LBUTTONDBLCLK: if(app.crop_ready && on_image(GET_X(lp),GET_Y(lp))) apply_crop(); else pointer_down(GET_X(lp),GET_Y(lp),FALSE); return 0;
    case WM_CAPTURECHANGED: if(app.dragging || app.panning || app.adjusting_parameter) cancel_drag(); return 0;
    case WM_CANCELMODE: cancel_drag(); return 0;
    case WM_KILLFOCUS: app.parameter_focused=FALSE; redraw(); return 0;
    case WM_KEYDOWN: key_down(wp); return 0;
    case WM_SYSKEYDOWN:
        if(wp=='F') { command(ID_MENU_FILE); return 0; }
        if(wp=='I') { command(ID_MENU_IMAGE); return 0; }
        if(wp=='A') { command(ID_ANNOTATE); return 0; }
        if(wp=='H') { command(ID_HELP); return 0; }
        break;
    case WM_MOUSEWHEEL: {
        POINT p={GET_X(lp),GET_Y(lp)}; ScreenToClient(window,&p);
        if(!app.dragging && !app.panning && !app.adjusting_parameter && inside(canvas_rect(),p.x,p.y)) set_zoom(current_zoom()*pow(1.2,(short)HIWORD(wp)/120.0),p.x,p.y);
        return 0;
    }
    case WM_SETCURSOR:
        if(LOWORD(lp)==HTCLIENT) {
            POINT p; int i; GetCursorPos(&p); ScreenToClient(window,&p);
            if(app.adjusting_parameter || (!app.dragging && !app.panning && on_parameter_slider(p.x,p.y))) {
                SetCursor(LoadCursorW(NULL,IDC_SIZEWE)); return TRUE;
            }
            if(!app.dragging && !app.panning) {
                for(i=0;i<app.button_count;i++) if(app.buttons[i].enabled && inside(app.buttons[i].rect,p.x,p.y)) {
                    SetCursor(LoadCursorW(NULL,IDC_HAND)); return TRUE;
                }
            }
            if(app.panning) SetCursor(LoadCursorW(NULL,IDC_SIZEALL));
            else if(on_image(p.x,p.y)) SetCursor(LoadCursorW(NULL,app.tool==TOOL_PAN || (GetKeyState(VK_SPACE)&0x8000)?IDC_SIZEALL:IDC_CROSS));
            else SetCursor(LoadCursorW(NULL,IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_DROPFILES: {
        HDROP drop=(HDROP)wp; WCHAR *path=allocate(PATH_CAP*sizeof(WCHAR));
        if(path && !app.dragging && !app.panning && !app.adjusting_parameter && DragQueryFileW(drop,0,path,PATH_CAP)) load_path(path,TRUE);
        release(path); DragFinish(drop); return 0;
    }
    case WM_CLOSE: cancel_drag(); if(confirm_discard()) DestroyWindow(window); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window,message,wp,lp);
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE previous,LPWSTR cmd,int show) {
    GdiplusStartupInput input={1,NULL,FALSE,FALSE}; WNDCLASSEXW wc={0}; MSG msg={0}; HDC screen; int argc=0,result=0; WCHAR **argv;
    RECT work={0,0,1280,860}; int initial_width,initial_height;
    INITCOMMONCONTROLSEX controls={sizeof(controls),ICC_WIN95_CLASSES|ICC_BAR_CLASSES};
    (void)previous; (void)cmd;
    SetProcessDPIAware(); app.instance=instance; app.zoom=1; app.fit=TRUE; app.pen_width=4; app.mosaic_block=12; app.color=0xfff45c73; app.file_index=-1; app.mark_tool=TOOL_PEN;
    if(GdiplusStartup(&app.gdiplus,&input,NULL)) { theme_message_box(NULL,L"GDI+ 初始化失败。",L"WinImageViewer",MB_OK|MB_ICONERROR); return 1; }
    argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(argc>1 && !wcscmp(argv[1],L"--selftest")) { result=run_selftest(argc>2?argv[2]:L"."); LocalFree(argv); GdiplusShutdown(app.gdiplus); return result; }
    screen=GetDC(NULL); app.ui=GetDeviceCaps(screen,LOGPIXELSX)/96.0; ReleaseDC(NULL,screen);
    SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    /* Keep the complete toolbar visible on smaller displays. */
    if(app.ui>(work.right-work.left)/1004.0) app.ui=(work.right-work.left)/1004.0;
    if(app.ui>(work.bottom-work.top)/570.0) app.ui=(work.bottom-work.top)/570.0;
    initial_width=min_i(dip(1280),work.right-work.left-dip(24));
    initial_height=min_i(dip(860),work.bottom-work.top-dip(24));
    app.font=CreateFontW(-dip(13),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
    app.font_small=CreateFontW(-dip(12),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
    app.title=CreateFontW(-dip(20),0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    app.hero=CreateFontW(-dip(26),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
    app.icons=CreateFontW(-dip(20),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe MDL2 Assets");
    app.icons_small=CreateFontW(-dip(18),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe MDL2 Assets");
    app.icons_chevron=CreateFontW(-dip(12),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe MDL2 Assets");
    app.icons_hero=CreateFontW(-dip(36),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe MDL2 Assets");
    wc.cbSize=sizeof(wc); wc.style=CS_DBLCLKS; wc.lpfnWndProc=window_proc; wc.hInstance=instance; wc.hCursor=LoadCursorW(NULL,IDC_ARROW);
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(IDI_APP)); wc.hIconSm=wc.hIcon; wc.lpszClassName=L"WinImageViewerWindow";
    if(!RegisterClassExW(&wc)) { result=1; goto cleanup; }
    InitCommonControlsEx(&controls); app.menu=create_menu();
    app.window=CreateWindowExW(WS_EX_ACCEPTFILES,wc.lpszClassName,L"WinImageViewer · 图片工作台",WS_OVERLAPPEDWINDOW,work.left+dip(12),work.top+dip(12),initial_width,initial_height,NULL,NULL,instance,NULL);
    if(!app.window) { result=1; goto cleanup; }
    create_tooltips();
    refresh_theme();
    ShowWindow(app.window,show); UpdateWindow(app.window);
    if(argc>1 && wcscmp(argv[1],L"--embedded")) load_path(argv[1],TRUE);
    while(GetMessageW(&msg,NULL,0,0)>0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    result=(int)msg.wParam;
cleanup:
    if(argv) LocalFree(argv);
    image_free(&app.image); history_clear(&app.undo); history_clear(&app.redo); free_file_list();
    if(app.menu) DestroyMenu(app.menu);
    theme_cleanup();
    DeleteObject(app.font); DeleteObject(app.font_small); DeleteObject(app.title); DeleteObject(app.hero);
    DeleteObject(app.icons); DeleteObject(app.icons_small); DeleteObject(app.icons_chevron); DeleteObject(app.icons_hero);
    GdiplusShutdown(app.gdiplus); return result;
}
