/*-------------------------------------------------------------
  menu.c
  pop-up menu on right button click
---------------------------------------------------------------*/

#include "tclock.h"
#include "update_notice.h"
#include "plugin_actions.h"
#include "plugin_registry.h"
#include <stdio.h>
#include <commctrl.h>
#include "..\\dll\\minmode.h"
#include "..\common\ini_io_utf8.h"
#include "..\common\text_codec.h"

#define	REMOVE_DRIVE_MENUPOSITION 15

// main.c
HMENU g_hMenu = NULL;
static HMENU hPopupMenu = NULL;




//Added by TTTT
BOOL b_CompactMode_menu;
BOOL b_SafeMode_menu;
//BOOL b_UseDataPlanFunc;
extern BOOL b_DebugLog;
extern BOOL b_EnglishMenu;
//BOOL b_AutomaticFindWLTEProfile;
BOOL b_UseBarMeterVL;
BOOL b_UseBarMeterBL;
BOOL b_UseBarMeterCU;
BOOL b_BatteryLifeAvailable;




char	driveLetter_Win10[10][20];

extern BOOL b_UnplugDriveAvailable;

void InitializeMenuItems(void);
char stringMenuItem_RemoveDriveHeader[32];
char stringMenuItem_RemoveDriveNoDrive[32];

BOOL b_MenuItems_Initialized = FALSE;


//extern BOOL b_AcceptRisk;

extern BOOL b_NormalLog;
extern BOOL b_SkipHideClockRestore;
extern BOOL g_ExitRequestedFromMenu;


#define TC_MENU_CUSTOM_MAX_ITEMS 64
#define TC_MENU_SECTION "MenuCustom"
#define TC_MENU_DYNAMIC_BASE 46000
#define TC_MENU_DYNAMIC_MAX 128
#define TC_MENU_ALARM_BASE 47000
#define TC_MENU_ALARM_MAX TC_MENU_CUSTOM_MAX_ITEMS
#define TC_MENU_LABEL_CACHE_MAX (TC_MENU_CUSTOM_MAX_ITEMS + 1)
#define TC_MENU_LIVE_MAX TC_MENU_CUSTOM_MAX_ITEMS
#define TC_MENU_SECTION_CACHE_BYTES 65536
#define IDC_EXIT_SAFEMODE 45987
#define IDC_RESTART_SAFEMODE 45988
#define IDC_RESTART_SAFESESSION 45994
#define IDC_INI_RECOVERY 45993
#define IDC_TCAP_SETTINGS 45990
#define IDC_TCAP_CAPTURE 45989
#define IDC_TCAL_OPEN 45991
#define IDC_TCARD_OPEN 45995

void tc_card_seed(void)
{
    char encodedValue[4096];
    if (GetMyRegLong("TCard", "Enable", -1) == -1) SetMyRegLong("TCard", "Enable", 0);
    GetMyRegStr("TCard", "Path", encodedValue, sizeof(encodedValue), "");
    if (!encodedValue[0]) SetMyRegStr("TCard", "Path", "plugins\\TCard.exe");
}

typedef struct { WCHAR path[MAX_PATH]; HWND window; } TC_CARD_TARGET;

static BOOL CALLBACK tc_card_find(HWND window, LPARAM parameter)
{
    TC_CARD_TARGET* target = (TC_CARD_TARGET*)parameter;
    WCHAR name[64], image[MAX_PATH];
    DWORD pid = 0, length = _countof(image);
    HANDLE process;
    if (!GetClassNameW(window, name, _countof(name)) || lstrcmpW(name, L"TCardNativeHost") != 0) return TRUE;
    GetWindowThreadProcessId(window, &pid);
    process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return TRUE;
    if (QueryFullProcessImageNameW(process, 0, image, &length) && lstrcmpiW(image, target->path) == 0)
        target->window = window;
    CloseHandle(process);
    return target->window == NULL;
}

void tc_card_launch(void)
{
    char encodedValue[4096];
    WCHAR configured[MAX_PATH], directory[MAX_PATH], combined[MAX_PATH];
    TC_CARD_TARGET target = {0};
    DWORD length, attributes;
    tc_card_seed();
    if (!GetMyRegLong("TCard", "Enable", 0)) return;
    // Decode at the existing UTF-8 INI serialization boundary; all path operations use UTF-16.
    GetMyRegStr("TCard", "Path", encodedValue, sizeof(encodedValue), "plugins\\TCard.exe");
    if (tc_utf8_to_utf16(encodedValue, configured, _countof(configured)) <= 0) return;
    length = GetModuleFileNameW(NULL, directory, _countof(directory));
    if (!length || length >= _countof(directory) || !PathRemoveFileSpecW(directory)) return;
    if (!PathCombineW(combined, directory, configured)) return;
    length = GetFullPathNameW(combined, _countof(target.path), target.path, NULL);
    if (!length || length >= _countof(target.path)) return;
    attributes = GetFileAttributesW(target.path);
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        if (b_DebugLog) WriteDebug_New2("[menu.c] TCard target was not found");
        return;
    }
    EnumWindows(tc_card_find, (LPARAM)&target);
    if (target.window) {
        ShowWindow(target.window, IsIconic(target.window) ? SW_RESTORE : SW_SHOW);
        SetForegroundWindow(target.window);
        return;
    }
    if ((INT_PTR)ShellExecuteW(g_hwndMain, L"open", target.path, NULL, directory, SW_SHOWNORMAL) <= 32 && b_DebugLog)
        WriteDebug_New2("[menu.c] Failed to launch TCard");
}



typedef struct {
	UINT id;
	int mode; /* 1: shell, 2: commandline, 3: passive, 4: DLL action */
	char target[MAX_PATH];
	char args[512];
	char workdir[MAX_PATH];
	int show;
} TC_MENU_DYNAMIC_ENTRY;

static TC_MENU_DYNAMIC_ENTRY g_menuDynamicEntries[TC_MENU_DYNAMIC_MAX];
static int g_menuDynamicCount = 0;
typedef struct {
	UINT cmdId;
	int itemIndex;
	int intervalSec;
	char plainLabel[256];
	char format[256];
} TC_MENU_LIVE_ENTRY;
typedef struct {
	DWORD tick;
	int intervalSec;
	char format[1024];
	char text[256];
	BOOL valid;
} TC_MENU_LABEL_CACHE;
typedef struct {
	UINT id;
	int itemIndex;
	int initialSec;
	int remainSec;
	int updateSec;
	int keepOpen;
	int notifyFlags;
	int soundVolume;
	int soundLoop;
	DWORD lastTick;
	int state; /* 0: idle, 1: running, 2: paused, 3: finished */
	BOOL finishedNotified;
	char baseLabel[256];
	char labelIdle[256];
	char labelRun[256];
	char labelPause[256];
	char labelDone[256];
	char message[256];
	char soundFile[MAX_PATH];
} TC_MENU_ALARM_ENTRY;
typedef struct {
	BOOL valid;
	int initialSec;
	int remainSec;
	DWORD lastTick;
	int state;
	BOOL finishedNotified;
} TC_MENU_ALARM_RUNTIME;
static TC_MENU_LABEL_CACHE g_menuLabelCache[TC_MENU_LABEL_CACHE_MAX];
static TC_MENU_LIVE_ENTRY g_menuLiveEntries[TC_MENU_LIVE_MAX];
static TC_MENU_ALARM_ENTRY g_menuAlarmEntries[TC_MENU_ALARM_MAX];
static TC_MENU_ALARM_RUNTIME g_menuAlarmRuntime[TC_MENU_LABEL_CACHE_MAX];
static int g_menuLiveCount = 0;
static int g_menuAlarmCount = 0;
static BOOL g_menuPopupActive = FALSE;
static UINT g_menuLastRightClickCmdId = 0;
static POINT g_menuLastPopupPos = { 0, 0 };
static BOOL g_menuLastPopupPosValid = FALSE;
typedef BOOL(WINAPI* PFN_FormatMenuLabel_Win11)(const char* fmt, char* out, int outBytes);
static PFN_FormatMenuLabel_Win11 g_pfnFormatMenuLabel_Win11 = NULL;
static BOOL g_menuFormatApiChecked = FALSE;
static int tc_menu_append_text(char* dst, int dstLen, int pos, const char* src);
static BOOL tc_menu_match_token(const char* p, const char* token);
static BOOL tc_menu_should_keep_utf8_value(const char* key);
static void tc_menu_prepare_utf8_arg(const char* src, char* dst, int dstBytes);
static BOOL tc_menu_try_decode_utf8_hex(const char* hex, char* out, int outBytes);
static BOOL tc_menu_is_valid_utf8_text(const char* text);
static const char* tc_menu_alarm_message_utf8_or_default(const TC_MENU_ALARM_ENTRY* e);
static BOOL tc_menu_insert_string_utf8(HMENU hMenu, UINT position, UINT flags, UINT_PTR id, const char* text);
static void tc_menu_reset_popup_state(void);
static void tc_menu_show_minimal(HWND hwnd, int xPos, int yPos);

static void tc_menu_reset_popup_state(void)
{
	if (g_hMenu) {
		DestroyMenu(g_hMenu);
		g_hMenu = NULL;
		hPopupMenu = NULL;
	}
}

static BOOL tc_menu_is_minimal(void)
{
	return GetMyRegLong("ETC", "MinimalMode", FALSE) ? TRUE : FALSE;
}

static BOOL tc_menu_is_safe(void)
{
	return GetMyRegLong("Status_DoNotEdit", "SafeMode", FALSE) ? TRUE : FALSE;
}

static const char* tc_menu_safemode_label(void)
{
	return "Restart in SafeMode";
}

static void tc_menu_show_minimal(HWND hwnd, int xPos, int yPos)
{
	extern BOOL b_EnglishMenu;
	tc_menu_reset_popup_state();
	g_hMenu = CreatePopupMenu();
	if (!g_hMenu) return;
	hPopupMenu = g_hMenu;
	tc_menu_insert_string_utf8(hPopupMenu, 0, MF_BYPOSITION | MF_STRING, IDC_EXIT, MyStringUTF8(IDS_EXITTCLOCK));
	SetMenuDefaultItem(hPopupMenu, IDC_EXIT, FALSE);
	update_InsertMenu(hPopupMenu, b_EnglishMenu);
	SetForegroundWindow98(hwnd);
	g_menuPopupActive = TRUE;
	TrackPopupMenu(hPopupMenu, TPM_LEFTALIGN | TPM_RIGHTBUTTON, xPos, yPos, 0, hwnd, NULL);
	g_menuPopupActive = FALSE;
}

static void tc_menu_show_safe(HWND hwnd, int xPos, int yPos)
{
	extern BOOL b_EnglishMenu;
	tc_menu_reset_popup_state();
	g_hMenu = CreatePopupMenu();
	if (!g_hMenu) return;
	hPopupMenu = g_hMenu;
	tc_menu_insert_string_utf8(hPopupMenu, 0, MF_BYPOSITION | MF_STRING, IDC_INI_RECOVERY, "INI Recovery...");
	tc_menu_insert_string_utf8(hPopupMenu, 1, MF_BYPOSITION | MF_STRING, IDC_RESTART_SAFESESSION, MyStringUTF8(IDS_RESTART));
	tc_menu_insert_string_utf8(hPopupMenu, 2, MF_BYPOSITION | MF_STRING, IDC_EXIT_SAFEMODE, MyStringUTF8(IDS_EXITTCLOCK));
	SetMenuDefaultItem(hPopupMenu, IDC_INI_RECOVERY, FALSE);
	update_InsertMenu(hPopupMenu, b_EnglishMenu);
	SetForegroundWindow98(hwnd);
	g_menuPopupActive = TRUE;
	TrackPopupMenu(hPopupMenu, TPM_LEFTALIGN | TPM_RIGHTBUTTON, xPos, yPos, 0, hwnd, NULL);
	g_menuPopupActive = FALSE;
}

static BOOL tc_menu_should_keep_utf8_value(const char* key)
{
	const char* p;
	if (!key || !key[0]) return FALSE;
	for (p = key; p[0]; ++p) {
		if (p[0] == 'L' && p[1] == 'a' && p[2] == 'b' && p[3] == 'e' && p[4] == 'l') {
			return TRUE;
		}
		if (p[0] == 'M' && p[1] == 'e' && p[2] == 's' && p[3] == 's' && p[4] == 'a' && p[5] == 'g' && p[6] == 'e') {
			return TRUE;
		}
		if (p[0] == 'T' && p[1] == 'a' && p[2] == 'r' && p[3] == 'g' && p[4] == 'e' && p[5] == 't') {
			return TRUE;
		}
		if (p[0] == 'F' && p[1] == 'i' && p[2] == 'l' && p[3] == 'e') {
			return TRUE;
		}
		if (p[0] == 'A' && p[1] == 'r' && p[2] == 'g' && p[3] == 's') {
			return TRUE;
		}
		if (p[0] == 'W' && p[1] == 'o' && p[2] == 'r' && p[3] == 'k' && p[4] == 'D' && p[5] == 'i' && p[6] == 'r') {
			return TRUE;
		}
	}
	return FALSE;
}

static int tc_menu_hex_to_int(unsigned char ch)
{
	if (ch >= '0' && ch <= '9') return (int)(ch - '0');
	if (ch >= 'A' && ch <= 'F') return (int)(ch - 'A' + 10);
	if (ch >= 'a' && ch <= 'f') return (int)(ch - 'a' + 10);
	return -1;
}

static BOOL tc_menu_try_decode_utf8_hex(const char* hex, char* out, int outBytes)
{
	int i = 0;
	int o = 0;
	WCHAR wtmp[1024];
	if (!hex || !out || outBytes <= 0) return FALSE;
	while (hex[i] && hex[i + 1]) {
		int h;
		int l;
		if (o >= outBytes - 1) return FALSE;
		h = tc_menu_hex_to_int((unsigned char)hex[i]);
		l = tc_menu_hex_to_int((unsigned char)hex[i + 1]);
		if (h < 0 || l < 0) return FALSE;
		out[o++] = (char)((h << 4) | l);
		i += 2;
	}
	if (hex[i] != '\0') return FALSE;
	out[o] = '\0';
	if (o == 0) return TRUE;
	return (tc_utf8_to_utf16(out, wtmp, (int)(sizeof(wtmp) / sizeof(wtmp[0]))) > 0) ? TRUE : FALSE;
}

static BOOL tc_menu_utf8_to_wide_strict(const char* text, WCHAR* wbuf, int wbufCch)
{
	if (!wbuf || wbufCch <= 0) return FALSE;
	wbuf[0] = L'\0';
	if (!text || !text[0]) return TRUE;
	return (tc_utf8_to_utf16(text, wbuf, wbufCch) > 0) ? TRUE : FALSE;
}

static BOOL tc_menu_insert_string_utf8(HMENU hMenu, UINT position, UINT flags, UINT_PTR id, const char* text)
{
	WCHAR wtext[1024];
	if (tc_menu_utf8_to_wide_strict(text, wtext, (int)(sizeof(wtext) / sizeof(wtext[0])))) {
		return InsertMenuW(hMenu, position, flags, id, wtext);
	}
	return FALSE;
}

static BOOL tc_menu_modify_string_utf8(HMENU hMenu, UINT item, UINT flags, UINT_PTR id, const char* text)
{
	WCHAR wtext[1024];
	if (tc_menu_utf8_to_wide_strict(text, wtext, (int)(sizeof(wtext) / sizeof(wtext[0])))) {
		return ModifyMenuW(hMenu, item, flags, id, wtext);
	}
	return FALSE;
}

static BOOL tc_menu_is_valid_utf8_text(const char* text)
{
	WCHAR wbuf[512];
	if (!text || !text[0]) return FALSE;
	return tc_utf8_to_utf16(text, wbuf, (int)(sizeof(wbuf) / sizeof(wbuf[0]))) > 0;
}

static const char* tc_menu_alarm_message_utf8_or_default(const TC_MENU_ALARM_ENTRY* e)
{
	static const char kDefaultMessage[] = "Timer finished";
	if (!e) return kDefaultMessage;
	if (tc_menu_is_valid_utf8_text(e->message)) return e->message;
	return kDefaultMessage;
}

static void tc_menu_dynamic_reset(void)
{
	g_menuDynamicCount = 0;
	g_menuLiveCount = 0;
	g_menuAlarmCount = 0;
	g_menuLastRightClickCmdId = 0;
}

static UINT tc_menu_alarm_register(int itemIndex)
{
	TC_MENU_ALARM_ENTRY* e;
	if (g_menuAlarmCount >= TC_MENU_ALARM_MAX) {
		return 0;
	}
	e = &g_menuAlarmEntries[g_menuAlarmCount];
	ZeroMemory(e, sizeof(*e));
	e->id = (UINT)(TC_MENU_ALARM_BASE + g_menuAlarmCount);
	e->itemIndex = itemIndex;
	e->initialSec = 60;
	e->remainSec = 60;
	e->updateSec = 1;
	e->keepOpen = 1;
	e->notifyFlags = 3;
	e->soundVolume = 70;
	e->soundLoop = 0;
	e->state = 0;
	++g_menuAlarmCount;
	return e->id;
}

static TC_MENU_ALARM_ENTRY* tc_menu_alarm_find(UINT cmdId)
{
	int i;
	for (i = 0; i < g_menuAlarmCount; ++i) {
		if (g_menuAlarmEntries[i].id == cmdId) {
			return &g_menuAlarmEntries[i];
		}
	}
	return NULL;
}

