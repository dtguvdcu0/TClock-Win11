#pragma once
#include <windows.h>

#define WUI_TASKBAR_BOTTOM_PROPERTY L"TClock.WinUI.SideClockBottom"

// Set on the clock window while the native Windows clock shows TClock's clock.
#define WUI_TASKBAR_NATIVE_PROPERTY L"TClock.WinUI.NativeClock"

// Native clock button bounds in Shell-relative pixels, published by the
// diagnostics session: left | top << 16 | width << 32 | height << 48.
#define WUI_TASKBAR_NATIVE_RECT_PROPERTY L"TClock.WinUI.NativeClockRect"

static __inline BOOL wui_get_native_rect(HWND clock, RECT* rect)
{
	ULONGLONG value = (ULONGLONG)(UINT_PTR)GetPropW(clock, WUI_TASKBAR_NATIVE_RECT_PROPERTY);
	LONG width = (LONG)((value >> 32) & 0xFFFF), height = (LONG)((value >> 48) & 0xFFFF);
	if (!value || width <= 0 || height <= 0) return FALSE;
	rect->left = (LONG)(value & 0xFFFF);
	rect->top = (LONG)((value >> 16) & 0xFFFF);
	rect->right = rect->left + width;
	rect->bottom = rect->top + height;
	return TRUE;
}

// Clock-owned Shell-relative notification anchor in pixels, encoded as Y + 1.
#define WUI_TASKBAR_ANCHOR_PROPERTY L"TClock.WinUI.NotifyAnchorY"

// Calls never wait for the taskbar UI thread or the diagnostics worker.
void wui_reserve_taskbar(HWND taskbar, HWND clock);
void wui_release_taskbar(void);
#ifdef __cplusplus
// Latest composed clock frame (premultiplied BGRA, top-down) for the native clock.
void wui_set_native(const BYTE* pixels, LONG width, LONG height);
#endif
