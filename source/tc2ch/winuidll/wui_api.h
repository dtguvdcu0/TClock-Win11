#pragma once

#include <windows.h>

#ifdef WUI_DLL_EXPORTS
#define WUI_API __declspec(dllexport)
#else
#define WUI_API __declspec(dllimport)
#endif

// Scalar target-window properties publish tooltip partitioning; no HANDLE ownership.
#define WUI_TIP_SLOTS_PROP L"TClock.TooltipSlots"
#define WUI_TIP_AXIS_PROP L"TClock.TooltipVertical"
#define WUI_TIP_FADE_PROP L"TClock.TooltipFadeDisabled"
#define WUI_TIP_OUTSIDE_PROP L"TClock.TooltipOutsideTaskbar"
// Borrowed HWND lets attached image/LED surfaces stack above their secondary text host.
#define WUI_SECONDARY_PROP L"TClock.WinUI.SecondaryHost"

#define TC_WUI_STYLE_VERSION 1
#define TC_WUI_BASELINE_VERSION 1
#define TC_WUI_MAX_STYLES 64
#define TC_WUI_MAX_RUNS 256

typedef struct TC_DISPLAY_BACKEND_STYLE {
	COLORREF textColor;
	COLORREF shadowColor;
	LONG shadowRange;
	LONG fontHeight;
	LONG fontWeight;
	BYTE fontItalic;
	BYTE fontCharSet;
	BYTE clockShadow;
	BYTE clockBorder;
	WCHAR fontFace[LF_FACESIZE];
} TC_DISPLAY_BACKEND_STYLE;

typedef struct TC_DISPLAY_BACKEND_RUN {
	LONG textStart;
	LONG textLength;
	LONG x;
	LONG y;
	WORD styleIndex;
	WORD reserved;
} TC_DISPLAY_BACKEND_RUN;

typedef struct TC_DISPLAY_BACKEND_RENDER_STATE {
	DWORD cb;
	LONG textPos;
	LONG vertPos;
	LONG lineHeight;
	LONG shadowRange;
	LONG fontHeight;
	LONG fontWeight;
	BYTE fontItalic;
	BYTE fontCharSet;
	BYTE clockShadow;
	BYTE clockBorder;
	COLORREF textColor;
	COLORREF shadowColor;
	WCHAR fontFace[LF_FACESIZE];
	WCHAR text[4096];
	DWORD styleVersion;
	DWORD styleCount;
	DWORD runCount;
	TC_DISPLAY_BACKEND_STYLE styles[TC_WUI_MAX_STYLES];
	TC_DISPLAY_BACKEND_RUN runs[TC_WUI_MAX_RUNS];
	DWORD textRenderer; // Selectable WinUI rendering: 0 = GDI+, 1 = natural, 2 = GDI-compatible.
	DWORD baselineVersion;
	LONG runBaselines[TC_WUI_MAX_RUNS]; // Physical-pixel baseline shared by each line.
	// Borrowed premultiplied BGRA; copied during WuiUpdateState. Positive height is bottom-up.
	const BYTE* layerPixels;
	LONG layerWidth;
	LONG layerHeight;
	DWORD contentVersion; // 1: contentRect reserves the image-clock slot; run coordinates remain frame-relative.
	RECT contentRect;
} TC_DISPLAY_BACKEND_RENDER_STATE;

typedef struct WUI_TOOLTIP_STATE {
	DWORD cb;
	const WCHAR* text;
	const WCHAR* title;
	HFONT font;
	HFONT titleFont;
	COLORREF backColor;
	COLORREF textColor;
	COLORREF titleColor;
} WUI_TOOLTIP_STATE;

#ifdef __cplusplus
extern "C" {
#endif

WUI_API BOOL WINAPI WuiCreateHost(HWND hwndTargetClock);
WUI_API void WINAPI WuiDestroyHost(void);
WUI_API BOOL WINAPI WuiUpdateState(const TC_DISPLAY_BACKEND_RENDER_STATE* state);
// Optional combined placement and presentation; legacy exports remain compatible.
WUI_API BOOL WINAPI WuiApplyState(const TC_DISPLAY_BACKEND_RENDER_STATE* state);
WUI_API BOOL WINAPI WuiRefresh(void);
// Secondary state/layer bytes are copied before return; source is a crop of the full clock frame.
WUI_API BOOL WINAPI WuiApplySecondary(HWND target, const TC_DISPLAY_BACKEND_RENDER_STATE* state, const RECT* source);
// NULL closes all secondary hosts on the main host thread.
WUI_API void WINAPI WuiDestroySecondary(HWND target);
WUI_API BOOL WINAPI WuiSetTooltip(const WCHAR* text, BOOL visible, HFONT font, COLORREF backColor,
	UINT initialDelay, UINT reshowDelay, UINT autoPopDelay);
WUI_API BOOL WINAPI WuiRefreshTooltipText(const WCHAR* text);
WUI_API BOOL WINAPI WuiRefreshTooltip(const WUI_TOOLTIP_STATE* state);
WUI_API BOOL WINAPI WuiIsTooltip(HWND hwnd);
// Called by the tooltip owner in its TTN_SHOW handling, after its own handling.
WUI_API BOOL WINAPI WuiFitTooltip(HWND tooltip);

#ifdef __cplusplus
}
#endif