static TC_MENU_ALARM_RUNTIME* tc_menu_alarm_runtime_for_item(int itemIndex)
{
	if (itemIndex < 1 || itemIndex >= TC_MENU_LABEL_CACHE_MAX) {
		return NULL;
	}
	return &g_menuAlarmRuntime[itemIndex];
}

static void tc_menu_alarm_store_runtime(const TC_MENU_ALARM_ENTRY* e)
{
	TC_MENU_ALARM_RUNTIME* rt;
	if (!e) return;
	rt = tc_menu_alarm_runtime_for_item(e->itemIndex);
	if (!rt) return;
	rt->valid = TRUE;
	rt->initialSec = e->initialSec;
	rt->remainSec = e->remainSec;
	rt->lastTick = e->lastTick;
	rt->state = e->state;
	rt->finishedNotified = e->finishedNotified;
}

static void tc_menu_alarm_restore_runtime(TC_MENU_ALARM_ENTRY* e)
{
	TC_MENU_ALARM_RUNTIME* rt;
	if (!e) return;
	rt = tc_menu_alarm_runtime_for_item(e->itemIndex);
	if (!rt || !rt->valid || rt->initialSec != e->initialSec) {
		e->state = 0;
		e->remainSec = (e->initialSec > 0) ? e->initialSec : 1;
		e->lastTick = GetTickCount();
		e->finishedNotified = FALSE;
		tc_menu_alarm_store_runtime(e);
		return;
	}
	e->remainSec = rt->remainSec;
	if (e->remainSec < 0) e->remainSec = 0;
	if (e->remainSec > e->initialSec) e->remainSec = e->initialSec;
	e->lastTick = rt->lastTick;
	e->state = rt->state;
	e->finishedNotified = rt->finishedNotified;
}

static const char* tc_menu_alarm_state_name(int state)
{
	if (state == 1) return "running";
	if (state == 2) return "paused";
	if (state == 3) return "finished";
	return "idle";
}

static void tc_menu_alarm_format_label(TC_MENU_ALARM_ENTRY* e, char* out, int outLen)
{
	const char* src;
	int hh;
	int mm;
	int ss;
	int mm2;
	int ss2;
	char hhmmss[24];
	char mmss[16];
	char secText[16];
	char stateText[16];
	if (!e || !out || outLen <= 0) return;
	out[0] = '\0';
	src = e->baseLabel;
	if (e->state == 1 && e->labelRun[0]) src = e->labelRun;
	else if (e->state == 2 && e->labelPause[0]) src = e->labelPause;
	else if (e->state == 3 && e->labelDone[0]) src = e->labelDone;
	else if ((e->state == 0) && e->labelIdle[0]) src = e->labelIdle;
	if (!src || !src[0]) src = "Timer %REMAIN_SEC%s";
	hh = e->remainSec / 3600;
	mm = (e->remainSec % 3600) / 60;
	ss = e->remainSec % 60;
	mm2 = e->remainSec / 60;
	ss2 = e->remainSec % 60;
	wsprintf(hhmmss, "%02d:%02d:%02d", hh, mm, ss);
	wsprintf(mmss, "%02d:%02d", mm2, ss2);
	wsprintf(secText, "%d", e->remainSec);
	lstrcpyn(stateText, tc_menu_alarm_state_name(e->state), (int)sizeof(stateText));
	{
		const char* p = src;
		int pos = 0;
		while (*p && pos < outLen - 1) {
			if (tc_menu_match_token(p, "%REMAIN_HHMMSS%")) {
				pos = tc_menu_append_text(out, outLen, pos, hhmmss);
				p += 15;
			} else
			if (tc_menu_match_token(p, "%REMAIN_MMSS%")) {
				pos = tc_menu_append_text(out, outLen, pos, mmss);
				p += 13;
			} else if (tc_menu_match_token(p, "%REMAIN_SEC%")) {
				pos = tc_menu_append_text(out, outLen, pos, secText);
				p += 12;
			} else if (tc_menu_match_token(p, "%STATE%")) {
				pos = tc_menu_append_text(out, outLen, pos, stateText);
				p += 7;
			} else {
				out[pos++] = *p++;
				out[pos] = '\0';
			}
		}
	}
}

static void tc_menu_alarm_notify_finish(TC_MENU_ALARM_ENTRY* e)
{
	WCHAR wPath[MAX_PATH];
	int n;
	if (!e || e->finishedNotified) return;
	e->finishedNotified = TRUE;
	if (e->notifyFlags & 1) {
		WCHAR wMsg[2048];
		if (tc_menu_utf8_to_wide_strict(tc_menu_alarm_message_utf8_or_default(e), wMsg, (int)(sizeof(wMsg) / sizeof(wMsg[0])))) {
			MyMessageBoxW(NULL, wMsg, L"TClock-Win11", MB_OK | MB_SETFOREGROUND | MB_ICONINFORMATION, 0xFFFFFFFF);
		}
	}
	if (e->notifyFlags & 2) {
		if (e->soundFile[0]) {
			n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, e->soundFile, -1, wPath, MAX_PATH);
			if (n > 0) {
				PlaySoundW(wPath, NULL, SND_FILENAME | SND_ASYNC);
			} else {
				MessageBeep(MB_ICONASTERISK);
			}
		} else {
			MessageBeep(MB_ICONASTERISK);
		}
	}
}

static void tc_menu_alarm_reset(TC_MENU_ALARM_ENTRY* e)
{
	if (!e) return;
	if (e->initialSec < 1) e->initialSec = 1;
	e->remainSec = e->initialSec;
	e->state = 0;
	e->finishedNotified = FALSE;
	e->lastTick = GetTickCount();
	tc_menu_alarm_store_runtime(e);
}

static void tc_menu_alarm_tick_one(TC_MENU_ALARM_ENTRY* e, DWORD now)
{
	DWORD elapsedSec;
	if (!e) return;
	if (e->state != 1) return;
	if (e->lastTick == 0) {
		e->lastTick = now;
		return;
	}
	if (now <= e->lastTick) return;
	elapsedSec = (now - e->lastTick) / 1000;
	if (elapsedSec == 0) return;
	if ((int)elapsedSec >= e->remainSec) {
		e->remainSec = 0;
		e->state = 3;
		e->lastTick = now;
		tc_menu_alarm_notify_finish(e);
		tc_menu_alarm_store_runtime(e);
		return;
	}
	e->remainSec -= (int)elapsedSec;
	e->lastTick += elapsedSec * 1000;
	tc_menu_alarm_store_runtime(e);
}

static void tc_menu_alarm_tick_all(void)
{
	int i;
	DWORD now = GetTickCount();
	for (i = 0; i < g_menuAlarmCount; ++i) {
		tc_menu_alarm_tick_one(&g_menuAlarmEntries[i], now);
	}
}

static BOOL tc_menu_alarm_handle_click(UINT cmdId, BOOL rightClick)
{
	TC_MENU_ALARM_ENTRY* e = tc_menu_alarm_find(cmdId);
	if (!e) return FALSE;
	if (rightClick) {
		tc_menu_alarm_reset(e);
		return TRUE;
	}
	if (e->state == 0) {
		e->state = 1;
		e->lastTick = GetTickCount();
		tc_menu_alarm_store_runtime(e);
		return TRUE;
	}
	if (e->state == 1) {
		tc_menu_alarm_tick_one(e, GetTickCount());
		e->state = 2;
		tc_menu_alarm_store_runtime(e);
		return TRUE;
	}
	if (e->state == 2) {
		e->state = 1;
		e->lastTick = GetTickCount();
		tc_menu_alarm_store_runtime(e);
		return TRUE;
	}
	/* finished */
	tc_menu_alarm_reset(e);
	e->state = 1;
	e->lastTick = GetTickCount();
	tc_menu_alarm_store_runtime(e);
	return TRUE;
}

static void tc_menu_live_register(UINT cmdId, int itemIndex, int intervalSec, const char* plainLabel, const char* format)
{
	TC_MENU_LIVE_ENTRY* e;
	if (g_menuLiveCount >= TC_MENU_LIVE_MAX) return;
	if (!format || !format[0]) return;
	e = &g_menuLiveEntries[g_menuLiveCount++];
	e->cmdId = cmdId;
	e->itemIndex = itemIndex;
	e->intervalSec = intervalSec;
	lstrcpyn(e->plainLabel, plainLabel ? plainLabel : "", (int)sizeof(e->plainLabel));
	lstrcpyn(e->format, format, (int)sizeof(e->format));
}

static UINT tc_menu_dynamic_register(int mode, const char* target, const char* args, const char* workdir, int show)
{
	TC_MENU_DYNAMIC_ENTRY* e;
	if (g_menuDynamicCount >= TC_MENU_DYNAMIC_MAX) {
		return 0;
	}
	e = &g_menuDynamicEntries[g_menuDynamicCount];
	e->id = (UINT)(TC_MENU_DYNAMIC_BASE + g_menuDynamicCount);
	e->mode = mode;
	lstrcpyn(e->target, target ? target : "", (int)sizeof(e->target));
	lstrcpyn(e->args, args ? args : "", (int)sizeof(e->args));
	lstrcpyn(e->workdir, workdir ? workdir : "", (int)sizeof(e->workdir));
	e->show = show;
	++g_menuDynamicCount;
	return e->id;
}

static int tc_menu_dynamic_execute(UINT id)
{
	int i;
	for (i = 0; i < g_menuDynamicCount; ++i) {
		TC_MENU_DYNAMIC_ENTRY* e = &g_menuDynamicEntries[i];
		if (e->id != id) {
			continue;
		}
		if (e->mode == 1) {
			char targetUtf8[MAX_PATH];
			char argsUtf8[512];
			char workdirUtf8[MAX_PATH];
			tc_menu_prepare_utf8_arg(e->target, targetUtf8, (int)sizeof(targetUtf8));
			tc_menu_prepare_utf8_arg(e->args, argsUtf8, (int)sizeof(argsUtf8));
			tc_menu_prepare_utf8_arg(e->workdir, workdirUtf8, (int)sizeof(workdirUtf8));
			ShellExecuteUtf8Strict(g_hwndMain, "open", targetUtf8[0] ? targetUtf8 : NULL,
				argsUtf8[0] ? argsUtf8 : NULL,
				workdirUtf8[0] ? workdirUtf8 : NULL,
				e->show ? e->show : SW_SHOWNORMAL);
			return 1;
		}
		if (e->mode == 2) {
			char targetUtf8[MAX_PATH];
			char workdirUtf8[MAX_PATH];
			tc_menu_prepare_utf8_arg(e->target, targetUtf8, (int)sizeof(targetUtf8));
			tc_menu_prepare_utf8_arg(e->workdir, workdirUtf8, (int)sizeof(workdirUtf8));
			ShellExecuteUtf8Strict(g_hwndMain, "open", "cmd.exe", targetUtf8[0] ? targetUtf8 : NULL,
				workdirUtf8[0] ? workdirUtf8 : NULL,
				e->show ? e->show : SW_SHOWNORMAL);
			return 1;
		}
		if (e->mode == 4) {
			if (strncmp(e->target, "exe:", 4) == 0) preg_run_action(e->target, g_hwndMain);
			else pact_execute(e->target, g_hwndMain, b_EnglishMenu);
			return 1;
		}
		if (e->mode == 3) {
			return 2;
		}
		return 0;
	}
	return 0;
}

static void tc_menu_normalize_setting_utf8_in_place(char* value, int valueBytes)
{
	WCHAR wbuf[MAX_PATH];
	char utf8[MAX_PATH];
	if (!value || valueBytes <= 0 || value[0] == '\0') return;
	if (tc_utf8_to_utf16(value, wbuf, (int)(sizeof(wbuf) / sizeof(wbuf[0]))) <= 0) return;
	if (tc_utf16_to_utf8(wbuf, utf8, (int)sizeof(utf8)) <= 0) return;
	lstrcpyn(value, utf8, valueBytes);
}

static void tc_menu_prepare_utf8_arg(const char* src, char* dst, int dstBytes)
{
	WCHAR wbuf[MAX_PATH];
	if (!dst || dstBytes <= 0) return;
	dst[0] = '\0';
	if (!src || src[0] == '\0') return;
	lstrcpyn(dst, src, dstBytes);
	if (tc_utf8_to_utf16(dst, wbuf, (int)(sizeof(wbuf) / sizeof(wbuf[0]))) <= 0) {
		dst[0] = '\0';
		return;
	}
	if (tc_utf16_to_utf8(wbuf, dst, dstBytes) <= 0) {
		dst[0] = '\0';
	}
}

static void tc_menu_get_tcapture_path(char* outPath, int outPathLen)
{
	char legacy[MAX_PATH];
	char before[MAX_PATH];
	if (!outPath || outPathLen <= 0) return;
	outPath[0] = '\0';
	GetMyRegStr("TCapture", "Path", outPath, outPathLen, "");
	if (outPath[0] != '\0') {
		lstrcpyn(before, outPath, (int)sizeof(before));
		tc_menu_normalize_setting_utf8_in_place(outPath, outPathLen);
		if (lstrcmp(before, outPath) != 0) SetMyRegStr("TCapture", "Path", outPath);
		return;
	}
	GetMyRegStr("ETC", "TCapturePath", legacy, MAX_PATH, "plugins\\TCapture.exe");
	if (legacy[0] == '\0') strcpy(legacy, "plugins\\TCapture.exe");
	tc_menu_normalize_setting_utf8_in_place(legacy, (int)sizeof(legacy));
	lstrcpyn(outPath, legacy, outPathLen);
	if (tc_menu_is_minimal()) return;
	SetMyRegStr("TCapture", "Path", outPath);
	DelMyReg("ETC", "TCapturePath");
}

static void tc_menu_get_tcalendar_path(char* outPath, int outPathLen)
{
	char before[MAX_PATH];
	BOOL wasMissing = FALSE;
	if (!outPath || outPathLen <= 0) return;
	outPath[0] = '\0';
	GetMyRegStr("TCalendar", "Path", outPath, outPathLen, "");
	if (outPath[0] == '\0') {
		strcpy(outPath, "plugins\\TCalendar.exe");
		wasMissing = TRUE;
	}
	lstrcpyn(before, outPath, (int)sizeof(before));
	tc_menu_normalize_setting_utf8_in_place(outPath, outPathLen);
	if (wasMissing && tc_menu_is_minimal()) return;
	if (wasMissing || lstrcmp(before, outPath) != 0) SetMyRegStr("TCalendar", "Path", outPath);
}

static void tc_menu_get_tcycle_path(char* outPath, int outPathLen)
{
	char before[MAX_PATH];
	BOOL wasMissing = FALSE;
	if (!outPath || outPathLen <= 0) return;
	outPath[0] = '\0';
	GetMyRegStr("TCycle", "Path", outPath, outPathLen, "");
	if (outPath[0] == '\0') {
		strcpy(outPath, "plugins\\TCycle.exe");
		wasMissing = TRUE;
	}
	lstrcpyn(before, outPath, (int)sizeof(before));
	tc_menu_normalize_setting_utf8_in_place(outPath, outPathLen);
	if (wasMissing && tc_menu_is_minimal()) return;
	if (wasMissing || lstrcmp(before, outPath) != 0) SetMyRegStr("TCycle", "Path", outPath);
}

typedef struct {
	char file[MAX_PATH];
	char args[256];
	char workdir[MAX_PATH];
	int showCmd;
} TC_MENU_DELAYED_LAUNCH;

static DWORD WINAPI tc_menu_delayed_launch_thread(LPVOID lp)
{
	TC_MENU_DELAYED_LAUNCH* launch = (TC_MENU_DELAYED_LAUNCH*)lp;
	char fileUtf8[MAX_PATH];
	char argsUtf8[256];
	char workdirUtf8[MAX_PATH];
	if (!launch) return 0;
	Sleep(250);
	tc_menu_prepare_utf8_arg(launch->file, fileUtf8, (int)sizeof(fileUtf8));
	tc_menu_prepare_utf8_arg(launch->args, argsUtf8, (int)sizeof(argsUtf8));
	tc_menu_prepare_utf8_arg(launch->workdir, workdirUtf8, (int)sizeof(workdirUtf8));
	ShellExecuteUtf8Strict(g_hwndMain, "open", fileUtf8[0] ? fileUtf8 : NULL,
		argsUtf8[0] ? argsUtf8 : NULL,
		workdirUtf8[0] ? workdirUtf8 : NULL,
		launch->showCmd ? launch->showCmd : SW_SHOWNORMAL);
	free(launch);
	return 0;
}

