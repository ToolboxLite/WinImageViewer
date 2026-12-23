#include "theme.h"
#include "icons.h"
#include <dwmapi.h>
#include <uxtheme.h>

Theme theme;
static BOOL draw_control(HWND window,NMCUSTOMDRAW *draw,INT_PTR *result);
static void draw_combo(HWND window,HDC dc);
static LRESULT CALLBACK control_proc(HWND window,UINT message,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data) {
    (void)id; (void)data;
    if(message==WM_PAINT || message==WM_PRINTCLIENT) {
        PAINTSTRUCT paint={0}; NMCUSTOMDRAW draw={0}; INT_PTR result; POINT point; RECT bounds; WCHAR name[32];
        draw.hdc=message==WM_PAINT?BeginPaint(window,&paint):(HDC)wp;
        GetClassNameW(window,name,COUNT(name));
        if(!wcscmp(name,L"ComboBox")) {
            draw_combo(window,draw.hdc);
            if(message==WM_PAINT) EndPaint(window,&paint);
            return 0;
        }
        draw.hdr.hwndFrom=window; draw.dwDrawStage=CDDS_PREPAINT; GetClientRect(window,&draw.rc);
        if(GetFocus()==window) draw.uItemState|=CDIS_FOCUS;
        GetCursorPos(&point); ScreenToClient(window,&point); GetClientRect(window,&bounds);
        if(PtInRect(&bounds,point)) draw.uItemState|=CDIS_HOT;
        if(SendMessageW(window,BM_GETSTATE,0,0)&BST_PUSHED) draw.uItemState|=CDIS_SELECTED;
        draw_control(GetParent(window),&draw,&result);
        if(message==WM_PAINT) EndPaint(window,&paint);
        return 0;
    }
    if(message==WM_MOUSEMOVE) {
        TRACKMOUSEEVENT tracking={sizeof(tracking),TME_LEAVE,window,0}; TrackMouseEvent(&tracking);
    }
    if(message==WM_NCDESTROY) RemoveWindowSubclass(window,control_proc,1);
    {
        LRESULT result=DefSubclassProc(window,message,wp,lp);
        if(message==WM_MOUSEMOVE || message==WM_MOUSELEAVE || message==WM_LBUTTONDOWN || message==WM_LBUTTONUP ||
           message==WM_SETFOCUS || message==WM_KILLFOCUS || message==WM_ENABLE || message==BM_SETCHECK || message==BM_SETSTATE || message==WM_UPDATEUISTATE ||
           message==CB_SETCURSEL || message==CB_SHOWDROPDOWN || message==WM_KEYDOWN)
            InvalidateRect(window,NULL,FALSE);
        return result;
    }
}

