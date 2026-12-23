#ifndef THEME_H
#define THEME_H
#include "platform.h"

typedef struct {
    BOOL dark,high_contrast;
    COLORREF ink,muted,accent,accent_text,canvas,bar,border,hover,selected,selected_border,disabled;
    COLORREF card,card_hover,card_border,shadow,checker,checker_alt,rail,thumb,thumb_border;
    HBRUSH background_brush,input_brush;
} Theme;
extern Theme theme;
void theme_refresh(void);
void theme_cleanup(void);
void theme_window(HWND window);
void theme_center_window(HWND window);
int theme_message_box(HWND owner,LPCWSTR text,LPCWSTR caption,UINT type);
void theme_dialog_init(HWND window);
BOOL theme_dialog_message(HWND window,UINT message,WPARAM wp,LPARAM lp,INT_PTR *result);
void theme_menu(HMENU menu);
BOOL theme_measure_menu(MEASUREITEMSTRUCT *item);
BOOL theme_draw_menu(DRAWITEMSTRUCT *item);
LRESULT theme_menu_char(HMENU menu,WCHAR key);
#endif