static void tc_menu_launch_with_delay(const char* file, const char* args, const char* workdir, int showCmd)
{
	TC_MENU_DELAYED_LAUNCH* launch = (TC_MENU_DELAYED_LAUNCH*)malloc(sizeof(TC_MENU_DELAYED_LAUNCH));
	HANDLE hThread;
	char fileUtf8[MAX_PATH];
	char argsUtf8[256];
	char workdirUtf8[MAX_PATH];
	if (!launch) {
		tc_menu_prepare_utf8_arg(file, fileUtf8, (int)sizeof(fileUtf8));
		tc_menu_prepare_utf8_arg(args, argsUtf8, (int)sizeof(argsUtf8));
		tc_menu_prepare_utf8_arg(workdir, workdirUtf8, (int)sizeof(workdirUtf8));
		ShellExecuteUtf8Strict(g_hwndMain, "open", fileUtf8[0] ? fileUtf8 : NULL,
			argsUtf8[0] ? argsUtf8 : NULL,
			workdirUtf8[0] ? workdirUtf8 : NULL, showCmd ? showCmd : SW_SHOWNORMAL);
		return;
	}
	ZeroMemory(launch, sizeof(TC_MENU_DELAYED_LAUNCH));
	if (file) lstrcpyn(launch->file, file, MAX_PATH);
	if (args) lstrcpyn(launch->args, args, 256);
	if (workdir) lstrcpyn(launch->workdir, workdir, MAX_PATH);
	launch->showCmd = showCmd;
	hThread = CreateThread(NULL, 0, tc_menu_delayed_launch_thread, launch, 0, NULL);
	if (hThread) {
		CloseHandle(hThread);
	}
	else {
		tc_menu_prepare_utf8_arg(launch->file, fileUtf8, (int)sizeof(fileUtf8));
		tc_menu_prepare_utf8_arg(launch->args, argsUtf8, (int)sizeof(argsUtf8));
		tc_menu_prepare_utf8_arg(launch->workdir, workdirUtf8, (int)sizeof(workdirUtf8));
		ShellExecuteUtf8Strict(g_hwndMain, "open", fileUtf8[0] ? fileUtf8 : NULL,
			argsUtf8[0] ? argsUtf8 : NULL,
			workdirUtf8[0] ? workdirUtf8 : NULL, launch->showCmd ? launch->showCmd : SW_SHOWNORMAL);
		free(launch);
	}
}

static BOOL tc_menu_is_fixed_id(UINT id)
{
	return id == IDC_SHOWPROP || id == IDC_SHOWDIR || id == IDC_RESTART || id == IDC_EXIT || id == IDC_REMOVE_DRIVE0;
}

static int tc_menu_find_position_by_id(HMENU hMenu, UINT id)
{
	int i;
	int count = GetMenuItemCount(hMenu);
	for (i = 0; i < count; ++i) {
		MENUITEMINFO mii;
		ZeroMemory(&mii, sizeof(mii));
		mii.cbSize = sizeof(mii);
		mii.fMask = MIIM_ID;
		if (GetMenuItemInfo(hMenu, i, TRUE, &mii) && mii.wID == id) {
			return i;
		}
	}
	return -1;
}

static int tc_menu_append_text(char* dst, int dstLen, int pos, const char* src)
{
	int i = 0;
	if (!dst || dstLen <= 0 || !src) return pos;
	while (src[i] && pos < dstLen - 1) {
		dst[pos++] = src[i++];
	}
	dst[pos] = '\0';
	return pos;
}

static PFN_FormatMenuLabel_Win11 tc_menu_get_format_api(void)
{
	if (!g_menuFormatApiChecked) {
		HMODULE hDll = GetModuleHandleW(L"tcdll-win11.dll");
		if (!hDll) {
			hDll = GetModuleHandleW(L"tcdll.dll");
		}
		if (hDll) {
			g_pfnFormatMenuLabel_Win11 = (PFN_FormatMenuLabel_Win11)GetProcAddress(hDll, "FormatMenuLabel_Win11");
		}
		g_menuFormatApiChecked = TRUE;
	}
	return g_pfnFormatMenuLabel_Win11;
}

static int tc_menu_append_num(char* dst, int dstLen, int pos, int value, int width)
{
	char tmp[32];
	char fmt[8];
	fmt[0] = '%';
	if (width > 0) {
		fmt[1] = '0';
		fmt[2] = (char)('0' + (width % 10));
		fmt[3] = 'd';
		fmt[4] = '\0';
	} else {
		fmt[1] = 'd';
		fmt[2] = '\0';
	}
	wsprintf(tmp, fmt, value);
	return tc_menu_append_text(dst, dstLen, pos, tmp);
}

static void tc_menu_resolve_format_alias(const char* inFormat, char* outFormat, int outLen)
{
	int i;
	int j;
	char tmp[1024];
	if (!outFormat || outLen <= 0) return;
	outFormat[0] = '\0';
	if (!inFormat || !inFormat[0]) return;
	if (_stricmp(inFormat, "@CLOCK") == 0 || _stricmp(inFormat, "@MAIN_FORMAT") == 0 || _stricmp(inFormat, "@TCLOCK_FORMAT") == 0) {
		int useCustom = GetMyRegLong("Format", "Custom", 1);
		GetMyRegStr("Format", useCustom ? "CustomFormat" : "Format", tmp, sizeof(tmp), "");
		/* Single-line normalize for popup menu label rendering. */
		j = 0;
		for (i = 0; tmp[i] && j < outLen - 1; ++i) {
			if (tmp[i] == '\\' && tmp[i + 1] == 'n') {
				outFormat[j++] = ' ';
				++i;
				continue;
			}
			if (tmp[i] == '\r' || tmp[i] == '\n') {
				outFormat[j++] = ' ';
				continue;
			}
			outFormat[j++] = tmp[i];
		}
		outFormat[j] = '\0';
		return;
	}
	lstrcpyn(outFormat, inFormat, outLen);
}

static BOOL tc_menu_match_token(const char* p, const char* token)
{
	int i = 0;
	if (!p || !token) return FALSE;
	while (token[i]) {
		if (p[i] != token[i]) return FALSE;
		++i;
	}
	return TRUE;
}

static void tc_menu_format_label_datetime(const char* format, char* out, int outLen)
{
	SYSTEMTIME st;
	char am[32];
	char pm[32];
	char wk[32];
	int pos = 0;
	const char* p = format;
	static const char* kWeekdayShort[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };

	if (!out || outLen <= 0) return;
	out[0] = '\0';
	if (!format || !format[0]) return;
	{
		PFN_FormatMenuLabel_Win11 pfn = tc_menu_get_format_api();
		if (pfn) {
			BOOL hasTagMarker = FALSE;
			BOOL hasQuote = FALSE;
			const char* q = format;
			while (*q) {
				if (tc_menu_match_token(q, "<%") || tc_menu_match_token(q, "%>")) {
					hasTagMarker = TRUE;
					break;
				}
				if (*q == '"') {
					hasQuote = TRUE;
				}
				q++;
			}
			if (pfn(format, out, outLen) && out[0]) {
				/* Prefer the shared format engine for tag/quote formats, but only when output is valid UTF-8. */
				if (hasTagMarker || hasQuote || strcmp(out, format) != 0) {
					if (tc_menu_is_valid_utf8_text(out)) {
						return;
					}
					/* Non-UTF8 output would hide the menu item at insert stage; fall back to local parser. */
					out[0] = '\0';
				}
			}
		}
	}

	GetLocalTime(&st);
	GetMyRegStr("Format", "AMsymbol", am, sizeof(am), "AM");
	GetMyRegStr("Format", "PMsymbol", pm, sizeof(pm), "PM");
	wk[0] = '\0';
	GetDateFormat(LOCALE_USER_DEFAULT, 0, &st, "ddd", wk, (int)sizeof(wk));
	if (!wk[0]) {
		lstrcpyn(wk, kWeekdayShort[(st.wDayOfWeek <= 6) ? st.wDayOfWeek : 0], (int)sizeof(wk));
	}

	while (*p && pos < outLen - 1) {
		if (*p == '"') {
			const char* q = p + 1;
			while (*q && *q != '"') q++;
			if (*q == '"') {
				p++;
				while (p < q && pos < outLen - 1) {
					out[pos++] = *p++;
				}
				out[pos] = '\0';
				p = q + 1;
				continue;
			}
		}
		if (tc_menu_match_token(p, "yyyy")) {
			pos = tc_menu_append_num(out, outLen, pos, st.wYear, 4);
			p += 4;
		} else if (tc_menu_match_token(p, "yy")) {
			pos = tc_menu_append_num(out, outLen, pos, st.wYear % 100, 2);
			p += 2;
		} else if (tc_menu_match_token(p, "ddd")) {
			pos = tc_menu_append_text(out, outLen, pos, wk);
			p += 3;
		} else if (tc_menu_match_token(p, "dd")) {
			pos = tc_menu_append_num(out, outLen, pos, st.wDay, 2);
			p += 2;
		} else if (tc_menu_match_token(p, "d")) {
			pos = tc_menu_append_num(out, outLen, pos, st.wDay, 0);
			p += 1;
		} else if (tc_menu_match_token(p, "hh")) {
			pos = tc_menu_append_num(out, outLen, pos, st.wHour, 2);
			p += 2;
		} else if (tc_menu_match_token(p, "h")) {
			pos = tc_menu_append_num(out, outLen, pos, st.wHour, 0);
			p += 1;
		} else if (tc_menu_match_token(p, "nn")) {
			pos = tc_menu_append_num(out, outLen, pos, st.wMinute, 2);
			p += 2;
		} else if (tc_menu_match_token(p, "n")) {
			pos = tc_menu_append_num(out, outLen, pos, st.wMinute, 0);
			p += 1;
		} else if (tc_menu_match_token(p, "ss")) {
			pos = tc_menu_append_num(out, outLen, pos, st.wSecond, 2);
			p += 2;
		} else if (tc_menu_match_token(p, "s")) {
			pos = tc_menu_append_num(out, outLen, pos, st.wSecond, 0);
			p += 1;
		} else if (tc_menu_match_token(p, "mm")) {
			pos = tc_menu_append_num(out, outLen, pos, st.wMonth, 2);
			p += 2;
		} else if (tc_menu_match_token(p, "m")) {
			pos = tc_menu_append_num(out, outLen, pos, st.wMonth, 0);
			p += 1;
		} else if (tc_menu_match_token(p, "tt")) {
			pos = tc_menu_append_text(out, outLen, pos, (st.wHour < 12) ? am : pm);
			p += 2;
		} else {
			out[pos++] = *p++;
			out[pos] = '\0';
		}
	}
}

static void tc_menu_resolve_label_text(int itemIndex, const char* plainLabel, const char* labelFormat, int intervalSec, char* out, int outLen)
{
	TC_MENU_LABEL_CACHE* cache;
	DWORD now;
	DWORD waitMs;
	char effectiveFormat[1024];

	if (!out || outLen <= 0) return;
	out[0] = '\0';
	effectiveFormat[0] = '\0';
	tc_menu_resolve_format_alias(labelFormat, effectiveFormat, (int)sizeof(effectiveFormat));
	if (!effectiveFormat[0] || itemIndex < 1 || itemIndex >= TC_MENU_LABEL_CACHE_MAX) {
		lstrcpyn(out, plainLabel ? plainLabel : "", outLen);
		return;
	}

	cache = &g_menuLabelCache[itemIndex];
	if (intervalSec < 0) intervalSec = 0;
	if (intervalSec > 86400) intervalSec = 86400;
	now = GetTickCount();
	waitMs = (DWORD)(intervalSec * 1000);

	if (cache->valid &&
		cache->intervalSec == intervalSec &&
		strcmp(cache->format, effectiveFormat) == 0 &&
		(intervalSec > 0) &&
		(now - cache->tick) < waitMs) {
		lstrcpyn(out, cache->text, outLen);
		return;
	}

	tc_menu_format_label_datetime(effectiveFormat, cache->text, (int)sizeof(cache->text));
	if (!cache->text[0]) {
		lstrcpyn(cache->text, plainLabel ? plainLabel : "", (int)sizeof(cache->text));
	}
	lstrcpyn(cache->format, effectiveFormat, (int)sizeof(cache->format));
	cache->intervalSec = intervalSec;
	cache->tick = now;
	cache->valid = TRUE;
	lstrcpyn(out, cache->text, outLen);
}

// The main UI thread owns the handle; its existing timer polls without blocking Explorer.
static HANDLE g_menuSyncProcess;

void MenuCloseTimeSync(void)
{
    if (g_menuSyncProcess) CloseHandle(g_menuSyncProcess);
    g_menuSyncProcess = NULL;
}

static void menu_report_sync(HWND window, DWORD error)
{
    WCHAR details[512] = {0}, text[1024];
    if (!error) {
        MessageBoxW(window, MyStringW(IDS_TIMESYNC_DONE), MyStringW(IDS_TIMESYNC), MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST);
        return;
    }
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        NULL, error, 0, details, _countof(details), NULL);
    swprintf_s(text, _countof(text), MyStringW(IDS_TIMESYNC_FAILED), error, details);
    MessageBoxW(window, text, MyStringW(IDS_TIMESYNC), MB_OK | MB_ICONERROR | MB_SETFOREGROUND | MB_TOPMOST);
}

static void menu_poll_sync(HWND window)
{
    DWORD status, error = 0;
    if (!g_menuSyncProcess) return;
    status = WaitForSingleObject(g_menuSyncProcess, 0);
    if (status == WAIT_TIMEOUT) return;
    if (status == WAIT_FAILED || !GetExitCodeProcess(g_menuSyncProcess, &error)) error = GetLastError();
    MenuCloseTimeSync(); // Release before reporting so nested UI cannot reuse a stale handle.
    menu_report_sync(window, error);
}

static void menu_start_sync(HWND window)
{
    WCHAR path[MAX_PATH];
    UINT length;
    SHELLEXECUTEINFOW execute = {sizeof(execute)};
    if (g_menuSyncProcess) {
        MessageBoxW(window, MyStringW(IDS_TIMESYNC_BUSY), MyStringW(IDS_TIMESYNC), MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST);
        return;
    }
    length = GetSystemDirectoryW(path, _countof(path));
    if (!length || length + _countof(L"\\w32tm.exe") > _countof(path)) {
        menu_report_sync(window, length ? ERROR_BUFFER_OVERFLOW : GetLastError());
        return;
    }
    lstrcatW(path, L"\\w32tm.exe");
    execute.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    execute.hwnd = window;
    execute.lpVerb = L"runas";
    execute.lpFile = path;
    execute.lpParameters = L"/resync";
    execute.nShow = SW_HIDE;
    if (!ShellExecuteExW(&execute)) {
        DWORD error = GetLastError();
        if (error != ERROR_CANCELLED) menu_report_sync(window, error);
        return;
    }
    if (!execute.hProcess) { menu_report_sync(window, ERROR_INVALID_HANDLE); return; }
    g_menuSyncProcess = execute.hProcess;
}

typedef struct MENU_POPUP_LOOKUP {
    HMENU menu;
    HWND window;
} MENU_POPUP_LOOKUP;

static BOOL CALLBACK menu_match_popup(HWND window, LPARAM data)
{
    MENU_POPUP_LOOKUP* lookup = (MENU_POPUP_LOOKUP*)data;
    MENUBARINFO info = { sizeof(info) };
    if (GetMenuBarInfo(window, OBJID_CLIENT, 0, &info) && info.hMenu == lookup->menu) {
        lookup->window = window;
        return FALSE;
    }
    return TRUE;
}

static LRESULT CALLBACK menu_draw_popup(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
    UINT_PTR id, DWORD_PTR data)
{
    UNREFERENCED_PARAMETER(data);
    if (message == WM_NCDESTROY) RemoveWindowSubclass(window, menu_draw_popup, id);
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_PAINT && !wParam) {
        RECT client;
        HDC screen, memory;
        HBITMAP bitmap, previous;
        PAINTSTRUCT paint;
        if (!GetClientRect(window, &client) || client.right <= 0 || client.bottom <= 0)
            return DefSubclassProc(window, message, wParam, lParam);
        screen = GetDC(window);
        if (!screen) return DefSubclassProc(window, message, wParam, lParam);
        memory = CreateCompatibleDC(screen);
        bitmap = memory ? CreateCompatibleBitmap(screen, client.right, client.bottom) : NULL;
        previous = bitmap ? (HBITMAP)SelectObject(memory, bitmap) : NULL;
        ReleaseDC(window, screen);
        if (!previous || previous == (HBITMAP)HGDI_ERROR) {
            if (bitmap) DeleteObject(bitmap);
            if (memory) DeleteDC(memory);
            return DefSubclassProc(window, message, wParam, lParam);
        }
        // Keep native theme/selection drawing, but present the finished update in one transfer.
        screen = BeginPaint(window, &paint);
        DefSubclassProc(window, WM_PRINTCLIENT, (WPARAM)memory, PRF_CLIENT | PRF_ERASEBKGND);
        if (screen) BitBlt(screen, paint.rcPaint.left, paint.rcPaint.top,
            paint.rcPaint.right - paint.rcPaint.left, paint.rcPaint.bottom - paint.rcPaint.top,
            memory, paint.rcPaint.left, paint.rcPaint.top, SRCCOPY);
        EndPaint(window, &paint);
        SelectObject(memory, previous);
        DeleteObject(bitmap);
        DeleteDC(memory);
        return 0;
    }
    return DefSubclassProc(window, message, wParam, lParam);
}

