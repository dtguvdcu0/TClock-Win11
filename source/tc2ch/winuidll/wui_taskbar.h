#pragma once
#include <windows.h>

#define WUI_TASKBAR_BOTTOM_PROPERTY L"TClock.WinUI.SideClockBottom"

// Set on the clock window while the native Windows clock shows TClock's clock.
#define WUI_TASKBAR_NATIVE_PROPERTY L"TClock.WinUI.NativeClock"

// Native clock button bounds in pixels relative to its taskbar, published by the
// diagnostics session on the main clock window and on each secondary clock window
// that shows a native frame: left | top << 16 | width << 32 | height << 48.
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

// Native frame size of a secondary clock window in pixels: width | height << 16.
// Set by the clock module; the secondary surface composes its frame at this size.
#define WUI_TASKBAR_NATIVE_SIZE_PROPERTY L"TClock.WinUI.NativeClockSize"

// Clock-owned Shell-relative notification anchor in pixels, encoded as Y + 1.
#define WUI_TASKBAR_ANCHOR_PROPERTY L"TClock.WinUI.NotifyAnchorY"

// Calls never wait for the taskbar UI thread or the diagnostics worker.
void wui_reserve_taskbar(HWND taskbar, HWND clock);
void wui_release_taskbar(void);
#ifdef __cplusplus
// Latest composed clock frame (premultiplied BGRA, top-down) for the native clock.
void wui_set_native(const BYTE* pixels, LONG width, LONG height);
// Frame for the native clock of a secondary taskbar, shown while the secondary
// clock window (target) covers it. Cleared when that window goes away.
void wui_set_native_sub(HWND taskbar, HWND target, const BYTE* pixels, LONG width, LONG height);
void wui_clear_native_sub(HWND taskbar);
#endif
