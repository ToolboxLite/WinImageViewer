/* GDI+ exposes a C ABI. Declare that API directly to keep all sources pure C. */
#ifndef PLATFORM_H
#define PLATFORM_H
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <math.h>
#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
#define GET_X(x) GET_X_LPARAM(x)
#define GET_Y(x) GET_Y_LPARAM(x)
typedef struct { UINT GdiplusVersion; void *DebugEventCallback; BOOL SuppressBackgroundThread,SuppressExternalCodecs; } GdiplusStartupInput;
typedef struct { UINT Width,Height; INT Stride,PixelFormat; void *Scan0; ULONG_PTR Reserved; } BitmapData;
typedef struct { INT X,Y,Width,Height; } GpRect;
typedef struct { GUID Guid; DWORD NumberOfValues,Type; void *Value; } EncoderParameter;
typedef struct { UINT Count; EncoderParameter Parameter[1]; } EncoderParameters;
typedef struct { GUID Clsid,FormatID; WCHAR *CodecName,*DllName,*FormatDescription,*FilenameExtension,*MimeType; DWORD Flags,Version,SigCount,SigSize; BYTE *SigPattern,*SigMask; } ImageCodecInfo;
typedef struct { UINT id,length; WORD type; void *value; } PropertyItem;
#define API(ret,name,args) __declspec(dllimport) ret WINAPI name args
// @library gdiplus
API(INT,GdiplusStartup,(ULONG_PTR*,const GdiplusStartupInput*,void*));
API(void,GdiplusShutdown,(ULONG_PTR));
API(INT,GdipCreateBitmapFromFile,(LPCWSTR,void**));
API(INT,GdipGetImageWidth,(void*,UINT*));
API(INT,GdipGetImageHeight,(void*,UINT*));
API(INT,GdipGetImageHorizontalResolution,(void*,float*));
API(INT,GdipGetPropertyItemSize,(void*,UINT,UINT*));
API(INT,GdipGetPropertyItem,(void*,UINT,UINT,PropertyItem*));
API(INT,GdipImageRotateFlip,(void*,INT));
API(INT,GdipDisposeImage,(void*));
API(INT,GdipCreateBitmapFromScan0,(INT,INT,INT,INT,BYTE*,void**));
API(INT,GdipBitmapLockBits,(void*,const GpRect*,UINT,INT,BitmapData*));
API(INT,GdipBitmapUnlockBits,(void*,BitmapData*));
API(INT,GdipGetImageGraphicsContext,(void*,void**));
API(INT,GdipCreateFromHDC,(HDC,void**));
API(INT,GdipDeleteGraphics,(void*));
API(INT,GdipGraphicsClear,(void*,UINT));
API(INT,GdipSetInterpolationMode,(void*,INT));
API(INT,GdipSetPixelOffsetMode,(void*,INT));
API(INT,GdipSetSmoothingMode,(void*,INT));
API(INT,GdipDrawImageRectI,(void*,void*,INT,INT,INT,INT));
API(INT,GdipDrawImageRectRectI,(void*,void*,INT,INT,INT,INT,INT,INT,INT,INT,INT,void*,void*,void*));
API(INT,GdipCreatePen1,(UINT,float,INT,void**));
API(INT,GdipSetPenStartCap,(void*,INT));
API(INT,GdipSetPenEndCap,(void*,INT));
API(INT,GdipDeletePen,(void*));
API(INT,GdipDrawLine,(void*,void*,float,float,float,float));
API(INT,GdipDrawRectangle,(void*,void*,float,float,float,float));
API(INT,GdipDrawEllipse,(void*,void*,float,float,float,float));
API(INT,GdipGetImageEncodersSize,(UINT*,UINT*));
API(INT,GdipGetImageEncoders,(UINT,UINT,ImageCodecInfo*));
API(INT,GdipSaveImageToFile,(void*,LPCWSTR,const GUID*,const EncoderParameters*));

#endif