static void menu_update_label(HMENU menu, UINT command, const char* text)
{
    WCHAR next[1024], current[1024];
    MENUITEMINFOW info = { sizeof(info) };
    MENU_POPUP_LOOKUP lookup = { menu, NULL };
    RECT before, after, row;
    HRGN pending = NULL, changed = NULL;
    int position;
    BOOL clipped = FALSE;
    if (!tc_menu_utf8_to_wide_strict(text, next, _countof(next))) return;
    info.fMask = MIIM_STRING;
    info.dwTypeData = current;
    info.cch = _countof(current);
    if (!GetMenuItemInfoW(menu, command, FALSE, &info) || lstrcmpW(current, next) == 0) return;
    // Match only this thread's native popup; submenu/Explorer windows remain untouched.
    EnumThreadWindows(GetCurrentThreadId(), menu_match_popup, (LPARAM)&lookup);
    if (lookup.window && SetWindowSubclass(lookup.window, menu_draw_popup, (UINT_PTR)menu_draw_popup, 0)) {
        position = tc_menu_find_position_by_id(menu, command);
        if (position >= 0 && GetWindowRect(lookup.window, &before) && GetMenuItemRect(NULL, menu, position, &row)) {
            MapWindowPoints(NULL, lookup.window, (POINT*)&row, 2);
            pending = CreateRectRgn(0, 0, 0, 0);
            changed = CreateRectRgnIndirect(&row);
            clipped = pending && changed && GetUpdateRgn(lookup.window, pending, FALSE) != ERROR;
        }
    }
    // Change only text: retain checks, disabled/default/highlight state, IDs and item data.
    info.dwTypeData = next;
    info.cch = lstrlenW(next);
    if (SetMenuItemInfoW(menu, command, FALSE, &info) && clipped &&
        GetWindowRect(lookup.window, &after) && EqualRect(&before, &after)) {
        // Preserve pending hover paints; unchanged geometry needs only the changed row.
        if (CombineRgn(pending, pending, changed, RGN_OR) != ERROR) {
            ValidateRect(lookup.window, NULL);
            InvalidateRgn(lookup.window, pending, FALSE);
        }
    }
    if (changed) DeleteObject(changed);
    if (pending) DeleteObject(pending);
}

void MenuOnTimerTick(HWND hwnd)
{
	int i;
	menu_poll_sync(hwnd);
	tc_menu_alarm_tick_all();
	UNREFERENCED_PARAMETER(hwnd);
	if (!g_menuPopupActive || !hPopupMenu) return;
	for (i = 0; i < g_menuLiveCount; ++i) {
		char text[256];
		TC_MENU_LIVE_ENTRY* e = &g_menuLiveEntries[i];
		text[0] = '\0';
		tc_menu_resolve_label_text(e->itemIndex, e->plainLabel, e->format, e->intervalSec, text, (int)sizeof(text));
		if (text[0]) {
			menu_update_label(hPopupMenu, e->cmdId, text);
		}
	}
	for (i = 0; i < g_menuAlarmCount; ++i) {
		char alarmText[256];
		TC_MENU_ALARM_ENTRY* e2 = &g_menuAlarmEntries[i];
		alarmText[0] = '\0';
		tc_menu_alarm_format_label(e2, alarmText, (int)sizeof(alarmText));
		if (alarmText[0]) {
			menu_update_label(hPopupMenu, e2->id, alarmText);
		}
	}
}

static void tc_menu_default_param_for_action(const char* action, char* out, int outLen)
{
	if (!action || !out || outLen <= 0) return;
	out[0] = '\0';
	if (_stricmp(action, "taskmgr") == 0) { lstrcpyn(out, "taskmgr", outLen); return; }
	if (_stricmp(action, "cmd") == 0) { lstrcpyn(out, "/k cd \\ ", outLen); return; }
	if (_stricmp(action, "alarm_clock") == 0) { lstrcpyn(out, "ms-clock:", outLen); return; }
	if (_stricmp(action, "control_panel") == 0) { lstrcpyn(out, "control", outLen); return; }
	if (_stricmp(action, "power_options") == 0) { lstrcpyn(out, "control /name Microsoft.PowerOptions /page pageGlobalSettings", outLen); return; }
	if (_stricmp(action, "network_connections") == 0) { lstrcpyn(out, "control ncpa.cpl", outLen); return; }
	if (_stricmp(action, "settings_home") == 0) { lstrcpyn(out, "ms-settings:", outLen); return; }
	if (_stricmp(action, "settings_network") == 0) { lstrcpyn(out, "ms-settings:network-status", outLen); return; }
	if (_stricmp(action, "settings_datetime") == 0) { lstrcpyn(out, "ms-settings:dateandtime", outLen); return; }
}

static const char* tc_menu_default_exec_type_for_action(const char* action)
{
	if (!action || !action[0]) return "builtin";
	if (_stricmp(action, "cmd") == 0) return "commandline";
	if (_stricmp(action, "pullback") == 0) return "builtin";
	if (_stricmp(action, "remove_drive_dynamic") == 0) return "builtin";
	/* Safe external-launch candidates first. */
	if (_stricmp(action, "taskmgr") == 0) return "shell";
	if (_stricmp(action, "alarm_clock") == 0) return "shell";
	if (_stricmp(action, "control_panel") == 0) return "shell";
	if (_stricmp(action, "power_options") == 0) return "shell";
	if (_stricmp(action, "network_connections") == 0) return "shell";
	if (_stricmp(action, "settings_home") == 0) return "shell";
	if (_stricmp(action, "settings_network") == 0) return "shell";
	if (_stricmp(action, "settings_datetime") == 0) return "shell";
	return "builtin";
}

static int tc_menu_is_english_ui(void)
{
	extern BOOL b_EnglishMenu;
	extern int Language_Offset;
	if (Language_Offset == LANGUAGE_OFFSET_ENGLISH) return 1;
	if (Language_Offset == LANGUAGE_OFFSET_JAPANESE) return 0;
	return b_EnglishMenu ? 1 : 0;
}

static BOOL tc_menu_get_default_item(int index, char* type, int typeLen, char* action, int actionLen, int* enabled)
{
	/* Seed preset actions as builtins; explicit external commands remain user-configurable. */
	static const char* kType[] = {
		"separator",
		"builtin", "builtin", "builtin", "builtin",
		"separator",
		"builtin", "builtin", "builtin",
		"separator",
		"builtin", "builtin", "builtin",
		"separator",
		"builtin",
		"separator"
	};
	static const char* kAction[] = {
		"",
		"taskmgr", "cmd", "alarm_clock", "pullback",
		"",
		"control_panel", "power_options", "network_connections",
		"",
		"settings_home", "settings_network", "settings_datetime",
		"",
		"remove_drive_dynamic",
		""
	};
	int n = (int)(sizeof(kType) / sizeof(kType[0]));
	if (index < 1 || index > n) {
		return FALSE;
	}
	lstrcpyn(type, kType[index - 1], typeLen);
	lstrcpyn(action, kAction[index - 1], actionLen);
	*enabled = 1;
	return TRUE;
}

static const char* tc_menu_default_label_for_action(const char* action)
{
	const char* pluginLabel = pact_get_label(action, b_EnglishMenu);
	if (!pluginLabel) pluginLabel = preg_get_label(action);
	if (pluginLabel) return pluginLabel;
	if (!action || !action[0]) return "";
	if (_stricmp(action, "taskmgr") == 0) return MyStringUTF8(IDS_TASKMGR);
	if (_stricmp(action, "cmd") == 0) return MyStringUTF8(IDS_CMD);
	if (_stricmp(action, "alarm_clock") == 0) return MyStringUTF8(IDS_ALARM_CLOCK);
	if (_stricmp(action, "pullback") == 0) return MyStringUTF8(IDS_PULLBACK);
	if (_stricmp(action, "show_desktop") == 0) return MyStringUTF8(IDS_SHOW_DESKTOP);
	if (_stricmp(action, "restart_explorer") == 0) return MyStringUTF8(IDS_RESTART_EXPLORER);
	if (_stricmp(action, "control_panel") == 0) return MyStringUTF8(IDS_CONTROLPNL);
	if (_stricmp(action, "power_options") == 0) return MyStringUTF8(IDS_POWERPNL);
	if (_stricmp(action, "network_connections") == 0) return MyStringUTF8(IDS_NETWORKPNL);
	if (_stricmp(action, "settings_home") == 0) return MyStringUTF8(IDS_SETTING);
	if (_stricmp(action, "settings_network") == 0) return MyStringUTF8(IDS_NETWORKSTG);
	if (_stricmp(action, "settings_datetime") == 0) return MyStringUTF8(IDS_PROPDATE);
	if (_stricmp(action, "time_sync") == 0) return MyStringUTF8(IDS_TIMESYNC);
	if (_stricmp(action, "settings_datausage") == 0) return MyStringUTF8(IDS_DATAUSAGE);
	if (_stricmp(action, "tcard_open") == 0) return MyStringUTF8(IDS_TCARD_OPEN);
	if (_stricmp(action, "tcalendar_open") == 0) return MyStringUTF8(IDS_TCAL_OPEN);
	if (_stricmp(action, "tcapture_settings") == 0) return MyStringUTF8(IDS_TCAP_SETTING);
	if (_stricmp(action, "tcapture_capture") == 0) return MyStringUTF8(IDS_TCAP_CAPTURE);
	if (_stricmp(action, "tcycle_open") == 0) return MyStringUTF8(IDS_TCYC_OPEN);
	if (_stricmp(action, "control_datetime") == 0) return MyStringUTF8(IDS_CONTROLDATE);
	if (_stricmp(action, "remove_drive_dynamic") == 0) return MyStringUTF8(IDS_ABOUTRMVDRV);
	return action;
}

static BOOL tc_menu_action_to_command(const char* action, UINT* outId)
{
	if (!action || !outId) return FALSE;
	if (_stricmp(action, "taskmgr") == 0) { *outId = IDC_TASKMAN; return TRUE; }
	if (_stricmp(action, "cmd") == 0) { *outId = IDC_CMD; return TRUE; }
	if (_stricmp(action, "alarm_clock") == 0) { *outId = IDC_ALARM_CLOCK; return TRUE; }
	if (_stricmp(action, "pullback") == 0) { *outId = IDC_PULLBACK; return TRUE; }
	if (_stricmp(action, "show_desktop") == 0) { *outId = IDC_SHOW_DESKTOP; return TRUE; }
	if (_stricmp(action, "restart_explorer") == 0) { *outId = IDC_RESTART_EXPLORER; return TRUE; }
	if (_stricmp(action, "control_panel") == 0) { *outId = IDC_CONTROLPNL; return TRUE; }
	if (_stricmp(action, "power_options") == 0) { *outId = IDC_POWERPNL; return TRUE; }
	if (_stricmp(action, "network_connections") == 0) { *outId = IDC_NETWORKPNL; return TRUE; }
	if (_stricmp(action, "settings_home") == 0) { *outId = IDC_SETTING; return TRUE; }
	if (_stricmp(action, "settings_network") == 0) { *outId = IDC_NETWORKSTG; return TRUE; }
	if (_stricmp(action, "settings_datetime") == 0) { *outId = IDC_DATETIME_Win10; return TRUE; }
	if (_stricmp(action, "time_sync") == 0) { *outId = IDC_TIMESYNC; return TRUE; }
	if (_stricmp(action, "settings_datausage") == 0) { *outId = IDC_DATAUSAGE; return TRUE; }
	if (_stricmp(action, "tcard_open") == 0) { *outId = IDC_TCARD_OPEN; return TRUE; }
	if (_stricmp(action, "tcalendar_open") == 0) { *outId = IDC_TCAL_OPEN; return TRUE; }
	if (_stricmp(action, "tcapture_settings") == 0) { *outId = IDC_TCAP_SETTINGS; return TRUE; }
	if (_stricmp(action, "tcapture_capture") == 0) { *outId = IDC_TCAP_CAPTURE; return TRUE; }
	if (_stricmp(action, "tcycle_open") == 0) { *outId = IDC_TCYC_OPEN; return TRUE; }
	if (_stricmp(action, "control_datetime") == 0) { *outId = IDC_CONTROLDATE; return TRUE; }
	if (_stricmp(action, "remove_drive_dynamic") == 0) { *outId = IDC_REMOVE_DRIVE0; return TRUE; }
	return FALSE;
}

static void tc_menu_prune_to_fixed(HMENU hMenu)
{
	int i;
	for (i = GetMenuItemCount(hMenu) - 1; i >= 0; --i) {
		MENUITEMINFO mii;
		ZeroMemory(&mii, sizeof(mii));
		mii.cbSize = sizeof(mii);
		mii.fMask = MIIM_ID | MIIM_SUBMENU | MIIM_FTYPE;
		if (!GetMenuItemInfo(hMenu, i, TRUE, &mii)) {
			continue;
		}
		if (mii.hSubMenu != NULL) {
			continue; /* keep Language submenu */
		}
		if (mii.fType & MFT_SEPARATOR) {
			continue; /* keep fixed separators layout */
		}
		if (tc_menu_is_fixed_id(mii.wID)) {
			continue;
		}
		RemoveMenu(hMenu, i, MF_BYPOSITION);
	}
}

static void tc_menu_normalize_separators(HMENU hMenu)
{
	int i;
	BOOL prevSep = TRUE;
	for (i = 0; i < GetMenuItemCount(hMenu); ) {
		MENUITEMINFO mii;
		BOOL isSep;
		ZeroMemory(&mii, sizeof(mii));
		mii.cbSize = sizeof(mii);
		mii.fMask = MIIM_FTYPE;
		if (!GetMenuItemInfo(hMenu, i, TRUE, &mii)) {
			++i;
			continue;
		}
		isSep = (mii.fType & MFT_SEPARATOR) ? TRUE : FALSE;
		if (isSep && prevSep) {
			RemoveMenu(hMenu, i, MF_BYPOSITION);
			continue;
		}
		prevSep = isSep;
		++i;
	}
	for (i = GetMenuItemCount(hMenu) - 1; i >= 0; --i) {
		MENUITEMINFO mii;
		ZeroMemory(&mii, sizeof(mii));
		mii.cbSize = sizeof(mii);
		mii.fMask = MIIM_FTYPE;
		if (!GetMenuItemInfo(hMenu, i, TRUE, &mii)) {
			continue;
		}
		if ((mii.fType & MFT_SEPARATOR) == 0) {
			break;
		}
		RemoveMenu(hMenu, i, MF_BYPOSITION);
	}
}


static void tc_menu_ensure_prop_showdir_order(HMENU hMenu)
{
	int propPos;
	int dirPos;
	WCHAR propLabelW[1024];
	WCHAR dirLabelW[1024];
	WCHAR fallbackW[256];
	int insertPos;
	propPos = tc_menu_find_position_by_id(hMenu, IDC_SHOWPROP);
	dirPos = tc_menu_find_position_by_id(hMenu, IDC_SHOWDIR);
	if (propPos < 0 || dirPos < 0 || propPos < dirPos) {
		return;
	}
	propLabelW[0] = L'\0';
	dirLabelW[0] = L'\0';
	GetMenuStringW(hMenu, IDC_SHOWPROP, propLabelW, (int)(sizeof(propLabelW) / sizeof(propLabelW[0])), MF_BYCOMMAND);
	GetMenuStringW(hMenu, IDC_SHOWDIR, dirLabelW, (int)(sizeof(dirLabelW) / sizeof(dirLabelW[0])), MF_BYCOMMAND);
	if (!propLabelW[0] && tc_menu_utf8_to_wide_strict(MyStringUTF8(IDS_PROPERTY), fallbackW, (int)(sizeof(fallbackW) / sizeof(fallbackW[0])))) {
		lstrcpynW(propLabelW, fallbackW, (int)(sizeof(propLabelW) / sizeof(propLabelW[0])));
	}
	if (!dirLabelW[0] && tc_menu_utf8_to_wide_strict(MyStringUTF8(IDS_OPENTCFOLDER), fallbackW, (int)(sizeof(fallbackW) / sizeof(fallbackW[0])))) {
		lstrcpynW(dirLabelW, fallbackW, (int)(sizeof(dirLabelW) / sizeof(dirLabelW[0])));
	}
	DeleteMenu(hMenu, IDC_SHOWPROP, MF_BYCOMMAND);
	DeleteMenu(hMenu, IDC_SHOWDIR, MF_BYCOMMAND);
	insertPos = tc_menu_find_position_by_id(hMenu, IDC_RESTART);
	if (insertPos < 0) insertPos = GetMenuItemCount(hMenu);
	InsertMenuW(hMenu, insertPos, MF_BYPOSITION | MF_STRING, IDC_SHOWPROP, propLabelW);
	InsertMenuW(hMenu, insertPos + 1, MF_BYPOSITION | MF_STRING, IDC_SHOWDIR, dirLabelW);
}

typedef struct {
	char data[TC_MENU_SECTION_CACHE_BYTES];
	BOOL isUtf8;
	int count;
} TC_MENU_SECTION_CACHE;

static void tc_menu_section_cache_init(TC_MENU_SECTION_CACHE* cache)
{
	if (!cache) return;
	cache->data[0] = '\0';
	cache->data[1] = '\0';
	cache->isUtf8 = FALSE;
	cache->count = 0;
}

static void tc_menu_section_cache_load(TC_MENU_SECTION_CACHE* cache)
{
	if (!cache) return;
	tc_menu_section_cache_init(cache);
	if (!g_inifile[0]) return;
	tc_ini_utf8_detect_file(g_inifile, &cache->isUtf8, NULL);
	cache->count = tc_ini_utf8_read_section_multisz(g_inifile, TC_MENU_SECTION, cache->data, (int)sizeof(cache->data));
}