static int scaled(HWND window,int value) {
    HDC dc=GetDC(window); int dpi=GetDeviceCaps(dc,LOGPIXELSX); ReleaseDC(window,dc);
    return MulDiv(value,dpi,96);
}
static void fill_color(HDC dc,RECT r,COLORREF color) {
    HBRUSH brush=CreateSolidBrush(color); FillRect(dc,&r,brush); DeleteObject(brush);
}
static void box(HDC dc,RECT r,COLORREF color,COLORREF border,int radius) {
    HBRUSH brush=CreateSolidBrush(color); HPEN pen=CreatePen(PS_SOLID,1,border);
    HGDIOBJ old_brush=SelectObject(dc,brush),old_pen=SelectObject(dc,pen);
    RoundRect(dc,r.left,r.top,r.right,r.bottom,radius,radius);
    SelectObject(dc,old_brush); SelectObject(dc,old_pen); DeleteObject(brush); DeleteObject(pen);
}
static void draw_combo(HWND window,HDC dc) {
    RECT bounds,label,arrow; WCHAR value[256]={0}; BOOL focused=GetFocus()==window,enabled=IsWindowEnabled(window);
    HFONT icons; HGDIOBJ old;
    GetClientRect(window,&bounds); label=arrow=bounds;
    fill_color(dc,bounds,theme.bar);
    box(dc,bounds,theme.card,focused?theme.accent:theme.border,scaled(window,5));
    label.left+=scaled(window,9); label.right-=scaled(window,30);
    GetWindowTextW(window,value,COUNT(value));
    old=SelectObject(dc,(HFONT)SendMessageW(window,WM_GETFONT,0,0));
    SetBkMode(dc,TRANSPARENT); SetTextColor(dc,enabled?theme.ink:theme.disabled);
    DrawTextW(dc,value,-1,&label,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    arrow.left=arrow.right-scaled(window,28); arrow.right-=scaled(window,6);
    icons=CreateFontW(-scaled(window,12),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe MDL2 Assets");
    SelectObject(dc,icons); DrawTextW(dc,ICON_DOWN,-1,&arrow,DT_SINGLELINE|DT_VCENTER|DT_CENTER|DT_NOPREFIX);
    SelectObject(dc,old); DeleteObject(icons);
    if(focused) { InflateRect(&label,-1,-scaled(window,4)); DrawFocusRect(dc,&label); }
}
void theme_cleanup(void) {
    if(theme.background_brush) DeleteObject(theme.background_brush);
    if(theme.input_brush) DeleteObject(theme.input_brush);
    theme.background_brush=theme.input_brush=NULL;
}
void theme_refresh(void) {
    DWORD light=1,size=sizeof(light); HIGHCONTRASTW contrast={0};
    theme_cleanup();
    contrast.cbSize=sizeof(contrast);
    SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(contrast),&contrast,0);
    theme.high_contrast=(contrast.dwFlags&HCF_HIGHCONTRASTON)!=0;
    RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme",RRF_RT_REG_DWORD,NULL,&light,&size);
    theme.dark=!light && !theme.high_contrast;
    if(theme.dark) {
        theme.ink=RGB(242,242,242); theme.muted=RGB(174,174,174);
        theme.accent=RGB(96,181,245); theme.accent_text=RGB(16,32,44);
        theme.canvas=RGB(24,24,24); theme.bar=RGB(36,36,36); theme.border=RGB(58,58,58);
        theme.hover=RGB(53,53,53); theme.selected=RGB(37,61,80); theme.selected_border=RGB(57,91,117);
        theme.disabled=RGB(112,112,112); theme.card=RGB(32,32,32); theme.card_hover=RGB(40,40,40);
        theme.card_border=RGB(64,64,64); theme.shadow=RGB(12,12,12);
        theme.checker=RGB(64,64,64); theme.checker_alt=RGB(47,47,47);
        theme.rail=RGB(85,85,85); theme.thumb=RGB(55,55,55); theme.thumb_border=RGB(139,139,139);
    } else {
        theme.ink=RGB(50,50,50); theme.muted=RGB(106,106,106);
        theme.accent=RGB(0,103,192); theme.accent_text=RGB(255,255,255);
        theme.canvas=RGB(240,240,240); theme.bar=RGB(250,250,250); theme.border=RGB(222,222,222);
        theme.hover=RGB(236,236,236); theme.selected=RGB(229,241,251); theme.selected_border=RGB(202,224,242);
        theme.disabled=RGB(166,166,166); theme.card=RGB(250,250,250); theme.card_hover=RGB(255,255,255);
        theme.card_border=RGB(212,212,212); theme.shadow=RGB(210,210,210);
        theme.checker=RGB(222,225,231); theme.checker_alt=RGB(242,243,246);
        theme.rail=RGB(206,206,206); theme.thumb=RGB(255,255,255); theme.thumb_border=RGB(170,170,170);
    }
    if(theme.high_contrast) {
        theme.ink=GetSysColor(COLOR_WINDOWTEXT); theme.muted=theme.ink;
        theme.accent=GetSysColor(COLOR_HIGHLIGHT); theme.accent_text=GetSysColor(COLOR_HIGHLIGHTTEXT);
        theme.canvas=theme.bar=theme.card=theme.checker=theme.thumb=GetSysColor(COLOR_WINDOW);
        theme.hover=theme.selected=theme.card_hover=theme.accent;
        theme.border=theme.card_border=theme.selected_border=theme.thumb_border=theme.ink;
        theme.disabled=GetSysColor(COLOR_GRAYTEXT); theme.shadow=theme.canvas;
        theme.checker_alt=theme.canvas; theme.rail=theme.ink;
    }
    theme.background_brush=CreateSolidBrush(theme.bar);
    theme.input_brush=CreateSolidBrush(theme.card);
}
void theme_window(HWND window) {
    BOOL dark=theme.dark;
    /* Attribute 20 is supported on recent Windows 10 and Windows 11. */
    if(FAILED(DwmSetWindowAttribute(window,20,&dark,sizeof(dark))))
        DwmSetWindowAttribute(window,19,&dark,sizeof(dark));
}
static BOOL CALLBACK theme_child(HWND window,LPARAM unused) {
    WCHAR name[32]; (void)unused; GetClassNameW(window,name,COUNT(name));
    /* Classic edit/combo drawing honors the WM_CTLCOLOR palette. */
    SetWindowTheme(window,theme.dark?L"":NULL,theme.dark?L"":NULL);
    if(!wcscmp(name,L"Button") || !wcscmp(name,L"ComboBox")) SetWindowSubclass(window,control_proc,1,0);
    if(!wcscmp(name,L"ComboBox")) {
        COMBOBOXINFO info={0}; info.cbSize=sizeof(info);
        if(GetComboBoxInfo(window,&info)) SetWindowTheme(info.hwndList,theme.dark?L"":NULL,theme.dark?L"":NULL);
    }
    InvalidateRect(window,NULL,TRUE); return TRUE;
}
static void dialog_theme(HWND window) {
    theme_window(window); EnumChildWindows(window,theme_child,0);
    RedrawWindow(window,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_FRAME);
}
void theme_dialog_init(HWND window) {
    dialog_theme(window);
    theme_center_window(window);
}
void theme_center_window(HWND window) {
    RECT r,parent,work; HWND owner=GetWindow(window,GW_OWNER); MONITORINFO monitor={0}; int x,y,w,h;
    GetWindowRect(window,&r); w=r.right-r.left; h=r.bottom-r.top;
    if(!owner || !GetWindowRect(owner,&parent)) SystemParametersInfoW(SPI_GETWORKAREA,0,&parent,0);
    monitor.cbSize=sizeof(monitor);
    if(GetMonitorInfoW(MonitorFromWindow(owner?owner:window,MONITOR_DEFAULTTONEAREST),&monitor)) work=monitor.rcWork;
    else SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    x=parent.left+(parent.right-parent.left-w)/2; y=parent.top+(parent.bottom-parent.top-h)/2;
    if(x+w>work.right) x=work.right-w;
    if(y+h>work.bottom) y=work.bottom-h;
    if(x<work.left) x=work.left;
    if(y<work.top) y=work.top;
    SetWindowPos(window,NULL,x,y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
}
static LRESULT CALLBACK center_message_box(int code,WPARAM wp,LPARAM lp) {
    if(code==HCBT_ACTIVATE) theme_center_window((HWND)wp);
    return CallNextHookEx(NULL,code,wp,lp);
}
int theme_message_box(HWND owner,LPCWSTR text,LPCWSTR caption,UINT type) {
    HHOOK hook=SetWindowsHookExW(WH_CBT,center_message_box,NULL,GetCurrentThreadId());
    int result=MessageBoxW(owner,text,caption,type);
    if(hook) UnhookWindowsHookEx(hook);
    return result;
}
static BOOL draw_control(HWND window,NMCUSTOMDRAW *draw,INT_PTR *result) {
    WCHAR name[32],label[256]; RECT r=draw->rc; HWND control=draw->hdr.hwndFrom;
    HDC dc=draw->hdc; BOOL enabled=IsWindowEnabled(control); COLORREF ink=enabled?theme.ink:theme.disabled;
    GetClassNameW(control,name,COUNT(name));
    if(draw->dwDrawStage!=CDDS_PREPAINT) return FALSE;
    if(!wcscmp(name,L"Button")) {
        LONG_PTR style=GetWindowLongPtrW(control,GWL_STYLE); int type=(int)(style&BS_TYPEMASK);
        HGDIOBJ font=SelectObject(dc,(HFONT)SendMessageW(control,WM_GETFONT,0,0));
        BOOL focused=(draw->uItemState&CDIS_FOCUS)!=0,hot=(draw->uItemState&CDIS_HOT)!=0;
        GetWindowTextW(control,label,COUNT(label)); fill_color(dc,r,theme.bar);
        if(type==BS_AUTOCHECKBOX || type==BS_CHECKBOX) {
            RECT check=r; BOOL checked=SendMessageW(control,BM_GETCHECK,0,0)==BST_CHECKED;
            check.left+=scaled(window,1); check.right=check.left+scaled(window,16);
            check.top+=(r.bottom-r.top-scaled(window,16))/2; check.bottom=check.top+scaled(window,16);
            box(dc,check,checked?theme.accent:theme.card,focused || hot?theme.accent:theme.thumb_border,scaled(window,3));
            if(checked) {
                HFONT icons=CreateFontW(-scaled(window,12),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe MDL2 Assets");
                HGDIOBJ old=SelectObject(dc,icons); SetTextColor(dc,theme.accent_text); SetBkMode(dc,TRANSPARENT);
                DrawTextW(dc,ICON_CHECK,-1,&check,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
                SelectObject(dc,old); DeleteObject(icons);
            }
            r.left=check.right+scaled(window,8);
        } else {
            BOOL primary=GetDlgCtrlID(control)==IDOK;
            COLORREF bg=!enabled?theme.bar:primary?theme.accent:(draw->uItemState&CDIS_SELECTED)?theme.selected:hot?theme.hover:theme.card;
            box(dc,r,bg,focused?theme.accent:primary?bg:theme.border,scaled(window,6));
            ink=enabled && (primary || (theme.high_contrast && (hot || (draw->uItemState&CDIS_SELECTED))))?theme.accent_text:ink;
        }
        SetTextColor(dc,ink); SetBkMode(dc,TRANSPARENT);
        DrawTextW(dc,label,-1,&r,DT_SINGLELINE|DT_VCENTER|(type==BS_AUTOCHECKBOX || type==BS_CHECKBOX?DT_LEFT:DT_CENTER));
        if(focused) { RECT focus=r; InflateRect(&focus,-scaled(window,3),-scaled(window,3)); DrawFocusRect(dc,&focus); }
        SelectObject(dc,font); *result=CDRF_SKIPDEFAULT; return TRUE;
    }
    if(!wcscmp(name,TRACKBAR_CLASSW)) {
        RECT rail,thumb,active; fill_color(dc,r,theme.bar);
        SendMessageW(control,TBM_GETCHANNELRECT,0,(LPARAM)&rail);
        SendMessageW(control,TBM_GETTHUMBRECT,0,(LPARAM)&thumb);
        rail.top=(thumb.top+thumb.bottom)/2-scaled(window,2); rail.bottom=rail.top+scaled(window,4);
        box(dc,rail,theme.rail,theme.rail,scaled(window,4));
        active=rail; active.right=(thumb.left+thumb.right)/2;
        if(active.right>active.left) box(dc,active,enabled?theme.accent:theme.disabled,enabled?theme.accent:theme.disabled,scaled(window,4));
        thumb.left=active.right-scaled(window,8); thumb.right=active.right+scaled(window,8);
        thumb.top=rail.top-scaled(window,6); thumb.bottom=rail.bottom+scaled(window,6);
        box(dc,thumb,theme.thumb,GetFocus()==control?theme.accent:theme.thumb_border,scaled(window,16));
        InflateRect(&thumb,-scaled(window,3),-scaled(window,3));
        box(dc,thumb,enabled?theme.accent:theme.disabled,enabled?theme.accent:theme.disabled,scaled(window,10));
        if(GetFocus()==control) { InflateRect(&r,-2,-2); DrawFocusRect(dc,&r); }
        *result=CDRF_SKIPDEFAULT; return TRUE;
    }
    return FALSE;
}
BOOL theme_dialog_message(HWND window,UINT message,WPARAM wp,LPARAM lp,INT_PTR *result) {
    *result=0;
    switch(message) {
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT *item=(MEASUREITEMSTRUCT*)lp;
        if(item->CtlType==ODT_COMBOBOX) { item->itemHeight=(UINT)scaled(window,20); *result=TRUE; return TRUE; }
        break;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *item=(DRAWITEMSTRUCT*)lp;
        if(item->CtlType==ODT_COMBOBOX) {
            WCHAR label[256]={0}; RECT r=item->rcItem; BOOL selected=(item->itemState&ODS_SELECTED)!=0;
            HGDIOBJ old=SelectObject(item->hDC,(HFONT)SendMessageW(item->hwndItem,WM_GETFONT,0,0));
            if(item->itemID!=(UINT)-1 && SendMessageW(item->hwndItem,CB_GETLBTEXTLEN,item->itemID,0)<(LRESULT)COUNT(label))
                SendMessageW(item->hwndItem,CB_GETLBTEXT,item->itemID,(LPARAM)label);
            fill_color(item->hDC,r,selected?theme.selected:theme.card);
            SetTextColor(item->hDC,selected && theme.high_contrast?theme.accent_text:theme.ink); SetBkMode(item->hDC,TRANSPARENT);
            r.left+=scaled(window,8); DrawTextW(item->hDC,label,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
            if(item->itemState&ODS_FOCUS) DrawFocusRect(item->hDC,&item->rcItem);
            SelectObject(item->hDC,old); *result=TRUE; return TRUE;
        }
        break;
    }
    case WM_SETTINGCHANGE: case WM_THEMECHANGED: case WM_SYSCOLORCHANGE:
        theme_refresh(); dialog_theme(window);
        if(GetWindow(window,GW_OWNER)) PostMessageW(GetWindow(window,GW_OWNER),WM_THEMECHANGED,0,0);
        return FALSE;
    case WM_CTLCOLORDLG: case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN:
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: {
        HDC dc=(HDC)wp;
        BOOL input=message==WM_CTLCOLOREDIT || message==WM_CTLCOLORLISTBOX;
        /* Disabled edit fields are reported through WM_CTLCOLORSTATIC. */
        SetTextColor(dc,IsWindowEnabled((HWND)lp)?theme.ink:theme.disabled);
        SetBkColor(dc,input?theme.card:theme.bar); SetBkMode(dc,OPAQUE);
        *result=(INT_PTR)(input?theme.input_brush:theme.background_brush); return TRUE;
    }
    case WM_NOTIFY:
        if(((NMHDR*)lp)->code==NM_CUSTOMDRAW && draw_control(window,(NMCUSTOMDRAW*)lp,result)) {
            SetWindowLongPtrW(window,DWLP_MSGRESULT,*result); *result=TRUE; return TRUE;
        }
        break;
    }
    return FALSE;
}
void theme_menu(HMENU menu) {
    MENUINFO info={0}; int i;
    if(!menu) return;
    info.cbSize=sizeof(info); info.fMask=MIM_BACKGROUND; info.hbrBack=theme.background_brush;
    SetMenuInfo(menu,&info);
    for(i=0;i<GetMenuItemCount(menu);i++) if(GetSubMenu(menu,i)) theme_menu(GetSubMenu(menu,i));
}
BOOL theme_measure_menu(MEASUREITEMSTRUCT *item) {
    if(item->CtlType!=ODT_MENU) return FALSE;
    item->itemWidth=(UINT)scaled(NULL,290);
    item->itemHeight=(UINT)scaled(NULL,item->itemData && *(LPCWSTR)item->itemData?34:9);
    return TRUE;
}
BOOL theme_draw_menu(DRAWITEMSTRUCT *item) {
    LPCWSTR label=(LPCWSTR)item->itemData; WCHAR title[256]; const WCHAR *tab; RECT r=item->rcItem;
    BOOL selected=(item->itemState&ODS_SELECTED)!=0,disabled=(item->itemState&(ODS_DISABLED|ODS_GRAYED))!=0;
    HFONT font; HGDIOBJ old; COLORREF ink;
    if(item->CtlType!=ODT_MENU) return FALSE;
    fill_color(item->hDC,r,theme.bar);
    if(!label || !*label) {
        r.left+=scaled(NULL,12); r.right-=scaled(NULL,12); r.top=(r.top+r.bottom)/2; r.bottom=r.top+1;
        fill_color(item->hDC,r,theme.border); return TRUE;
    }
    if(selected && !disabled) { RECT bg=r; InflateRect(&bg,-scaled(NULL,4),-1); box(item->hDC,bg,theme.selected,theme.selected,scaled(NULL,5)); }
    ink=disabled?theme.disabled:selected && theme.high_contrast?theme.accent_text:theme.ink;
    font=CreateFontW(-scaled(NULL,13),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
    old=SelectObject(item->hDC,font); SetBkMode(item->hDC,TRANSPARENT); SetTextColor(item->hDC,ink);
    r.left+=scaled(NULL,34); r.right-=scaled(NULL,16); tab=wcschr(label,L'\t');
    lstrcpynW(title,label,COUNT(title)); if(tab) title[tab-label]=0;
    DrawTextW(item->hDC,title,-1,&r,DT_SINGLELINE|DT_VCENTER|((item->itemState&ODS_NOACCEL)?DT_HIDEPREFIX:0));
    if(tab) DrawTextW(item->hDC,tab+1,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_RIGHT|DT_NOPREFIX);
    if(item->itemState&ODS_CHECKED) {
        RECT check=item->rcItem; HFONT icons=CreateFontW(-scaled(NULL,14),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe MDL2 Assets");
        SelectObject(item->hDC,icons); check.left+=scaled(NULL,9); check.right=check.left+scaled(NULL,18);
        DrawTextW(item->hDC,ICON_CHECK,-1,&check,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
        SelectObject(item->hDC,font); DeleteObject(icons);
    }
    SelectObject(item->hDC,old); DeleteObject(font); return TRUE;
}
LRESULT theme_menu_char(HMENU menu,WCHAR key) {
    int i;
    for(i=0;i<GetMenuItemCount(menu);i++) {
        MENUITEMINFOW item={0}; LPCWSTR p; item.cbSize=sizeof(item); item.fMask=MIIM_DATA|MIIM_STATE;
        if(!GetMenuItemInfoW(menu,(UINT)i,TRUE,&item) || !item.dwItemData || (item.fState&(MFS_DISABLED|MFS_GRAYED))) continue;
        for(p=(LPCWSTR)item.dwItemData;*p;p++) if(*p==L'&' && p[1]) {
            if(p[1]==L'&') { p++; continue; }
            if(LOWORD(CharUpperW((LPWSTR)(UINT_PTR)p[1]))==LOWORD(CharUpperW((LPWSTR)(UINT_PTR)key))) return MAKELRESULT(i,MNC_EXECUTE);
        }
    }
    return MAKELRESULT(0,MNC_IGNORE);
}