static const char* tc_menu_section_cache_find(const TC_MENU_SECTION_CACHE* cache, const char* key)
{
	const char* p;
	if (!cache || !key || !key[0] || cache->count <= 0) return NULL;
	p = cache->data;
	while (*p) {
		int i = 0;
		int eq = -1;
		while (p[i]) {
			if (p[i] == '=') {
				eq = i;
				break;
			}
			++i;
		}
		if (eq > 0 && (int)lstrlen(key) == eq && _strnicmp(p, key, eq) == 0) {
			return p + eq + 1;
		}
		p += lstrlen(p) + 1;
	}
	return NULL;
}

static BOOL tc_menu_try_get_utf8hex_value(const TC_MENU_SECTION_CACHE* cache, const char* key, char* out, int outBytes)
{
	char hexKey[128];
	const char* hex;
	if (!cache || !cache->isUtf8 || !key || !key[0] || !out || outBytes <= 0) return FALSE;
	if (!tc_menu_should_keep_utf8_value(key)) return FALSE;
	lstrcpyn(hexKey, key, (int)sizeof(hexKey));
	if (lstrlen(hexKey) + 7 >= (int)sizeof(hexKey)) return FALSE;
	lstrcat(hexKey, "Utf8Hex");
	hex = tc_menu_section_cache_find(cache, hexKey);
	if (!hex || !hex[0]) return FALSE;
	return tc_menu_try_decode_utf8_hex(hex, out, outBytes);
}

static int tc_menu_section_cache_get_long(const TC_MENU_SECTION_CACHE* cache, const char* key, int defval)
{
	const char* s = tc_menu_section_cache_find(cache, key);
	int sign = 1;
	int v = 0;
	if (!s || !*s) return defval;
	if (*s == '-') {
		sign = -1;
		++s;
	}
	while (*s >= '0' && *s <= '9') {
		v = v * 10 + (int)(*s - '0');
		++s;
	}
	return v * sign;
}

static void tc_menu_section_cache_get_str(const TC_MENU_SECTION_CACHE* cache, const char* key, char* out, int outBytes, const char* defval)
{
	const char* s;
	if (!out || outBytes <= 0) return;
	s = tc_menu_section_cache_find(cache, key);
	if (s) {
		if (!tc_menu_should_keep_utf8_value(key) || !s[0] || tc_menu_is_valid_utf8_text(s)) {
			lstrcpyn(out, s, outBytes);
			/* Keep UTF-8 bytes from UTF-8 cache as-is; textual fields already use UTF-8-safe consumers,
			 * and non-text control keys are ASCII-token contracts. */
			return;
		}
		if (tc_menu_try_get_utf8hex_value(cache, key, out, outBytes)) {
			return;
		}
		lstrcpyn(out, s, outBytes);
		/* Keep UTF-8 bytes from UTF-8 cache as-is; textual fields already use UTF-8-safe consumers,
		 * and non-text control keys are ASCII-token contracts. */
	} else {
		if (tc_menu_try_get_utf8hex_value(cache, key, out, outBytes)) {
			return;
		}
		lstrcpyn(out, defval ? defval : "", outBytes);
	}
}

static BOOL tc_menu_is_custom_enabled(void)
{
	return GetMyRegLong(TC_MENU_SECTION, "MenuCustomEnabled", 1) ? TRUE : FALSE;
}

static BOOL tc_menu_has_section_header(const char* section)
{
	HANDLE hFile;
	DWORD fileSize;
	DWORD readBytes = 0;
	char* buf = NULL;
	BOOL found = FALSE;
	int sectionLen;
	DWORD i = 0;
	if (!section || !section[0] || !g_inifile[0]) return FALSE;
	sectionLen = lstrlen(section);
	{
		wchar_t wIniPath[MAX_PATH];
		if (tc_utf8_to_utf16(g_inifile, wIniPath, (int)(sizeof(wIniPath) / sizeof(wIniPath[0]))) <= 0) return FALSE;
		hFile = CreateFileW(wIniPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
			OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	}
	if (hFile == INVALID_HANDLE_VALUE) return FALSE;
	fileSize = GetFileSize(hFile, NULL);
	if (fileSize == INVALID_FILE_SIZE || fileSize == 0) {
		CloseHandle(hFile);
		return FALSE;
	}
	buf = (char*)malloc((size_t)fileSize + 1);
	if (!buf) {
		CloseHandle(hFile);
		return FALSE;
	}
	if (!ReadFile(hFile, buf, fileSize, &readBytes, NULL) || readBytes == 0) {
		free(buf);
		CloseHandle(hFile);
		return FALSE;
	}
	buf[readBytes] = '\0';
	if (readBytes >= 3 && (unsigned char)buf[0] == 0xEF &&
		(unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF) i = 3;
	while (i < readBytes) {
		DWORD ls = i;
		DWORD le = i;
		while (le < readBytes && buf[le] != '\r' && buf[le] != '\n') ++le;
		{
			DWORD s = ls;
			DWORD e = le;
			while (s < e && (buf[s] == ' ' || buf[s] == '\t')) ++s;
			while (e > s && (buf[e - 1] == ' ' || buf[e - 1] == '\t')) --e;
			if (e > s + 2 && buf[s] == '[' && buf[e - 1] == ']') {
				int n = (int)(e - s - 2);
				if (n == sectionLen) {
					char secName[128];
					if (n >= (int)sizeof(secName)) n = (int)sizeof(secName) - 1;
					memcpy(secName, buf + s + 1, n);
					secName[n] = '\0';
					if (_stricmp(secName, section) == 0) {
						found = TRUE;
						break;
					}
				}
			}
		}
		i = le;
		if (i < readBytes && buf[i] == '\r') ++i;
		if (i < readBytes && buf[i] == '\n') ++i;
	}
	free(buf);
	CloseHandle(hFile);
	return found;
}

static int tc_menu_is_valid_mode_value(const char* mode)
{
	if (!mode || !mode[0]) return 0;
	if (_stricmp(mode, "builtin") == 0) return 1;
	if (_stricmp(mode, "shell") == 0) return 1;
	if (_stricmp(mode, "commandline") == 0) return 1;
	if (_stricmp(mode, "passive") == 0) return 1;
	if (_stricmp(mode, "separator") == 0) return 1;
	if (_stricmp(mode, "alarm") == 0) return 1;
	return 0;
}

static void tc_menu_derive_mode_from_legacy_keys(int index, char* outMode, int outLen)
{
	char key[64];
	char type[64];
	char execType[64];
	char action[128];
	outMode[0] = '\0';
	type[0] = '\0';
	execType[0] = '\0';
	action[0] = '\0';

	wsprintf(key, "Item%dType", index);
	GetMyRegStr(TC_MENU_SECTION, key, type, (int)sizeof(type), "");
	wsprintf(key, "Item%dExecType", index);
	GetMyRegStr(TC_MENU_SECTION, key, execType, (int)sizeof(execType), "");
	wsprintf(key, "Item%dAction", index);
	GetMyRegStr(TC_MENU_SECTION, key, action, (int)sizeof(action), "");

	if (_stricmp(type, "separator") == 0 || _stricmp(type, "passive") == 0 || _stricmp(type, "alarm") == 0) {
		lstrcpyn(outMode, type, outLen);
		return;
	}
	if (_stricmp(type, "command") == 0) {
		if (tc_menu_is_valid_mode_value(execType) && _stricmp(execType, "passive") != 0 &&
			_stricmp(execType, "separator") != 0 && _stricmp(execType, "alarm") != 0) {
			lstrcpyn(outMode, execType, outLen);
			return;
		}
		lstrcpyn(outMode, tc_menu_default_exec_type_for_action(action), outLen);
		return;
	}
	if (tc_menu_is_valid_mode_value(type)) {
		lstrcpyn(outMode, type, outLen);
	}
}

void MenuCustomMigrateLegacyModeKeys(void)
{
	int i;
	int migrated = 0;
	int labelMigrated = 0;
	int deleted = 0;

	/* TEMP MIGRATION (remove after 2026-03-31):
	   Rescue old ItemNType/ItemNExecType into ItemNMode and ItemNLabel into ItemNLabelFormat.
	   Keep legacy ItemNLabel keys for fallback safety in property UI. */
	if (!tc_menu_has_section_header(TC_MENU_SECTION)) {
		return;
	}

	/* ItemCount is obsolete; inspect every supported legacy row independently. */
	for (i = 1; i <= TC_MENU_CUSTOM_MAX_ITEMS; ++i) {
		char key[64];
		char mode[64];
		char recovered[64];
		char label[256];
		char labelFmt[256];

		mode[0] = '\0';
		recovered[0] = '\0';
		label[0] = '\0';
		labelFmt[0] = '\0';

		wsprintf(key, "Item%dMode", i);
		GetMyRegStr(TC_MENU_SECTION, key, mode, (int)sizeof(mode), "");
		if (!tc_menu_is_valid_mode_value(mode)) {
			tc_menu_derive_mode_from_legacy_keys(i, recovered, (int)sizeof(recovered));
			if (tc_menu_is_valid_mode_value(recovered)) {
				SetMyRegStr(TC_MENU_SECTION, key, recovered);
				++migrated;
			}
		}

		wsprintf(key, "Item%dLabel", i);
		GetMyRegStr(TC_MENU_SECTION, key, label, (int)sizeof(label), "");
		wsprintf(key, "Item%dLabelFormat", i);
		GetMyRegStr(TC_MENU_SECTION, key, labelFmt, (int)sizeof(labelFmt), "");
		if (!labelFmt[0] && label[0]) {
			SetMyRegStr(TC_MENU_SECTION, key, label);
			++labelMigrated;
		}

		wsprintf(key, "Item%dType", i);
		if (DelMyReg(TC_MENU_SECTION, key)) ++deleted;
		wsprintf(key, "Item%dExecType", i);
		if (DelMyReg(TC_MENU_SECTION, key)) ++deleted;
	}

	if (b_NormalLog && (migrated > 0 || labelMigrated > 0 || deleted > 0)) {
		char msg[192];
		wsprintf(msg, "[menu.c][MenuCustomMigrateLegacyModeKeys] mode_migrated=%d label_migrated=%d deleted_legacy_keys=%d", migrated, labelMigrated, deleted);
		WriteNormalLog(msg);
	}
}

static void tc_menu_ensure_ini_defaults(void)
{
	int i;
	if (tc_menu_is_minimal()) {
		return;
	}
	if (tc_menu_has_section_header(TC_MENU_SECTION)) {
		return;
	}
	SetMyRegLong(TC_MENU_SECTION, "MenuCustomEnabled", 1);
	for (i = 1; i <= 16; ++i) {
		char key[64];
		char type[32];
		char action[64];
		int enabled = 1;
		const char* defaultLabel;
		type[0] = '\0';
		action[0] = '\0';
		tc_menu_get_default_item(i, type, (int)sizeof(type), action, (int)sizeof(action), &enabled);
		wsprintf(key, "Item%dMode", i);
		SetMyRegStr(TC_MENU_SECTION, key, type);
		wsprintf(key, "Item%dEnabled", i);
		SetMyRegLong(TC_MENU_SECTION, key, enabled);
		if (_stricmp(type, "builtin") == 0) {
			char labelFormat[512];
			wsprintf(key, "Item%dAction", i);
			SetMyRegStr(TC_MENU_SECTION, key, action);
			defaultLabel = tc_menu_default_label_for_action(action);
			wsprintf(key, "Item%dLabelFormat", i);
			sprintf_s(labelFormat, sizeof(labelFormat), "\"%s\"", defaultLabel);
			SetMyRegStr(TC_MENU_SECTION, key, labelFormat);
		}
	}
	{
		char key[64];
		int en = tc_menu_is_english_ui();
		wsprintf(key, "Item%dMode", 17);
		SetMyRegStr(TC_MENU_SECTION, key, "alarm");
		wsprintf(key, "Item%dEnabled", 17);
		SetMyRegLong(TC_MENU_SECTION, key, 0);
		wsprintf(key, "Item%dLabelFormat", 17);
		SetMyRegStr(TC_MENU_SECTION, key, en ? "%REMAIN_MMSS% Timer" : "%REMAIN_MMSS% タイマー");
		wsprintf(key, "Item%dAlarmInitialSec", 17);
		SetMyRegLong(TC_MENU_SECTION, key, 10);
		wsprintf(key, "Item%dAlarmMessage", 17);
		SetMyRegStr(TC_MENU_SECTION, key, en ? "Timer finished" : "タイマー終了");
		wsprintf(key, "Item%dAlarmSoundFile", 17);
		SetMyRegStr(TC_MENU_SECTION, key, "C:\\Windows\\Media\\notify.wav");
	}
}

static void tc_menu_apply_custom_from_ini(HMENU hMenu)
{
	int i;
	int insertPos;
	TC_MENU_SECTION_CACHE cache;
	int globalLabelUpdateSec;
	int count;
	int removeDriveEnabledByCustom;
	tc_menu_section_cache_load(&cache);
	globalLabelUpdateSec = tc_menu_section_cache_get_long(&cache, "LabelFormatUpdateSec", 1);
	count = 0;
	for (i = 1; i <= TC_MENU_CUSTOM_MAX_ITEMS; ++i) {
		char modeKey[64];
		char modeValue[32];
		wsprintf(modeKey, "Item%dMode", i);
		tc_menu_section_cache_get_str(&cache, modeKey, modeValue, sizeof(modeValue), "");
		if (modeValue[0]) count = i;
	}
	if (globalLabelUpdateSec < 0) globalLabelUpdateSec = 0;
	removeDriveEnabledByCustom = 0;

	tc_menu_prune_to_fixed(hMenu);

	/* Keep bottom fixed block stable: prefer inserting custom items before removable-drive slot. */
	insertPos = tc_menu_find_position_by_id(hMenu, IDC_REMOVE_DRIVE0);
	if (insertPos < 0) {
		insertPos = tc_menu_find_position_by_id(hMenu, IDC_SHOWPROP);
	}
	if (insertPos < 0) {
		insertPos = GetMenuItemCount(hMenu);
	}

	for (i = 1; i <= count; ++i) {
		char key[64];
		char mode[32];
		char action[128];
		char param[512];
		char args[512];
		char workdir[MAX_PATH];
		char label[256];
		char labelFormat[256];
		char resolvedLabel[256];
		int enabled;
		int show;
		int labelUpdateSec;
		int alarmInitialSec;
		int alarmUpdateSec;
		int alarmKeepOpen;
		int alarmNotifyFlags;
		int alarmSoundVolume;
		int alarmSoundLoop;
		const char* defaultLabel;
		UINT cmdId;
		TC_MENU_ALARM_ENTRY* alarmEntry;

		mode[0] = '\0';
		action[0] = '\0';
		param[0] = '\0';
		args[0] = '\0';
		workdir[0] = '\0';
		label[0] = '\0';
		labelFormat[0] = '\0';
		resolvedLabel[0] = '\0';
		enabled = 0;
		show = SW_SHOWNORMAL;
		labelUpdateSec = globalLabelUpdateSec;
		alarmInitialSec = 60;
		alarmUpdateSec = 1;
		alarmKeepOpen = 1;
		alarmNotifyFlags = 0;
		alarmSoundVolume = 70;
		alarmSoundLoop = 0;
		alarmEntry = NULL;
		wsprintf(key, "Item%dMode", i);
		tc_menu_section_cache_get_str(&cache, key, mode, sizeof(mode), "");
		wsprintf(key, "Item%dEnabled", i);
		enabled = tc_menu_section_cache_get_long(&cache, key, enabled);
		wsprintf(key, "Item%dAction", i);
		tc_menu_section_cache_get_str(&cache, key, action, sizeof(action), "");
		if (_stricmp(action, "remove_drive_dynamic") == 0) {
			removeDriveEnabledByCustom = enabled ? 1 : 0;
		}
		if (!enabled) {
			continue;
		}
		if (!mode[0]) {
			continue;
		}

		if (_stricmp(mode, "separator") == 0) {
			InsertMenu(hMenu, insertPos, MF_BYPOSITION | MF_SEPARATOR, 0, NULL);
			++insertPos;
			continue;
		}

		if (_stricmp(mode, "alarm") == 0) {
			char alarmLabelIdle[256];
			char alarmLabelRun[256];
			char alarmLabelPause[256];
			char alarmLabelDone[256];
			char alarmMessage[256];
			char alarmSoundFile[MAX_PATH];
			char alarmText[256];
			wsprintf(key, "Item%dLabelFormat", i);
			tc_menu_section_cache_get_str(&cache, key, label, sizeof(label), "Timer");
			wsprintf(key, "Item%dAlarmInitialSec", i);
			alarmInitialSec = tc_menu_section_cache_get_long(&cache, key, 60);
			wsprintf(key, "Item%dAlarmUpdateSec", i);
			alarmUpdateSec = tc_menu_section_cache_get_long(&cache, key, 1);
			wsprintf(key, "Item%dAlarmKeepMenuOpen", i);
			alarmKeepOpen = tc_menu_section_cache_get_long(&cache, key, 1);
			wsprintf(key, "Item%dAlarmNotifyFlags", i);
			alarmNotifyFlags = tc_menu_section_cache_get_long(&cache, key, 3);
			wsprintf(key, "Item%dAlarmSoundVolume", i);
			alarmSoundVolume = tc_menu_section_cache_get_long(&cache, key, 70);
			wsprintf(key, "Item%dAlarmSoundLoop", i);
			alarmSoundLoop = tc_menu_section_cache_get_long(&cache, key, 0);
			wsprintf(key, "Item%dAlarmLabelIdle", i);
			tc_menu_section_cache_get_str(&cache, key, alarmLabelIdle, sizeof(alarmLabelIdle), "Timer %REMAIN_SEC%s");
			wsprintf(key, "Item%dAlarmLabelRun", i);
			tc_menu_section_cache_get_str(&cache, key, alarmLabelRun, sizeof(alarmLabelRun), "Running %REMAIN_MMSS%");
			wsprintf(key, "Item%dAlarmLabelPause", i);
			tc_menu_section_cache_get_str(&cache, key, alarmLabelPause, sizeof(alarmLabelPause), "Paused %REMAIN_MMSS%");
			wsprintf(key, "Item%dAlarmLabelDone", i);
			tc_menu_section_cache_get_str(&cache, key, alarmLabelDone, sizeof(alarmLabelDone), "Done");
			wsprintf(key, "Item%dAlarmMessage", i);
			tc_menu_section_cache_get_str(&cache, key, alarmMessage, sizeof(alarmMessage), "Timer finished");
			wsprintf(key, "Item%dAlarmSoundFile", i);
			tc_menu_section_cache_get_str(&cache, key, alarmSoundFile, sizeof(alarmSoundFile), "");

			cmdId = tc_menu_alarm_register(i);
			if (!cmdId) continue;
			alarmEntry = tc_menu_alarm_find(cmdId);
			if (!alarmEntry) continue;
			if (alarmInitialSec < 1) alarmInitialSec = 1;
			if (alarmUpdateSec < 1) alarmUpdateSec = 1;
			if (alarmNotifyFlags < 0) alarmNotifyFlags = 0;
			if (alarmNotifyFlags > 3) alarmNotifyFlags = 3;
			if (alarmSoundVolume < 0) alarmSoundVolume = 0;
			if (alarmSoundVolume > 100) alarmSoundVolume = 100;
			alarmEntry->initialSec = alarmInitialSec;
			alarmEntry->remainSec = alarmInitialSec;
			alarmEntry->updateSec = alarmUpdateSec;
			alarmEntry->keepOpen = alarmKeepOpen ? 1 : 0;
			alarmEntry->notifyFlags = alarmNotifyFlags;
			alarmEntry->soundVolume = alarmSoundVolume;
			alarmEntry->soundLoop = alarmSoundLoop ? 1 : 0;
			lstrcpyn(alarmEntry->baseLabel, label, (int)sizeof(alarmEntry->baseLabel));
			lstrcpyn(alarmEntry->labelIdle, alarmLabelIdle, (int)sizeof(alarmEntry->labelIdle));
			lstrcpyn(alarmEntry->labelRun, alarmLabelRun, (int)sizeof(alarmEntry->labelRun));
			lstrcpyn(alarmEntry->labelPause, alarmLabelPause, (int)sizeof(alarmEntry->labelPause));
			lstrcpyn(alarmEntry->labelDone, alarmLabelDone, (int)sizeof(alarmEntry->labelDone));
			lstrcpyn(alarmEntry->message, alarmMessage, (int)sizeof(alarmEntry->message));
			lstrcpyn(alarmEntry->soundFile, alarmSoundFile, (int)sizeof(alarmEntry->soundFile));
			tc_menu_alarm_restore_runtime(alarmEntry);
			tc_menu_alarm_format_label(alarmEntry, alarmText, (int)sizeof(alarmText));
			tc_menu_insert_string_utf8(hMenu, insertPos, MF_BYPOSITION | MF_STRING, cmdId, alarmText[0] ? alarmText : label);
			++insertPos;
			continue;
		}
		if (_stricmp(mode, "passive") == 0) {
			wsprintf(key, "Item%dLabelFormat", i);
			tc_menu_section_cache_get_str(&cache, key, labelFormat, sizeof(labelFormat), "Info");
			lstrcpyn(label, labelFormat, (int)sizeof(label));
			wsprintf(key, "Item%dLabelUpdateSec", i);
			labelUpdateSec = tc_menu_section_cache_get_long(&cache, key, labelUpdateSec);
			tc_menu_resolve_label_text(i, label, labelFormat, labelUpdateSec, resolvedLabel, (int)sizeof(resolvedLabel));
			cmdId = tc_menu_dynamic_register(3, "", "", "", SW_SHOWNORMAL);
			if (!cmdId) continue;
			tc_menu_insert_string_utf8(hMenu, insertPos, MF_BYPOSITION | MF_STRING, cmdId, resolvedLabel[0] ? resolvedLabel : label);
			if (labelFormat[0]) {
				tc_menu_live_register(cmdId, i, labelUpdateSec, label, labelFormat);
			}
			++insertPos;
			continue;
		}

		/* action already loaded above */
		defaultLabel = tc_menu_default_label_for_action(action);
		wsprintf(key, "Item%dLabelFormat", i);
		tc_menu_section_cache_get_str(&cache, key, labelFormat, sizeof(labelFormat), (char*)defaultLabel);
		lstrcpyn(label, labelFormat, (int)sizeof(label));
		wsprintf(key, "Item%dLabelUpdateSec", i);
		labelUpdateSec = tc_menu_section_cache_get_long(&cache, key, labelUpdateSec);
		tc_menu_resolve_label_text(i, label, labelFormat, labelUpdateSec, resolvedLabel, (int)sizeof(resolvedLabel));

		wsprintf(key, "Item%dParam", i);
		tc_menu_default_param_for_action(action, param, (int)sizeof(param));
		tc_menu_section_cache_get_str(&cache, key, param, sizeof(param), param);
		wsprintf(key, "Item%dArgs", i);
		tc_menu_section_cache_get_str(&cache, key, args, sizeof(args), "");
		wsprintf(key, "Item%dWorkDir", i);
		tc_menu_section_cache_get_str(&cache, key, workdir, sizeof(workdir), "");
		wsprintf(key, "Item%dShow", i);
		show = tc_menu_section_cache_get_long(&cache, key, SW_SHOWNORMAL);

		if (_stricmp(mode, "builtin") == 0 || mode[0] == '\0') {
			if (strncmp(action, "dll:", 4) == 0 || strncmp(action, "exe:", 4) == 0) {
				if (!pact_get_label(action, b_EnglishMenu) && !preg_get_label(action)) continue;
				cmdId = tc_menu_dynamic_register(4, action, "", "", SW_SHOWNORMAL);
				if (!cmdId) continue;
			} else if (!tc_menu_action_to_command(action, &cmdId)) {
				char warn[256];
				wsprintf(warn, "[menu.c][menucustom] Unknown action skipped: %s", action);
				if (b_NormalLog) WriteNormalLog(warn);
				continue;
			}
            {
                int function = cmdId == IDC_TCARD_OPEN ? MOUSEFUNC_TCARD_OPEN :
                    cmdId == IDC_TCAL_OPEN ? MOUSEFUNC_TCALENDAR_OPEN :
                    (cmdId == IDC_TCAP_SETTINGS || cmdId == IDC_TCAP_CAPTURE) ? MOUSEFUNC_TCAPTURE_SETTINGS :
                    cmdId == IDC_TCYC_OPEN ? MOUSEFUNC_TCYCLE_OPEN : MOUSEFUNC_NONE;
                if (!act_is_available(NULL, function)) continue;
            }
			/* Keep fixed items single-instance in menu layout. */
			if (tc_menu_is_fixed_id(cmdId)) {
				continue;
			}
		} else if (_stricmp(mode, "shell") == 0) {
			char target[MAX_PATH];
			target[0] = '\0';
			if (param[0]) {
				/* Support quoted executable paths with spaces, then optional args. */
				if (param[0] == '"') {
					int j = 1;
					while (param[j] && param[j] != '"') {
						++j;
					}
					if (j > 1) {
						int n = j - 1;
						if (n >= (int)sizeof(target)) n = (int)sizeof(target) - 1;
						memcpy(target, param + 1, n);
						target[n] = '\0';
						if (param[j] == '"') {
							int k = j + 1;
							while (param[k] == ' ') ++k;
							if (param[k]) lstrcpyn(args, param + k, (int)sizeof(args));
						}
					}
				} else {
					int k = 0;
					while (param[k] && param[k] != ' ') {
						++k;
					}
					if (k > 0) {
						int n = k;
						if (n >= (int)sizeof(target)) n = (int)sizeof(target) - 1;
						memcpy(target, param, n);
						target[n] = '\0';
						if (param[k] == ' ') {
							lstrcpyn(args, param + k + 1, (int)sizeof(args));
						}
					} else {
						lstrcpyn(target, param, (int)sizeof(target));
					}
				}
			}
			if (!target[0]) {
				lstrcpyn(target, action, (int)sizeof(target));
			}
			cmdId = tc_menu_dynamic_register(1, target, args, workdir, show);
			if (!cmdId) continue;
		} else if (_stricmp(mode, "commandline") == 0) {
			cmdId = tc_menu_dynamic_register(2, param, "", workdir, show);
			if (!cmdId) continue;
		} else {
			char warn2[256];
			wsprintf(warn2, "[menu.c][menucustom] Unknown mode skipped: %s", mode);
			if (b_NormalLog) WriteNormalLog(warn2);
			continue;
		}

		tc_menu_insert_string_utf8(hMenu, insertPos, MF_BYPOSITION | MF_STRING, cmdId, resolvedLabel[0] ? resolvedLabel : label);
		if (labelFormat[0]) {
			tc_menu_live_register(cmdId, i, labelUpdateSec, label, labelFormat);
		}
		++insertPos;
	}

	if (removeDriveEnabledByCustom == 0) {
		DeleteMenu(hMenu, IDC_REMOVE_DRIVE0, MF_BYCOMMAND);
		for (i = 1; i < 10; ++i) {
			DeleteMenu(hMenu, IDC_REMOVE_DRIVE0 + i, MF_BYCOMMAND);
		}
	}

	tc_menu_normalize_separators(hMenu);
}

/* Commit row identities only after the INI batch succeeds; Cancel never touches live alarms. */
void MenuCustomRemapAlarms(const int* sourceRows, int count)
{
    TC_MENU_ALARM_RUNTIME previous[TC_MENU_LABEL_CACHE_MAX];
    TC_MENU_SECTION_CACHE cache;
    int active[TC_MENU_LABEL_CACHE_MAX] = {0};
    int durations[TC_MENU_LABEL_CACHE_MAX] = {0};
    int row, index, kept = 0;
    if (!sourceRows || count < 1 || count > TC_MENU_CUSTOM_MAX_ITEMS) return;
    CopyMemory(previous, g_menuAlarmRuntime, sizeof(previous));
    ZeroMemory(g_menuAlarmRuntime, sizeof(g_menuAlarmRuntime));
    ZeroMemory(g_menuLabelCache, sizeof(g_menuLabelCache));
    tc_menu_section_cache_load(&cache);
    for (row = 1; row <= count && tc_menu_section_cache_get_long(&cache, "MenuCustomEnabled", 1); ++row) {
        char key[64], mode[32];
        int source = sourceRows[row - 1];
        sprintf_s(key, sizeof(key), "Item%dMode", row);
        tc_menu_section_cache_get_str(&cache, key, mode, sizeof(mode), "");
        if (_stricmp(mode, "alarm") != 0) continue;
        sprintf_s(key, sizeof(key), "Item%dEnabled", row);
        if (!tc_menu_section_cache_get_long(&cache, key, 0)) continue;
        active[row] = 1;
        sprintf_s(key, sizeof(key), "Item%dAlarmInitialSec", row);
        durations[row] = tc_menu_section_cache_get_long(&cache, key, 60);
        if (durations[row] < 1) durations[row] = 1;
        if (source > 0 && source < TC_MENU_LABEL_CACHE_MAX && previous[source].initialSec == durations[row])
            g_menuAlarmRuntime[row] = previous[source];
    }
    for (index = 0; index < g_menuAlarmCount; ++index) {
        TC_MENU_ALARM_ENTRY entry = g_menuAlarmEntries[index];
        for (row = 1; row <= count; ++row) {
            if (sourceRows[row - 1] == entry.itemIndex && active[row]) break;
        }
        if (row > count) continue; /* Deleted, disabled or changed to another type: stop ticking. */
        entry.itemIndex = row;
        entry.initialSec = durations[row];
        tc_menu_alarm_restore_runtime(&entry);
        g_menuAlarmEntries[kept++] = entry;
    }
    g_menuAlarmCount = kept;
}

void MenuOnMenuRButtonUp(HWND hwnd, WPARAM wParam, LPARAM lParam)
{
	MENUITEMINFO mii;
	UINT pos = (UINT)wParam;
	UNREFERENCED_PARAMETER(hwnd);
	if (!hPopupMenu || (HMENU)lParam != hPopupMenu) {
		return;
	}
	ZeroMemory(&mii, sizeof(mii));
	mii.cbSize = sizeof(mii);
	mii.fMask = MIIM_ID;
	if (GetMenuItemInfo(hPopupMenu, pos, TRUE, &mii)) {
		if (tc_menu_alarm_find(mii.wID) != NULL) {
			g_menuLastRightClickCmdId = mii.wID;
		}
	}
}

/*------------------------------------------------
   when the clock is right-clicked
   show pop-up menu
--------------------------------------------------*/
void OnContextMenu(HWND hwnd, HWND hwndClicked, int xPos, int yPos)
{
	int i;

	UNREFERENCED_PARAMETER(hwndClicked);
	g_menuLastPopupPos.x = xPos;
	g_menuLastPopupPos.y = yPos;
	g_menuLastPopupPosValid = TRUE;
	tc_menu_reset_popup_state();
	if (tc_menu_is_minimal()) {
		tc_menu_show_minimal(hwnd, xPos, yPos);
		return;
	}
	if (tc_menu_is_safe()) {
		tc_menu_show_safe(hwnd, xPos, yPos);
		return;
	}
	g_hMenu = LoadMenu(GetLangModule(), MAKEINTRESOURCE(IDR_MENU));
	if (!g_hMenu) {
		char fname[MAX_PATH];
		HINSTANCE hInst = LoadLanguageDLL(fname);
		if (hInst != NULL) {
			if (g_hInstResource) FreeLibrary(g_hInstResource);
			g_hInstResource = hInst;
			strcpy(g_langdllname, fname);
			g_hMenu = LoadMenu(GetLangModule(), MAKEINTRESOURCE(IDR_MENU));
		}
	}
	if (!g_hMenu) {
		return;
	}
	hPopupMenu = GetSubMenu(g_hMenu, 0);
	if (!hPopupMenu) {
		return;
	}
	SetMenuDefaultItem(hPopupMenu, 408, FALSE);

	if (!b_MenuItems_Initialized)
	{
		InitializeMenuItems();
		b_MenuItems_Initialized = TRUE;
	}
	tc_menu_dynamic_reset();
	if (tc_menu_is_custom_enabled()) {
		/* Re-seed default [MenuCustom] only when the section is absent. */
		tc_menu_ensure_ini_defaults();
		tc_menu_apply_custom_from_ini(hPopupMenu);
	}

	b_CompactMode_menu = GetMyRegLong(NULL, "CompactMode", FALSE);
	b_SafeMode_menu = GetMyRegLong("Status_DoNotEdit", "SafeMode", FALSE);
	if (!b_SafeMode_menu) {
		tc_menu_insert_string_utf8(hPopupMenu, 0, MF_BYPOSITION | MF_STRING, IDC_RESTART_SAFEMODE, tc_menu_safemode_label());
	}
	//b_UseDataPlanFunc = GetMyRegLong("DataPlan", "UseDataPlanFunction", FALSE);
	MENUITEMINFO menuiteminfo_temp;
	menuiteminfo_temp.cbSize = sizeof(MENUITEMINFO);
	menuiteminfo_temp.fMask = MIIM_STATE;

	BOOL b_ExistLTEProfile;
	BOOL b_ExistMeteredProfile;
	b_ExistLTEProfile = GetMyRegLong("Status_DoNotEdit", "ExistLTEProfile", FALSE);
	b_ExistMeteredProfile = GetMyRegLong("Status_DoNotEdit", "ExistMeteredProfile", FALSE);
	//b_AutomaticFindWLTEProfile = GetMyRegLong("DataPlan", "AutomaticFindLTEProfile", FALSE);


	b_UseBarMeterVL = GetMyRegLong("BarMeter", "UseBarMeterVL", 0);
	b_UseBarMeterBL = GetMyRegLong("BarMeter", "UseBarMeterBL", 0);
	b_UseBarMeterCU = GetMyRegLong("BarMeter", "UseBarMeterCU", 0);
	b_BatteryLifeAvailable = GetMyRegLong("Status_DoNotEdit", "BatteryLifeAvailable", 0);

	extern BOOL b_EnglishMenu;



	if (b_EnglishMenu)
	{
		menuiteminfo_temp.fState = MFS_CHECKED;
		SetMenuItemInfo(hPopupMenu, IDC_LANGUAGE_ENGLISH, FALSE, &menuiteminfo_temp);
		menuiteminfo_temp.fState = MFS_UNCHECKED;
		SetMenuItemInfo(hPopupMenu, IDC_LANGUAGE_JAPANESE, FALSE, &menuiteminfo_temp);
	}
	else
	{
		menuiteminfo_temp.fState = MFS_UNCHECKED;
		SetMenuItemInfo(hPopupMenu, IDC_LANGUAGE_ENGLISH, FALSE, &menuiteminfo_temp);
		menuiteminfo_temp.fState = MFS_CHECKED;
		SetMenuItemInfo(hPopupMenu, IDC_LANGUAGE_JAPANESE, FALSE, &menuiteminfo_temp);
	}



	if (b_UnplugDriveAvailable && GetMenuState(hPopupMenu, IDC_REMOVE_DRIVE0, MF_BYCOMMAND) != 0xFFFFFFFF)
	{
	char   volume_name[768];
	WCHAR  volume_name_w[256], volume_system_w[256];
	DWORD	serial, length, flags;
	DWORD   dwDrive;
	INT     nDrive;
	char	driveLetter[20];
	WCHAR	driveLetterW[20];
	char	strTemp_Win10[256];

	char	driveList_Win10[10][265];
	//char	driveLetter_Win10[10][20];
	int		driveIndex_Win10;

	if (b_DebugLog) {
		WriteDebug_New2("[menu.c][OnContextMenu] Drive list will be made based on GetLogicalDrives()");
		char buf[1000];
		DWORD buf_size, cnt;
		buf_size = GetLogicalDriveStrings(1000, buf);
		cnt = 0;
		i = 0;
		while (cnt < buf_size) {
			wsprintf(strTemp_Win10, "[menu.c][OnContextMenu] DriveName(%d): %s", i, &buf[cnt]);
			WriteDebug_New2(strTemp_Win10);
			i++;
			cnt += lstrlen(&buf[cnt]) + 1;
		}
	}


	//HDD(DRIVE_FIXED) 情報取得用構造体等
	DWORD dwResult = 0;
	STORAGE_PROPERTY_QUERY tStragePropertyQuery;
	tStragePropertyQuery.PropertyId = StorageDeviceProperty;
	tStragePropertyQuery.QueryType = PropertyStandardQuery;
	// メモリの確保
	DWORD dwInfoSize = 4096;
	STORAGE_DEVICE_DESCRIPTOR* tpStorageDeviceDescripter = (STORAGE_DEVICE_DESCRIPTOR*)malloc(dwInfoSize);


		driveIndex_Win10 = 0;
		dwDrive = GetLogicalDrives();
		for (nDrive = 0; nDrive < 26; nDrive++) 
		{

			if (dwDrive & (1 << nDrive)) {

				wsprintf(driveLetter, "%c:\\", 'A' + nDrive);
				wsprintfW(driveLetterW, L"%c:\\", L'A' + nDrive);

				UINT tempDriveType = GetDriveTypeW(driveLetterW);
				
				if (b_DebugLog && tempDriveType != DRIVE_UNKNOWN)
				{
					wsprintf(strTemp_Win10, "[menu.c][OnContextMenu] DriveType for Drive %c =%d", ('A' + nDrive), (int)tempDriveType);
					WriteDebug_New2(strTemp_Win10);
				}

				if (tempDriveType == DRIVE_REMOVABLE)
				{
					if (GetVolumeInformationW(driveLetterW, volume_name_w, (DWORD)(sizeof(volume_name_w) / sizeof(volume_name_w[0])), &serial, &length, &flags, volume_system_w, (DWORD)(sizeof(volume_system_w) / sizeof(volume_system_w[0]))) != 0)
					{
						if (tc_utf16_to_utf8(volume_name_w, volume_name, (int)sizeof(volume_name)) <= 0) {
							volume_name[0] = '\0';
						}
						//wsprintf(driveList_Win10[driveIndex_Win10], "%s%s (%c:)", stringMenuItem_RemoveDriveHeader, volume_name, ('A' + nDrive));
						wsprintf(driveList_Win10[driveIndex_Win10], "%s(%c) %s", stringMenuItem_RemoveDriveHeader, ('A' + nDrive), volume_name);
						wsprintf(driveLetter_Win10[driveIndex_Win10], "%c", 'A' + nDrive);
						driveIndex_Win10++;

						if (b_DebugLog)
						{
							wsprintf(strTemp_Win10, "[menu.c][OnContextMenu] %s (%c:)", volume_name, ('A' + nDrive));
							WriteDebug_New2(strTemp_Win10);
						}

					}

				}

				if (tempDriveType == DRIVE_FIXED)
				{
					wchar_t fnameW[16];
					wsprintfW(fnameW, L"\\\\.\\%c:", L'A' + nDrive);
					HANDLE hDevice = CreateFileW(fnameW, 0,
						FILE_SHARE_READ | FILE_SHARE_WRITE,
						NULL, OPEN_EXISTING, 0, NULL);

					if (hDevice != INVALID_HANDLE_VALUE) {



						////HDD(DRIVE_FIXED) 情報取得用構造体等
						//DWORD dwResult = 0;
						//STORAGE_PROPERTY_QUERY tStragePropertyQuery;
						//tStragePropertyQuery.PropertyId = StorageDeviceProperty;
						//tStragePropertyQuery.QueryType = PropertyStandardQuery;
						//// メモリの確保
						//DWORD dwInfoSize = 4096;
						//STORAGE_DEVICE_DESCRIPTOR* tpStorageDeviceDescripter = (STORAGE_DEVICE_DESCRIPTOR*)malloc(dwInfoSize);


						/*
						IOCTL_STORAGE_QUERY_PROPERTY
						*/
						BOOL bResult = DeviceIoControl(
							(HANDLE)hDevice                            // handle to device
							, IOCTL_STORAGE_QUERY_PROPERTY                // dwIoControlCode
							, &tStragePropertyQuery                       // lpInBuffer
							, (DWORD)sizeof(tStragePropertyQuery)       // nInBufferSize
							, (LPVOID)tpStorageDeviceDescripter           // output buffer
							, (DWORD)dwInfoSize                           // size of output buffer
							, (LPDWORD)&dwResult                          // number of bytes returned
							, (LPOVERLAPPED)NULL                          // OVERLAPPED structure
						);

						if (0 == bResult) {
							if (b_DebugLog) WriteDebug_New2("[menu.c][OnContextMenu] Failed in IOCTL_STORAGE_QUERY_PROPERTY for HDD (Fixed_Drive)");
						}
						else
						{
							if (tpStorageDeviceDescripter->BusType == BusTypeUsb)	// BusTypeUsb = 0x7
							{
								if (GetVolumeInformationW(driveLetterW, volume_name_w, (DWORD)(sizeof(volume_name_w) / sizeof(volume_name_w[0])), &serial, &length, &flags, volume_system_w, (DWORD)(sizeof(volume_system_w) / sizeof(volume_system_w[0]))) != 0)
								{
									if (tc_utf16_to_utf8(volume_name_w, volume_name, (int)sizeof(volume_name)) <= 0) {
										volume_name[0] = '\0';
									}
									wsprintf(driveList_Win10[driveIndex_Win10], "%s(%c) %s (HDD)", stringMenuItem_RemoveDriveHeader, ('A' + nDrive), volume_name);
									wsprintf(driveLetter_Win10[driveIndex_Win10], "%c", 'A' + nDrive);
									driveIndex_Win10++;

									if (b_DebugLog)
									{
										wsprintf(strTemp_Win10, "[menu.c][OnContextMenu] %s (%c:)", volume_name, ('A' + nDrive));
										WriteDebug_New2(strTemp_Win10);
									}
								}
							}

							if (b_DebugLog)
							{
								wsprintf(strTemp_Win10, "[menu.c][OnContextMenu] %s (%c:) is FixedDrive with STORAGE_BUS_TYPE =%02x", volume_name, ('A' + nDrive), (int)tpStorageDeviceDescripter->BusType);
								WriteDebug_New2(strTemp_Win10);
							}
						}
						CloseHandle(hDevice);
					}
					else
					{
						if (b_DebugLog) WriteDebug_New2("[menu.c][OnContextMenu] Failed to get HANDLE(CreateFile Func) for HDD (Fixed_Drive)");
					}
				}

			}
		}

		free(tpStorageDeviceDescripter);

		for (i = 1; i < 10; i++) DeleteMenu(hPopupMenu, IDC_REMOVE_DRIVE0 + i, MF_BYCOMMAND);


		if (driveIndex_Win10 > 10) driveIndex_Win10 = 10;
		if (driveIndex_Win10 > 1)
		{
			driveIndex_Win10--;
			tc_menu_modify_string_utf8(hPopupMenu, IDC_REMOVE_DRIVE0, MF_BYCOMMAND, IDC_REMOVE_DRIVE0 + driveIndex_Win10, driveList_Win10[driveIndex_Win10]);
			driveIndex_Win10--;
			for (i = driveIndex_Win10; i >= 0; i--)
			{
				tc_menu_insert_string_utf8(hPopupMenu, IDC_REMOVE_DRIVE0 + i + 1, MF_BYCOMMAND, IDC_REMOVE_DRIVE0 + i, driveList_Win10[i]);
			}
		}
		else if (driveIndex_Win10 == 1)
		{
			tc_menu_modify_string_utf8(hPopupMenu, IDC_REMOVE_DRIVE0, MF_BYCOMMAND, IDC_REMOVE_DRIVE0, driveList_Win10[0]);
			EnableMenuItem(hPopupMenu, IDC_REMOVE_DRIVE0, MF_BYCOMMAND | MF_ENABLED);
		}
		else
		{
			tc_menu_modify_string_utf8(hPopupMenu, IDC_REMOVE_DRIVE0, MF_BYCOMMAND, IDC_REMOVE_DRIVE0, stringMenuItem_RemoveDriveNoDrive);
			EnableMenuItem(hPopupMenu, IDC_REMOVE_DRIVE0, MF_BYCOMMAND | MF_GRAYED);
		}

	}

	tc_menu_ensure_prop_showdir_order(hPopupMenu);

	update_InsertMenu(hPopupMenu, b_EnglishMenu);
	SetForegroundWindow98(hwnd);
	g_menuPopupActive = TRUE;
	TrackPopupMenu(hPopupMenu, TPM_LEFTALIGN | TPM_RIGHTBUTTON,
		xPos, yPos, 0, hwnd, NULL);
	g_menuPopupActive = FALSE;

}

/*------------------------------------------------
    command message
--------------------------------------------------*/
void OnTClockCommand(HWND hwnd, WORD wID, WORD wCode)
{
	extern BOOL b_EnglishMenu;
	extern int Language_Offset;
	if (wID == UPDATE_NOTICE_COMMAND) { update_OpenRelease(hwnd); return; }
	{
		TC_MENU_ALARM_ENTRY* alarm = tc_menu_alarm_find((UINT)wID);
		if (alarm != NULL) {
			BOOL rightClick = FALSE;
			SHORT rbState = GetAsyncKeyState(VK_RBUTTON);
			if (g_menuLastRightClickCmdId == (UINT)wID) {
				rightClick = TRUE;
			}
			if (!rightClick && ((rbState & 0x8000) || (rbState & 0x0001))) {
				rightClick = TRUE;
			}
			g_menuLastRightClickCmdId = 0;
			tc_menu_alarm_handle_click((UINT)wID, rightClick);
			if (alarm->keepOpen) {
				POINT pt = g_menuLastPopupPos;
				if (!g_menuLastPopupPosValid) {
					GetCursorPos(&pt);
				}
				PostMessage(hwnd, WM_CONTEXTMENU, (WPARAM)hwnd, MAKELPARAM(pt.x, pt.y));
			}
			return;
		}
	}

	switch(wID)
	{
		case IDC_SHOWDIR: // Show Directory
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_SHOWDIR received");
			ShellExecuteUtf8Strict(g_hwndMain, NULL, g_mydir, NULL, NULL, SW_SHOWNORMAL);
			break;
		case IDC_TCARD_OPEN:
			if (!act_is_available(NULL, MOUSEFUNC_TCARD_OPEN)) return;
			tc_card_launch();
			return;
		case IDC_TCYC_OPEN: // TCycle open
		{
			if (!act_is_available(NULL, MOUSEFUNC_TCYCLE_OPEN)) return;
			char tcycPathCfg[MAX_PATH];
			char tcycPath[MAX_PATH];
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_TCYC_OPEN received");
			tc_menu_get_tcycle_path(tcycPathCfg, MAX_PATH);
			if (tcycPathCfg[0] == 0) strcpy(tcycPathCfg, "plugins\\TCycle.exe");
			if ((tcycPathCfg[1] == ':') || (tcycPathCfg[0] == '\\') || (tcycPathCfg[0] == '/')) {
				strcpy(tcycPath, tcycPathCfg);
			}
			else {
				strcpy(tcycPath, g_mydir);
				add_title(tcycPath, tcycPathCfg);
			}
			if (PathFileExistsUtf8Strict(tcycPath)) {
				const char* tcycSettingsParams = tc_menu_is_english_ui() ? "--settings --lang en" : "--settings --lang ja";
				/* Open settings explicitly so the action is visible even when daemon singleton is already running. */
				tc_menu_launch_with_delay(tcycPath, tcycSettingsParams, g_mydir, SW_SHOWNORMAL);
			}
			return;
		}
		case IDC_TCAL_OPEN: // TCalendar open
		{
			if (!act_is_available(NULL, MOUSEFUNC_TCALENDAR_OPEN)) return;
			char tcalPathCfg[MAX_PATH];
			char tcalPath[MAX_PATH];
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_TCAL_OPEN received");
			tc_menu_get_tcalendar_path(tcalPathCfg, MAX_PATH);
			if (tcalPathCfg[0] == 0) strcpy(tcalPathCfg, "plugins\\TCalendar.exe");
			if ((tcalPathCfg[1] == ':') || (tcalPathCfg[0] == '\\') || (tcalPathCfg[0] == '/')) {
				strcpy(tcalPath, tcalPathCfg);
			}
			else {
				strcpy(tcalPath, g_mydir);
				add_title(tcalPath, tcalPathCfg);
			}
			if (PathFileExistsUtf8Strict(tcalPath)) {
				tc_menu_launch_with_delay(tcalPath, NULL, g_mydir, SW_SHOWNORMAL);
			}
			return;
		}
		case IDC_TCAP_CAPTURE: // TCapture capture default profile
		{
			if (!act_is_available(NULL, MOUSEFUNC_TCAPTURE_SETTINGS)) return;
			char tcapPathCfg[MAX_PATH];
			char tcapPath[MAX_PATH];
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_TCAP_CAPTURE received");
			tc_menu_get_tcapture_path(tcapPathCfg, MAX_PATH);
			if (tcapPathCfg[0] == 0) strcpy(tcapPathCfg, "plugins\\TCapture.exe");
			if ((tcapPathCfg[1] == ':') || (tcapPathCfg[0] == '\\') || (tcapPathCfg[0] == '/')) {
				strcpy(tcapPath, tcapPathCfg);
			}
			else {
				strcpy(tcapPath, g_mydir);
				add_title(tcapPath, tcapPathCfg);
			}
			if (PathFileExistsUtf8Strict(tcapPath)) {
				tc_menu_launch_with_delay(tcapPath, "--capture --profile Default", g_mydir, SW_SHOWNORMAL);
			}
			return;
		}
		case IDC_TCAP_SETTINGS: // TCapture settings
		{
			if (!act_is_available(NULL, MOUSEFUNC_TCAPTURE_SETTINGS)) return;
			char tcapPathCfg[MAX_PATH];
			char tcapPath[MAX_PATH];
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_TCAP_SETTINGS received");
			tc_menu_get_tcapture_path(tcapPathCfg, MAX_PATH);
			if (tcapPathCfg[0] == 0) strcpy(tcapPathCfg, "plugins\\TCapture.exe");
			if ((tcapPathCfg[1] == ':') || (tcapPathCfg[0] == '\\') || (tcapPathCfg[0] == '/')) {
				strcpy(tcapPath, tcapPathCfg);
			}
			else {
				strcpy(tcapPath, g_mydir);
				add_title(tcapPath, tcapPathCfg);
			}
			if (PathFileExistsUtf8Strict(tcapPath)) {
				const char* tcapSettingsParams = b_EnglishMenu ? "--settings --lang en" : "--settings --lang ja";
				ShellExecuteUtf8Strict(g_hwndMain, "open", tcapPath, tcapSettingsParams, g_mydir, SW_SHOWNORMAL);
			}
			return;
		}
		case IDC_SHOWPROP: // Show property
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_SHOWPROP received");
			MyPropertyDialog();
			return;
		case IDC_EXIT: // Exit
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_EXIT received");
			if (b_NormalLog) WriteNormalLog("Exit TClock-Win10 from right-click menu.");
			/* Avoid Explorer restart side-effects on explicit user exit. */
			b_SkipHideClockRestore = TRUE;
			g_ExitRequestedFromMenu = TRUE;
			PostMessage(g_hwndMain, WM_CLOSE, 0, 0);
//			PostMessage(g_hwndClock, WM_COMMAND, IDC_EXIT, 0);
			return;

		case IDC_RESTART: // Restart
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_RESTART received");
			if (b_NormalLog) WriteNormalLog("Restart TClock-Win10 from right-click menu.");
			/* Avoid Explorer restart side-effects on explicit user restart. */
			b_SkipHideClockRestore = TRUE;
			g_ExitRequestedFromMenu = FALSE;
			PostMessage(g_hwndClock, WM_COMMAND, IDC_RESTART, 0);
			return;
		case IDC_RESTART_SAFEMODE:
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_RESTART_SAFEMODE received");
			if (b_NormalLog) WriteNormalLog("Restart TClock-Win10 into SafeMode from right-click menu.");
			SetMyRegLong("Status_DoNotEdit", "SafeMode", 1);
			SetMyRegLong("Status_DoNotEdit", "SafeModePendingOnce", 0);
			/* Avoid Explorer restart side-effects on explicit user restart. */
			b_SkipHideClockRestore = TRUE;
			g_ExitRequestedFromMenu = FALSE;
			PostMessage(g_hwndClock, WM_COMMAND, IDC_RESTART, 0);
			return;
		case IDC_EXIT_SAFEMODE:
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_EXIT_SAFEMODE received");
			if (b_NormalLog) WriteNormalLog("Exit TClock-Win10 from SafeMode right-click menu.");
			SetMyRegLong("Status_DoNotEdit", "SafeMode", 0);
			b_SkipHideClockRestore = TRUE;
			g_ExitRequestedFromMenu = TRUE;
			PostMessage(g_hwndMain, WM_CLOSE, 0, 0);
			return;
		case IDC_INI_RECOVERY:
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_INI_RECOVERY received");
			inir_show(hwnd);
			return;
		case IDC_RESTART_SAFESESSION:
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_RESTART_SAFESESSION received");
			if (b_NormalLog) WriteNormalLog("Restart TClock-Win10 from SafeMode right-click menu.");
			SetMyRegLong("Status_DoNotEdit", "SafeMode", 0);
			/* Avoid Explorer restart side-effects on explicit user restart. */
			b_SkipHideClockRestore = TRUE;
			g_ExitRequestedFromMenu = FALSE;
			PostMessage(g_hwndClock, WM_COMMAND, IDC_RESTART, 0);
			return;
		case IDC_POWERPNL:	//Added by TTTT
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_POWERPNL received");
			ShellExecuteW(NULL, L"open", L"control", L"/name Microsoft.PowerOptions /page pageGlobalSettings", NULL, SW_SHOWNORMAL);
			return;

		case IDC_NETWORKSTG:	//Added by TTTT
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_NETWORKSTG received");
			ShellExecuteW(NULL, L"open", L"ms-settings:network-status", NULL, NULL, SW_SHOWNORMAL);
			return;

		case IDC_NETWORKPNL:	//Added by TTTT
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_NETWORKPNL received");
			ShellExecuteW(NULL, L"open", L"control", L"ncpa.cpl", NULL, SW_SHOWNORMAL);
			return;

		case IDC_DATAUSAGE:	//Added by TTTT
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_DATAUSAGE received");
			ShellExecuteW(NULL, L"open", L"ms-settings:datausage", NULL, NULL, SW_SHOWNORMAL);
			return;

		case IDC_TIMESYNC:
			menu_start_sync(hwnd);
			return;

		case IDC_CONTROLDATE:
		{
			WCHAR path[MAX_PATH];
			UINT length = GetSystemDirectoryW(path, MAX_PATH);
			if (length && length < MAX_PATH - 13) {
				lstrcatW(path, L"\\control.exe");
				ShellExecuteW(NULL, L"open", path, L"/name Microsoft.DateAndTime", NULL, SW_SHOWNORMAL);
			}
			return;
		}

		case IDC_CONTROLPNL:	//Added by TTTT
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_CONTROLPNL received");
			ShellExecuteW(NULL, L"open", L"control", NULL, NULL, SW_SHOWNORMAL);
			return;

		case IDC_SETTING:	//Added by TTTT
			if (b_DebugLog) WriteDebug_New2("[menu.c][CLOCKM_TOGGLE_DATAPLANFUNCOnTClockCommand] IDC_SETTING received");
			ShellExecuteW(NULL, L"open", L"ms-settings:", NULL, NULL, SW_SHOWNORMAL);
			return;

		case IDC_CMD:	//Added by TTTT
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_CMD received");
			ShellExecuteW(NULL, L"open", L"cmd.exe", L"/k cd \\", NULL, SW_SHOWNORMAL);
			return;

		case IDC_LANGUAGE_JAPANESE:	//Added by TTTT
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_LANGUAGE_JAPANESE received");
			if (b_EnglishMenu)
			{
				b_EnglishMenu = !b_EnglishMenu;
				SetMyRegLong(NULL, "EnglishMenu", b_EnglishMenu);
				b_MenuItems_Initialized = FALSE;
				Language_Offset = LANGUAGE_OFFSET_JAPANESE;
			}
			return;

		case IDC_LANGUAGE_ENGLISH:	//Added by TTTT
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_LANGUAGEC_ENGLISH received");
			if (!b_EnglishMenu)
			{
				b_EnglishMenu = !b_EnglishMenu;
				SetMyRegLong(NULL, "EnglishMenu", b_EnglishMenu);
				b_MenuItems_Initialized = FALSE;
				Language_Offset = LANGUAGE_OFFSET_ENGLISH;
			}
			return;

		//case IDC_TOGGLE_CLOUD_APP: //Added by TTTT
		//{
		//	if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_TOGGLE_CLOUD_APP received");
		//	PostMessage(g_hwndClock, WM_COMMAND, (WPARAM)CLOCKM_TOGGLE_AUTOPAUSE_CLOUDAPP, 0);
		//	return;
		//}

		//case IDC_TOGGLE_DATAPLANFUNC: //Added by TTTT
		//{
		//	if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_TOGGLE_DATAPLANFUNC received");
		//	PostMessage(g_hwndClock, WM_COMMAND, (WPARAM)CLOCKM_TOGGLE_DATAPLANFUNC, 0);
		//	return;
		//}

		case IDC_VISTACALENDAR:
		{
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_VISTACALENDAR received");
			PostMessage(g_hwndClock, CLOCKM_VISTACALENDAR, 0, 0);
			return;
		}

		case IDC_SHOWAVAILABLENETWORKS:
		{
			if (b_DebugLog) WriteDebug_New2("[menu.c][OnTClockCommand] IDC_SHOWAVAILABLENETWORKS received");
			PostMessage(g_hwndClock, CLOCKM_SHOWAVAILABLENETWORKS, 0, 0);
			return;
		}


		case IDC_REMOVE_DRIVE0:
		case IDC_REMOVE_DRIVE1:
		case IDC_REMOVE_DRIVE2:
		case IDC_REMOVE_DRIVE3:
		case IDC_REMOVE_DRIVE4:
		case IDC_REMOVE_DRIVE5:
		case IDC_REMOVE_DRIVE6:
		case IDC_REMOVE_DRIVE7:
		case IDC_REMOVE_DRIVE8:
		case IDC_REMOVE_DRIVE9:
		{
			if (wID == IDC_REMOVE_DRIVE0 && !b_UnplugDriveAvailable)
			{
				MyMessageBoxW(NULL, L"TClockフォルダにフリーソフトのUnplugDrive Portable (UnplugDrive.exe)を置くと、リムーバブルドライブ取り外し機能を利用することができます。\n\nHaving UnplugDrive.exe (Japanese freeware) in TClock folder enables \"Remove Drive\" function.",
					L"TClock-Win11", MB_OK | MB_SETFOREGROUND | MB_ICONINFORMATION, 0xFFFFFFFF);
				return;
			}

			char strAppTemp_Win10[MAX_PATH];
			strcpy(strAppTemp_Win10, g_mydir);
			add_title(strAppTemp_Win10, "UnplugDrive.exe");
			if (b_DebugLog) WriteDebug_New2("Remove Drive Application will be executed:");
			if (b_DebugLog) WriteDebug_New2(strAppTemp_Win10);
			if (b_DebugLog) WriteDebug_New2(driveLetter_Win10[wID - IDC_REMOVE_DRIVE0]);
			ShellExecuteUtf8Strict(NULL, "open", strAppTemp_Win10, driveLetter_Win10[wID - IDC_REMOVE_DRIVE0], NULL, SW_SHOWNORMAL);
			return;
		}

		case IDC_TASKMAN:
		{
			ShellExecuteW(NULL, L"open", L"taskmgr", NULL, NULL, SW_SHOWNORMAL);
			SetWindowPos(GetActiveWindow(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
			return;
		}

		case IDC_ALARM_CLOCK:
		{
			ShellExecuteW(NULL, L"open", L"ms-clock:", NULL, NULL, SW_SHOWNORMAL);
			SetWindowPos(GetActiveWindow(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
			return;
		}

		case IDC_SHOW_DESKTOP:
			/* The shell's own "Show desktop" object: a second call brings the windows back. */
			ShellExecuteW(NULL, L"open", L"explorer.exe", L"shell:::{3080F90D-D7AD-11D9-BD98-0000947B0257}", NULL, SW_SHOWNORMAL);
			return;

		case IDC_RESTART_EXPLORER:
			/* TClock follows the new taskbar through the usual taskbar-restart handling. */
			if (b_NormalLog) WriteNormalLog("Restart Explorer from a TClock action.");
			ShellExecuteW(NULL, L"open", L"taskkill.exe", L"/F /IM explorer.exe", NULL, SW_HIDE);
			Sleep(1200);
			ShellExecuteW(NULL, L"open", L"explorer.exe", NULL, NULL, SW_SHOWDEFAULT);
			return;

		case IDC_PULLBACK:
		{
			extern int PullBackIndex;
			PullBackIndex = 0;
			EnumWindows(PullBackOBWindow, (LPARAM)0);
			return;
		}

		case IDC_DATETIME_Win10:
			ShellExecuteW(NULL, L"open", L"ms-settings:dateandtime", NULL, NULL, SW_SHOWNORMAL);
			return;
		case IDC_HOTKEY0:
			ExecuteMouseFunction(hwnd, wCode, IDS_HOTKEY - IDS_LEFTBUTTON, 0);
            return;
        case IDC_HOTKEY1:
        case IDC_HOTKEY2:
        case IDC_HOTKEY3:
        case IDC_HOTKEY4:
            ExecuteMouseFunction(hwnd, -1, IDS_HOTKEY - IDS_LEFTBUTTON, wID - IDC_HOTKEY1 + 1);
            return;
    }

	{
		int dynamicResult = tc_menu_dynamic_execute(wID);
		if (dynamicResult == 2) {
			POINT pt = g_menuLastPopupPos;
			if (!g_menuLastPopupPosValid) {
				GetCursorPos(&pt);
			}
			PostMessage(hwnd, WM_CONTEXTMENU, (WPARAM)hwnd, MAKELPARAM(pt.x, pt.y));
			return;
		}
		if (dynamicResult == 1) {
			return;
		}
	}
	return;
}



/*-------------------------------------------------------
Initialize Menu Items Japanese or English, Added by TTTT
---------------------------------------------------------*/
void InitializeMenuItems(void)
{

	extern BOOL b_EnglishMenu;
	char stringLTE[32];


	GetMyRegStr("ETC", "LTEstring", stringLTE, 32, "LTE");





	lstrcpyn(stringMenuItem_RemoveDriveHeader, MyStringUTF8(IDS_RMVDRVHEAD), (int)sizeof(stringMenuItem_RemoveDriveHeader));
	lstrcpyn(stringMenuItem_RemoveDriveNoDrive, MyStringUTF8(IDS_NORMVDRV), (int)sizeof(stringMenuItem_RemoveDriveNoDrive));


	//if (b_AcceptRisk)
	//{
	//	if (b_EnglishMenu)	
	//		wsprintf(s, "Kill Apps on %s / Metered WiFi", stringLTE);
	//	else
	//		wsprintf(s, "%s・従量課金WiFiでアプリ強制終了", stringLTE);
	//	ModifyMenu(hPopupMenu, IDC_TOGGLE_CLOUD_APP, MF_BYCOMMAND, IDC_TOGGLE_CLOUD_APP, s);
	//}
	//else
	//{
	//	DeleteMenu(hPopupMenu, IDC_TOGGLE_CLOUD_APP, MF_BYCOMMAND);
	//}

//	ModifyMenu(hPopupMenu, IDC_TOGGLE_DATAPLANFUNC, MF_BYCOMMAND, IDC_TOGGLE_DATAPLANFUNC, s);

	tc_menu_modify_string_utf8(hPopupMenu, IDC_TASKMAN, MF_BYCOMMAND, IDC_TASKMAN, MyStringUTF8(IDS_TASKMGR));
	tc_menu_modify_string_utf8(hPopupMenu, IDC_CMD, MF_BYCOMMAND, IDC_CMD, MyStringUTF8(IDS_CMD));
	tc_menu_modify_string_utf8(hPopupMenu, IDC_ALARM_CLOCK, MF_BYCOMMAND, IDC_ALARM_CLOCK, MyStringUTF8(IDS_ALARM_CLOCK));
	tc_menu_modify_string_utf8(hPopupMenu, IDC_PULLBACK, MF_BYCOMMAND, IDC_PULLBACK, MyStringUTF8(IDS_PULLBACK));
	tc_menu_modify_string_utf8(hPopupMenu, IDC_VISTACALENDAR, MF_BYCOMMAND, IDC_VISTACALENDAR, MyStringUTF8(IDS_VISTACALENDAR));
	tc_menu_modify_string_utf8(hPopupMenu, IDC_SHOWAVAILABLENETWORKS, MF_BYCOMMAND, IDC_SHOWAVAILABLENETWORKS, MyStringUTF8(IDS_SHOWAVAILABLENETWORKS));
	tc_menu_modify_string_utf8(hPopupMenu, IDC_CONTROLPNL, MF_BYCOMMAND, IDC_CONTROLPNL, MyStringUTF8(IDS_CONTROLPNL));
	tc_menu_modify_string_utf8(hPopupMenu, IDC_POWERPNL, MF_BYCOMMAND, IDC_POWERPNL, MyStringUTF8(IDS_POWERPNL));
	tc_menu_modify_string_utf8(hPopupMenu, IDC_NETWORKPNL, MF_BYCOMMAND, IDC_NETWORKPNL, MyStringUTF8(IDS_NETWORKPNL));
	tc_menu_modify_string_utf8(hPopupMenu, IDC_SETTING, MF_BYCOMMAND, IDC_SETTING, MyStringUTF8(IDS_SETTING));
	tc_menu_modify_string_utf8(hPopupMenu, IDC_NETWORKSTG, MF_BYCOMMAND, IDC_NETWORKSTG, MyStringUTF8(IDS_NETWORKSTG));
	tc_menu_modify_string_utf8(hPopupMenu, IDC_DATETIME_Win10, MF_BYCOMMAND, IDC_DATETIME_Win10, MyStringUTF8(IDS_PROPDATE));
	tc_menu_modify_string_utf8(hPopupMenu, IDC_REMOVE_DRIVE0, MF_BYCOMMAND, IDC_REMOVE_DRIVE0, MyStringUTF8(IDS_ABOUTRMVDRV));
	tc_menu_modify_string_utf8(hPopupMenu, IDC_SHOWDIR, MF_BYCOMMAND, IDC_SHOWDIR, MyStringUTF8(IDS_OPENTCFOLDER));
	{
		char tcycleLabel[128];
		char tcalendarLabel[128];
		char tcapCaptureLabel[128];
		char tcapSettingsLabel[128];
		lstrcpyn(tcycleLabel, MyStringUTF8(IDS_TCYC_OPEN), (int)sizeof(tcycleLabel));
		lstrcpyn(tcalendarLabel, MyStringUTF8(IDS_TCAL_OPEN), (int)sizeof(tcalendarLabel));
		lstrcpyn(tcapCaptureLabel, MyStringUTF8(IDS_TCAP_CAPTURE), (int)sizeof(tcapCaptureLabel));
		lstrcpyn(tcapSettingsLabel, MyStringUTF8(IDS_TCAP_SETTING), (int)sizeof(tcapSettingsLabel));
		tc_menu_modify_string_utf8(hPopupMenu, IDC_TCARD_OPEN, MF_BYCOMMAND, IDC_TCARD_OPEN, MyStringUTF8(IDS_TCARD_OPEN));
		tc_menu_modify_string_utf8(hPopupMenu, IDC_TCYC_OPEN, MF_BYCOMMAND, IDC_TCYC_OPEN, tcycleLabel);
		tc_menu_modify_string_utf8(hPopupMenu, IDC_TCAL_OPEN, MF_BYCOMMAND, IDC_TCAL_OPEN, tcalendarLabel);
		tc_menu_modify_string_utf8(hPopupMenu, IDC_TCAP_CAPTURE, MF_BYCOMMAND, IDC_TCAP_CAPTURE, tcapCaptureLabel);
		tc_menu_modify_string_utf8(hPopupMenu, IDC_TCAP_SETTINGS, MF_BYCOMMAND, IDC_TCAP_SETTINGS, tcapSettingsLabel);
	}
	tc_menu_modify_string_utf8(hPopupMenu, IDC_SHOWPROP, MF_BYCOMMAND, IDC_SHOWPROP, MyStringUTF8(IDS_PROPERTY));
	tc_menu_modify_string_utf8(hPopupMenu, IDC_EXIT, MF_BYCOMMAND, IDC_EXIT, MyStringUTF8(IDS_EXITTCLOCK));
	tc_menu_modify_string_utf8(hPopupMenu, IDC_RESTART, MF_BYCOMMAND, IDC_RESTART, MyStringUTF8(IDS_RESTART));






}
