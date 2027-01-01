/*-----------------------------------------------------
  tclock.c
  customize the tray clock
  KAZUBON 1997-2001
-------------------------------------------------------*/
#include "tcdll.h"
#include "format_collect.h"
#include "minmode.h"
#include "../common/plugin_api.h"
#include "../common/holiday_jp.h"
#include "../common/plugin_transport.h"
#include "../common/analog_skin.h"
#include "../common/chime_schedule.h"
#include "../common/flip_clock.h"
#include "../common/led_clock.h"
#include "../common/led_surface.h"
#include "../common/ext_detach.h"
static ACS_OPTIONS g_extOptions;
static BOOL g_extDetachWanted, g_extDetachActive;
static BOOL ext_publish_hosts(const RECT* slot);
static HWND g_extHomes[EXT_DETACH_MAX];
static UINT g_extHomeCount,g_extFloatingMask;
static BYTE* g_extPackedFrame;
static SIZE_T g_extPackedCapacity;
static const BYTE* ext_pack_frame(const RECT* source);
static ACS_CONTEXT* g_extContext;
static FLP_CONTEXT* g_flipContext;
static LED_CONTEXT* g_ledContext;
static LED_OPTIONS g_ledOptions;
static int g_ledLayoutColumns;
static SIZE g_extSize;
static BOOL g_extTimer;
static void ext_stop_timer(void);
static void ext_draw_frame(void);
static BOOL ext_is_active(void)
{
    return g_extOptions.enabled && (g_extContext || g_flipContext || g_ledContext);
}
static int g_extDiameter;
static void ext_load_settings(void);
static int ext_get_slot(void);
static void ext_get_content(RECT* content, RECT* slot);
static void ext_draw_clock(const SYSTEMTIME* time);
static BOOL ext_update_surface(const SYSTEMTIME* time,const RECT* slot);
#include "resource.h"
#include "../version.h"
#include "../common/text_codec.h"
#include "../common/ini_io_utf8.h"
#include "../winuidll/wui_api.h"
#include "../winuidll/wui_taskbar.h"
static LED_SURFACE* g_ledSurface;
static LED_SURFACE* g_ledSubSurfaces[MAX_SUBSCREEN];
static void ext_stop_surfaces(void);
#include "../autoback_points.h"
#include "../common/taskbar_edge.h"
#include <math.h>
//#include <physicalmonitorenumerationapi.h>

#include    <wingdi.h>
#include	<shellapi.h>
#include <stdio.h>

#pragma     comment(lib,"msimg32.lib")

#define GRADIENT_FILL_RECT_H    0x00000000
#define GRADIENT_FILL_RECT_V    0x00000001
#define MAX_PROCESSOR               64

//グラフの記録数
#define MAXGRAPHLOG 600
#define MAX_MYCOLORS 16
#define TC_FS_FONT_CACHE_MAX 64
#define TC_FS_DRAW_MAX_RUNS 1024

//IDTIMERDLL_CHECKNETSTAT, IDTIMERDLL_SYSINFOのオフセット(ms)	added by TTTT
#define OFFSETMS_TIMER_SYSINFO	200
#define OFFSETMS_TIMER_NETSTAT	500

extern PSTR CreateFullPathName(HINSTANCE hmod, PSTR fname);
LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);



//tcdll.hに移動
//LRESULT CALLBACK WndProcSubClk(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
//void GetOrigSubClkDimensions(void);
//void StoreSpecificSubClockDimensions(int i);
//void ActivateSubClocks(void);
//void FindAllSubClocks(void);
//void DisableAllSubClocks(void);
//void DelayedUpdateSubClks(void);
//void DisableSpecificSubClock(int i);
//void SetAllSubClocks(void);
//void SetSpecificSubClock(int i);
//void CheckSubClocks(void);
//int GetSubClkIndexFromHWND(HWND tempHwndSubClk);
//void CalcSpecificSubClockSize(int i);
//BOOL GetInkWorkspaceSetting(void);

void InitClock();
void CreateClockDC(void);
void ReadData(void);
void InitSysInfo(void);
static void CollectFormatSources(void);
void OnTimer_Win10(void);	//added by TTTT
void OnTimerUpperTaskbar(void);
static void DrawClockFocusRect(HDC hdc);
void DrawClockSub(HDC hdc, SYSTEMTIME* pt, int beat100);
void DrawGraph(HDC hdc, int xclock, int yclock, int wclock, int hclock);
void UpdateSysRes(BOOL bbattery, BOOL bmem, BOOL bnet, BOOL bhdd, BOOL bcpu, BOOL bvol, BOOL bgpu, BOOL btemp);
void GetTimeZoneBias_Win10(void);
void getGraphVal();
void OntimerCheckNetStat_Win10(HWND hwnd); //added by TTTT
void SendStatusDLL2Main(void);
void GetPrevMainClockSize(void);
void CalcMainClockContentSize(void);
void CalcMainClockSize(void);
void RedrawMainTaskbar(void);
void RedrawTClock(void);
void SetTClockFont(void);
void GetTaskbarSize(void);
void RestartOnRefresh(void);
static void NormalizeUtf8InPlaceNoWriteback(char* value, int valueBytes);
static void RefreshAutoBackColors(BOOL force, const char* reason);
static int ReadTaskbarEdgeFromRegistry(void);
static void RefreshClockWorkFont(void);
static void StartupAutoAdjustPass(void);
static void ReadDataMinimal(void);
static void StartMinimalBackends(DWORD backendMask);
static void InitSysInfoMinimal(DWORD sysMask);
static void StartMinimalTimers(DWORD sysMask);
static void RestartOnRefreshMinimal(void);
static void FormatStyleLoadSettings(void);
static void FormatStyleClearFonts(void);

extern BOOL b_DebugLog;
extern HWND hwndTaskBarMain;
extern HWND hwndTrayMain;
extern HWND hwndWin11ReBarWin;
extern HWND hwndWin11ContentBridge;
extern HWND hwndWin11InnerTrayContentBridge;

typedef struct _WIN11_FIND_CLASS_CTX {
	const char* needle;
	HWND found;
} WIN11_FIND_CLASS_CTX;

static BOOL CALLBACK EnumFindClassContainsProc_Win11(HWND hwnd, LPARAM lParam)
{
	WIN11_FIND_CLASS_CTX* ctx = (WIN11_FIND_CLASS_CTX*)lParam;
	char className[128];

	if (!ctx || !ctx->needle || ctx->found) return FALSE;
	className[0] = 0;
	GetClassNameUTF8_DLL(hwnd, className, sizeof(className));
	if (className[0] && StrStrI(className, ctx->needle)) {
		ctx->found = hwnd;
		return FALSE;
	}
	return TRUE;
}

static HWND FindDescendantByClassContains_Win11(HWND root, const char* needle)
{
	WIN11_FIND_CLASS_CTX ctx;

	if (!IsWindow(root) || !needle || !needle[0]) return NULL;
	ctx.needle = needle;
	ctx.found = NULL;
	EnumChildWindows(root, EnumFindClassContainsProc_Win11, (LPARAM)&ctx);
	return ctx.found;
}

void RefreshWin11TaskbarHandles(void)
{

	if (!IsWindow(hwndTaskBarMain)) {
		hwndTaskBarMain = FindWindow("Shell_TrayWnd", "");
	}
	if (!IsWindow(hwndTrayMain) && IsWindow(hwndTaskBarMain)) {
		hwndTrayMain = FindWindowEx(hwndTaskBarMain, NULL, "TrayNotifyWnd", "");
	}
	if (!IsWindow(hwndWin11ReBarWin) && IsWindow(hwndTaskBarMain)) {
		hwndWin11ReBarWin = FindWindowEx(hwndTaskBarMain, NULL, "ReBarWindow32", NULL);
	}
	if (!IsWindow(hwndWin11ContentBridge) && IsWindow(hwndTaskBarMain)) {
		hwndWin11ContentBridge = FindWindowEx(hwndTaskBarMain, NULL, "Windows.UI.Composition.DesktopWindowContentBridge", NULL);
		if (!IsWindow(hwndWin11ContentBridge)) {
			hwndWin11ContentBridge = FindDescendantByClassContains_Win11(hwndTaskBarMain, "DesktopWindowContentBridge");
		}
	}
	if (!IsWindow(hwndWin11InnerTrayContentBridge) && IsWindow(hwndTrayMain)) {
		hwndWin11InnerTrayContentBridge = FindWindowEx(hwndTrayMain, NULL, "Windows.UI.Composition.DesktopWindowContentBridge", NULL);
		if (!IsWindow(hwndWin11InnerTrayContentBridge)) {
			hwndWin11InnerTrayContentBridge = FindDescendantByClassContains_Win11(hwndTrayMain, "DesktopWindowContentBridge");
		}
	}

}

void GetMainClock(void);
void SetMainClockOnTasktray(void);
LRESULT CALLBACK SubclassTrayProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);
BOOL IsVertTaskbar(HWND hwndTaskBarMain);
void DrawBarMeter(HWND hwnd, HDC hdc, int wclock, int hclock, int bar_right, int bar_left,
	int bar_bottom, int bar_top, int value, COLORREF color, BOOL b_Horizontal, BOOL b_ToLeft);
void DrawBarMeter2(HWND hwnd, HDC hdc, int wclock, int hclock, int bar_right, int bar_left,
	int bar_bottom, int bar_top, int value, COLORREF color, BOOL b_Horizontal);
void Textout_Tclock_Win10_3(int x, int y, const char* sp, int len, int infoval);

COLORREF TextColorFromInfoVal(int infoval);
void ClearGraphData(void);

void GetTaskbarColor_Win11Type2(BOOL bBoundary);
static BOOL wui_draw_probe(HDC hdc);
static void wui_repaint(void);
static COLORREF tc_clr(COLORREF col);
static COLORREF tc_txtclr(int infoval);
static BOOL wui_fill_state(TC_DISPLAY_BACKEND_RENDER_STATE* state, SYSTEMTIME* pt, int beat100);
static void wui_push_frame(TC_DISPLAY_BACKEND_RENDER_STATE* state);
static BOOL wui_sync_localview(void);
static void wui_drop_localres(void);
static BOOL wui_make_localres(void);
static BOOL wui_run_pass(void);
static void wui_refresh(BOOL drawing);
static void wui_reset_host(void);
static void wui_stop_host(void);
static void wui_draw_gdi(HDC hdc, SYSTEMTIME* pt, int beat100);
static void wui_draw_body(HDC hdc, SYSTEMTIME* pt, int beat100);
static void wui_draw_main(HDC hdc, SYSTEMTIME* pt, int beat100);
static BOOL wui_load_dll(void);
static void wui_unload_dll(void);



//tcdll.hに移動
//LRESULT CALLBACK SubclassTrayProc_Win11(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);
//LRESULT CALLBACK WndProcWin11Notify(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
//void CreateWin11MainClock(void);
//void CreateWin11Notify(void);
//void ReCreateWin11Notify(void);
//HWND CreateWin11SubClock(HWND tempHwndTaskbar);
//void DrawWin11Notify(void);
//void LoadBitMapWin11Notify(void);
//void SetMainClockOnTasktray_Win11(void);
//void GetWin11TaskbarType(void);
//void SetModifiedWidthWin11Tray(void);
//void GetWin11ElementSize(void);
//void GetWin11TrayWidth(void);





static BOOL bTooltipTimerStart = FALSE;
extern BOOL bEnableTooltip;



void ResolveRecoveryStartupState(void);
BOOL b_ExistLTEProfile = FALSE;
BOOL b_ExistMeteredProfile = FALSE;

//////BOOL b_UsageRetrieveInternetProfile = TRUE;

int AdjustThreshold = 200;
BOOL b_FlagTimerAdjust = FALSE;

/*------------------------------------------------
  shared data among processes
--------------------------------------------------*/
#ifdef _MSC_VER
#pragma data_seg("MYDATA")
//dllmainと共有するデータ(dllの共有データ？)はこのdata_segの中に入れる必要があり、また宣言時に初期化が必要
HWND hwndTClockExeMain = NULL;
HWND hwndTaskBarMain = NULL;

char szShareBuf[81] = { 0 };
#pragma data_seg()
#else
extern HWND hwndTClockExeMain;
extern HWND hwndTaskBarMain;
#endif

HWND hwndTrayMain = NULL;
HWND hwndDesktop = NULL;
static HWND hwndTraySubclassMain = NULL;

//以下の配列の初期化はFindAllSubClocksのループの中で行う。
HWND hwndTaskBarSubClk[MAX_SUBSCREEN];
HWND hwndClockSubClk[MAX_SUBSCREEN];
HWND hwndOriginalWin11SubClk[MAX_SUBSCREEN];
BOOL bEnableSpecificSubClk[MAX_SUBSCREEN];
BOOL bSuppressUpdateSubClk[MAX_SUBSCREEN];

int heightSubClock[MAX_SUBSCREEN];
int widthSubClock[MAX_SUBSCREEN];
int widthMainClockContent, heightMainClockContent;
int widthMainClockFrame, heightMainClockFrame;

BOOL bEnableSubClks = FALSE;



/*------------------------------------------------
  globals
--------------------------------------------------*/
HANDLE hmod = 0;

HWND hwndClockMain = NULL;
HWND hwndTClockBarWin11 = NULL;
WNDPROC oldWndProc = NULL;
static HWND hwndClockMainSubclass = NULL;
WNDPROC oldWndProcSub[MAX_SUBSCREEN] = { NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL };

typedef struct {
	const TCHAR* className;
} TC_CLOSE_CLASS_CTX;

static BOOL CALLBACK CloseClassChildProc(HWND hwnd, LPARAM lParam)
{
	TC_CLOSE_CLASS_CTX* ctx = (TC_CLOSE_CLASS_CTX*)lParam;
	TCHAR className[64];

	if (!ctx || !ctx->className) return TRUE;
	if (!GetClassName(hwnd, className, (int)(sizeof(className) / sizeof(className[0])))) return TRUE;
	if (lstrcmp(className, ctx->className) != 0) return TRUE;

	DestroyWindow(hwnd);
	return TRUE;
}

static BOOL CALLBACK CloseClassTopProc(HWND hwnd, LPARAM lParam)
{
	CloseClassChildProc(hwnd, lParam);
	EnumChildWindows(hwnd, CloseClassChildProc, lParam);
	return TRUE;
}

static void CloseClassWindows(const TCHAR* className)
{
	TC_CLOSE_CLASS_CTX ctx;
	ctx.className = className;
	EnumWindows(CloseClassTopProc, (LPARAM)&ctx);
}
WNDPROC oldProcTaskbarContentBridge_Win11;

BOOL bTimer = FALSE;
BOOL bTimerDLLMainAdjust = FALSE;
HDC hdcClock = NULL;
HDC hdcClock_work = NULL;

HDC HDC_Stored_Desktop = NULL;
HDC HDC_Stored_ContentBridge_Win11 = NULL;
HDC HDC_Stored_TaskbarMain = NULL;


static HGDIOBJ hbmpClockOld = NULL;
HBITMAP hbmpClock = NULL;
HBITMAP hbm_DIBSection = NULL;
HBITMAP hbm_DIBSection_work = NULL;
BITMAPINFO bmi_MainClock;

HFONT hFon = NULL;
HFONT hFonWork = NULL;
HFONT hFontNotify = NULL;

COLORREF colback, colback2, colfore;
static TC_FS_RULESET g_formatStyleRules;
static TC_FS_STYLE g_formatStyleOverlays[TC_FORMAT_MAX_SPANS];
static TC_FS_REPORT g_formatStyleReport;
static TC_FS_STYLE g_formatStyleBase;
typedef struct TC_FS_FONT_ENTRY {
	WCHAR face[LF_FACESIZE];
	int size;
	BYTE bold;
	BYTE italic;
	HFONT font;
} TC_FS_FONT_ENTRY;
typedef struct TC_FS_DRAW_RUN {
	int start;
	int length;
	int line;
	int x;
	int y;
	int width;
	TEXTMETRICW metrics;
	HFONT font;
	TC_FS_STYLE style;
} TC_FS_DRAW_RUN;
static TC_FS_FONT_ENTRY g_formatStyleFonts[TC_FS_FONT_CACHE_MAX];
static int g_formatStyleFontCount = 0;
static TC_FS_DRAW_RUN g_formatStyleRuns[TC_FS_DRAW_MAX_RUNS];
static int g_formatStyleRunCount = 0;
static LONG g_formatStyleWidthWatermark = 0;
static LONG g_formatStyleHeightWatermark = 0;
static BOOL g_formatStyleResizePending = FALSE;
static BOOL FormatStyleBuildRuns(HDC hdc, const WCHAR* text, const char* info,
	const TC_FORMAT_SPANS* spans, BOOL* matchedAny);
static BOOL FormatStyleLayoutRuns(HDC hdc, const WCHAR* text, int xcenter, int yclock,
	int wclock, int hclock, LONG* measuredWidth, LONG* measuredHeight);
static void FormatStyleUpdateWatermark(LONG textWidth, LONG textHeight);
/* Host style rules override provider styles field by field; provider fields the
   rules do not set survive. Host value rewrites are not applied to provider text. */
static void fs_merge_host(const WCHAR* text, TC_FORMAT_SPANS* spans)
{
	static TC_FS_STYLE overlays[TC_FORMAT_MAX_SPANS]; /* clock thread only */
	int i;
	if (!spans->count || !TcFormatStyleResolveFrame(&g_formatStyleRules, text, lstrlenW(text),
		spans, overlays, TC_FORMAT_MAX_SPANS)) return;
	for (i = 0; i < spans->count; i++) TcFormatStyleMerge(&spans->items[i].style, &overlays[i]);
}
static void fs_format_frame(WCHAR* text, int capacity, char* info, SYSTEMTIME* time,
	int beat100, const WCHAR* formatText, TC_FORMAT_SPANS* spans)
{
	if (fbr_format(text, capacity, info, time, beat100, formatText, spans)) {
		if (g_formatStyleRules.enabled) fs_merge_host(text, spans);
		return;
	}
	if (!g_formatStyleRules.enabled) {
		/* Reached only with an active bridge; keep the plain built-in result. */
		MakeFormatW(text, capacity, info, time, beat100, formatText);
		return;
	}
	MakeFormatExW(text, capacity, info, time, beat100, formatText, spans);
	if (!TcFormatStyleTransform(&g_formatStyleRules, text, capacity, info, spans)) {
		spans->overflow = TRUE;
		if (b_DebugLog) writeDebugLog_Win10("[tclock.c][FormatStyle] frame transformation failed", 999);
	}
}
BOOL fillbackcolor = FALSE;
DWORD grad;
static AB_POINTS g_abPoints[AB_PROFILE_COUNT];
static int g_abModes[AB_PROFILE_COUNT];
static AB_OFFSETS g_abSideOffsets;
static int g_abColorProfile = -1;
// Owned-window destruction can reenter teardown on the taskbar thread.
static BOOL g_clkEnding = FALSE;

BOOL bAutoBackMatchTaskbar = TRUE;
int autoBackAlpha = 96;
int autoBackBlendRatio = 65;
int autoBackRefreshSec = 5;
int autoBackSampleClockOffset = -1;
int autoBackSampleShowDesktopOffset = -2;
BOOL bAutoBackTransparencyEnabled = TRUE;
COLORREF autoBackColorFirst = RGB(32, 32, 32);
COLORREF autoBackColorSecond = RGB(48, 48, 48);
static DWORD tickAutoBackLastRefresh = 0;
static DWORD tickAutoBackLastAttempt = 0;
static BOOL bAutoBackInitialized = FALSE;
static BOOL g_abThemePending = FALSE;
static TBE_REGION g_tbeRegion = {0};
static TBE_FRAME g_tbeFrame = {0};
BOOL bTimerCheckNetStat = FALSE;	//Added by TTTT
BOOL bTimerAdjust_SysInfo = FALSE;
BOOL bTimerAdjust_NetStat = FALSE;
COLORREF ColorWeekdayText = RGB(0, 0, 0);
BOOL bSaturday = FALSE;
BOOL bSunday = FALSE;
BOOL b_DayChange = FALSE;

COLORREF originalColorTaskbar = RGB(0, 0, 0);
COLORREF originalColorTaskbar_ForWin11Notify = RGB(0, 0, 0);
COLORREF originalColorTaskbarEdge = RGB(0, 0, 0);

// add by 505 =================================
static BOOL bGetingFocus = FALSE;

enum {
	TC_DISPLAY_BACKEND_GDI = 0,
	TC_DISPLAY_BACKEND_WINUI = 1
};

static int g_wuiCfg = TC_DISPLAY_BACKEND_GDI;
static DWORD g_wuiTextRenderer = 0;
static int g_wuiMode = TC_DISPLAY_BACKEND_GDI;
static int g_wuiViewMode = TC_DISPLAY_BACKEND_GDI;
static BOOL g_wuiDrawOn = FALSE;
static BOOL g_wuiViewOn = FALSE;
static BOOL g_wuiOwnIntent = FALSE;
static BOOL g_wuiOwnTried = FALSE;
static BOOL g_wuiTakeTried = FALSE;
static BOOL g_wuiTakeFail = FALSE;
static BOOL g_wuiFallback = FALSE;
static HMODULE g_wuiDll = NULL;
static BOOL(WINAPI* g_wuiCreateHost)(HWND) = NULL;
static void (WINAPI* g_wuiDestroyHost)(void) = NULL;
static BOOL(WINAPI* g_wuiUpdateState)(const TC_DISPLAY_BACKEND_RENDER_STATE*) = NULL;
static BOOL(WINAPI* g_wuiApplyState)(const TC_DISPLAY_BACKEND_RENDER_STATE*) = NULL;
static BOOL(WINAPI* g_wuiRefreshHost)(void) = NULL;
static BOOL(WINAPI* g_wuiSetTooltip)(const WCHAR*, BOOL, HFONT, COLORREF, UINT, UINT, UINT) = NULL;
static BOOL(WINAPI* g_wuiRefreshTooltip)(const WUI_TOOLTIP_STATE*) = NULL;
static BOOL(WINAPI* g_wuiIsTooltip)(HWND) = NULL;
static BOOL(WINAPI* g_wuiFitTooltip)(HWND) = NULL;
static BOOL g_wuiDllLive = FALSE;
static BOOL(WINAPI* g_wuiApplySecondary)(HWND, const TC_DISPLAY_BACKEND_RENDER_STATE*, const RECT*) = NULL;
static void(WINAPI* g_wuiDestroySecondary)(HWND) = NULL;
static BOOL g_wuiSubReady[MAX_SUBSCREEN] = {0};
static BOOL g_wuiHostOn = FALSE;
static BOOL g_wuiHostReady = FALSE;
static BOOL g_wuiHostLinked = FALSE;
static BOOL g_wuiDrawTried = FALSE;
static BOOL g_wuiDrawReady = FALSE;
static BOOL g_wuiCanOwn = FALSE;
static BOOL g_wuiPulseReq = FALSE;
static BOOL g_wuiPulseOn = FALSE;
static BOOL g_wuiLocalViewOn = FALSE;
static BOOL g_wuiLocalResOn = FALSE;
static BOOL g_wuiBgOnly = FALSE;
static BOOL g_wuiSubOnly = FALSE;
static BOOL g_wuiStyleFallback = FALSE;
static BOOL g_wuiFrameActive = FALSE;
static BOOL g_wuiFrameValid = FALSE;
static BOOL g_wuiFrameRunsReady = FALSE;
static WCHAR g_wuiFrameText[4096];
static char g_wuiFrameInfo[4096];
static TC_FORMAT_SPANS g_wuiFrameSpans;
static SIZE g_wuiLocalSize = { 0, 0 };
static DWORD g_wuiLocalGen = 0;
static DWORD g_wuiResGen = 0;
static ULONGLONG g_wuiProbeTick = 0;
static HDC g_wuiResDC = NULL;
static HBITMAP g_wuiResBmp = NULL;
static HGDIOBJ g_wuiResBmpOld = NULL;


enum {
	ANALOG_CLOCK_NOTREAD,
	ANALOG_CLOCK_NOTUSE,
	ANALOG_CLOCK_USE
};
enum {
	ANALOG_CLOCK_POS_LEFT,
	ANALOG_CLOCK_POS_RIGHT,
	ANALOG_CLOCK_POS_MIDDLE
};
#define ACLOCK_SIZE_CX	18
#define ACLOCK_SIZE_CY	18
#define WIDTHBYTES(bits)    (((bits) + 31) / 32 * 4)
int nAnalogClockUseFlag = ANALOG_CLOCK_NOTREAD;

SIZE sizeAClock = { 0, 0 };
int nAnalogClockPos = ANALOG_CLOCK_POS_LEFT;
static HDC hdcAnalogClock = NULL;
static HBITMAP hbmpAnalogClock = NULL;
static HBITMAP hbmpAnalogClockMask = NULL;
static HDC hdcAnalogClockMask  = NULL;
static LPBYTE lpbyAnalogClockMask = NULL;
static int nHourPenWidth = 2;
static int nMinPenWidth = 1;
static HPEN hpenHour = NULL;
static HPEN hpenMin = NULL;
static int nAnalogClockHPos = 0;
static int nAnalogClockVPos = 0;
static COLORREF colAClockHourHandColor = RGB(255, 0, 0);
static COLORREF colAClockMinHandColor = RGB(0, 0, 255);
static TCHAR szAnalogClockBmp[MAX_PATH] = "";
static SIZE  sizeAnalogBitmapSize = { 0, 0 };
static BOOL InitAnalogClockData(HWND hWnd);
static BOOL bGraphTimerStart = FALSE;
char format[1024];
static WCHAR* g_formatW = NULL; /* Wide version of format[], dynamically allocated */
BOOL bHour12, bHourZero;
SYSTEMTIME LastTime;
int beatLast = -1;
int bDispSecond = FALSE;
int nDispBeat = 0;
int nBlink = 0;		//Integer for TEST, This should be Zero
int nChime = 0;
int BlinksOnChime = 3;
int dwidth = 0, dheight = 0, dvpos = 0, dlineheight = 0, dclkvpos = 0;
BOOL bDispSysInfo = FALSE, bTimerSysInfo = FALSE;
static BOOL g_netDisplay = FALSE, g_netEnabled = FALSE;
static WCHAR g_netDisplayText[4096];
BOOL bGetBattery = FALSE, bGetMem = FALSE,
bGetPm = FALSE, bGetNet = FALSE, bGetHdd = FALSE, bGetCpu = FALSE, bGetVol = FALSE, bGetGpu = FALSE, bGetTemp = FALSE;
int iFreeRes[3] = {0,0,0}, totalCPUUsage = 0, iBatteryLife = 0, iVolume = 0, totalGPUUsage = 0;
extern int CPUUsage[];
BOOL b_SoundCapability = FALSE;
int iCPUClock[MAX_PROCESSOR] = {0};
MEMORYSTATUSEX msMemory;
BOOL bClockShadow = FALSE;
BOOL bClockBorder = FALSE;
BOOL bVolRedraw = FALSE;
int nShadowRange = 1;
COLORREF colShadow;
int nTextPos = 0;
BOOL bRClickMenu = FALSE;
int tEdgeTop;
int tEdgeLeft;
int tEdgeBottom;
int tEdgeRight;

//Addby ひまじん
BOOL checknet=FALSE;
BOOL bGraph = FALSE;
BOOL bLogGraph = FALSE;
BOOL bGraphTate = FALSE;
BOOL bReverseGraph = FALSE;
BOOL bGraphRedraw = FALSE;
BOOL bEnableGPUGraph = TRUE;
BOOL bUseBarMeterColForGraph = FALSE;
int NetGraphScaleRecv = 100;
int NetGraphScaleSend = 100;
int GraphL=0;
int GraphT=0;
int GraphR=0;
int GraphB=0;
int GraphType=1;
double sendlog[MAXGRAPHLOG+1] = { 0 };
double recvlog[MAXGRAPHLOG+1] = { 0 };
COLORREF ColSend,ColRecv,ColSR;
COLORREF ColorCPUGraph, ColorCPUGraph2, ColorGPUGraph;
int graphInterval = 1;
int graphMode = 1;
//int cpuHigh;

extern HWND hwndStart;
extern HWND hwndStartMenu;
extern int codepage;

static int ConvertClockTextToWide(const char* sp, int len, WCHAR* wbuf, int cchWide)
{
	int wlen;

	if(!sp || !wbuf || cchWide <= 1) return 0;
	if(len < 0) len = (int)strlen(sp);
	if(len <= 0) { wbuf[0] = L'\0'; return 0; }

	wlen = tc_ansi_bytes_to_utf16_compat((UINT)codepage, sp, len, wbuf, cchWide);
	if(wlen <= 0) {
		return 0;
	}
	wbuf[wlen] = L'\0';
	return wlen;
}

static BOOL ClockGetTextExtentCompat(HDC hdc, const char* sp, int len, SIZE* psz)
{
	WCHAR wbuf[2048];
	int wlen = ConvertClockTextToWide(sp, len, wbuf, _countof(wbuf));
	BOOL ok = FALSE;

	if(wlen > 0)
		ok = GetTextExtentPoint32W(hdc, wbuf, wlen, psz);
	if(!ok)
		ok = GetTextExtentPoint32(hdc, sp, len, psz);
	return ok;
}

static void ClockTextOutCompat(HDC hdc, int x, int y, const char* sp, int len)
{
	WCHAR wbuf[2048];
	int wlen = ConvertClockTextToWide(sp, len, wbuf, _countof(wbuf));
	BOOL ok = FALSE;

	if(wlen > 0)
		ok = TextOutW(hdc, x, y, wbuf, wlen);
	if(!ok)
		/* Compatibility boundary: keep ANSI draw fallback for rare conversion failure paths. */
		ok = TextOut(hdc, x, y, sp, len);
}

static BOOL ClockGetTextExtentCompatW(HDC hdc, const WCHAR* sp, int wlen, SIZE* psz)
{
	if (!sp || wlen <= 0 || !psz) return FALSE;
	return GetTextExtentPoint32W(hdc, sp, wlen, psz);
}

static void ClockTextOutCompatW(HDC hdc, int x, int y, const WCHAR* sp, int wlen)
{
	BOOL ok = FALSE;
	if (sp && wlen > 0)
		ok = TextOutW(hdc, x, y, sp, wlen);
}

// XButton Messages
#define WM_XBUTTONDOWN                  0x020B
#define WM_XBUTTONUP                    0x020C


// Added by TTTT for Win10AU (WIN10RS1) compatibility
#define SUBCLASSTRAY_ID		2

static void SetTraySubclassMain(HWND hwndTray, SUBCLASSPROC proc, HWND hwndClock)
{
	if (!IsWindow(hwndTray) || !proc) {
		return;
	}
	if (hwndTraySubclassMain && hwndTraySubclassMain != hwndTray && IsWindow(hwndTraySubclassMain)) {
		RemoveWindowSubclass(hwndTraySubclassMain, proc, SUBCLASSTRAY_ID);
	}
	SetWindowSubclass(hwndTray, proc, SUBCLASSTRAY_ID, (DWORD_PTR)hwndClock);
	hwndTraySubclassMain = hwndTray;
}

static void RemoveTraySubclassMain(SUBCLASSPROC proc)
{
	if (!proc) {
		return;
	}
	if (hwndTraySubclassMain && IsWindow(hwndTraySubclassMain)) {
		RemoveWindowSubclass(hwndTraySubclassMain, proc, SUBCLASSTRAY_ID);
	}
	hwndTraySubclassMain = NULL;
}

int     g_winver = WIN10;              // Windows version, currently set as WIN10(non AU)
BOOL    g_bVertTaskbar = FALSE;        // vertical taskbar ?
#define TC_TASKBAR_EDGE_UNKNOWN (-1)
#define TC_TASKBAR_EDGE_LEFT 0
#define TC_TASKBAR_EDGE_TOP 1
#define TC_TASKBAR_EDGE_RIGHT 2
#define TC_TASKBAR_EDGE_BOTTOM 3

int     prevWidthMainClock;      // original clock width
int     prevHeightMainClock;      // original clock height
int		origSubClockWidth[MAX_SUBSCREEN], origSubClockHeight[MAX_SUBSCREEN];
int		widthSubTaskbar[MAX_SUBSCREEN], heightSubTaskbar[MAX_SUBSCREEN];



int g_InternetConnectStat_Win10 = -1;	//added for Internet Connectionstatus by TTTT
char icp_SSID_APName[32];
char activeSSID[TC_NETLABEL_BYTES];
char activeAPName[TC_NETLABEL_BYTES];

// IP addresses added by TTTT
char ipLTE[32];
char ipEther[32];
char ipWiFi[32];
char ipVPN[32];


int currentLTEProfNum = -1;
int previousLTEProfNum = 0;
int internetConnectProfNum = -1;
int profileNumber_WiFi = -1;
int profileNumber_Ethernet = -1;
const int kMegabytesPerGigabyte = 1024;
BOOL b_DebugLog = FALSE;
BOOL b_DebugLog_RegAccess = FALSE;
BOOL b_DebugLog_Specific = FALSE;
static LONG g_depth_ReadData = 0;
static LONG g_refresh_in_progress = 0;
static LONG g_refresh_pending = 0;

int WinBuildNumber = 0;
//int Win11Type = 0;

char g_mydir_dll[MAX_PATH]; // folder of the clock dll (UTF-8)

char strVPN_Keywords[256];
char strVPN_Excludes[256];
char strEthernet_Keywords[256];

BOOL b_CompactMode = FALSE;
BOOL b_SafeMode = FALSE;
BOOL b_ExcessNetProfiles = FALSE;
BOOL muteStatus = FALSE;	//added by TTTT for volume

char strBuf[32];
char strLTE[32];
char charLTE[32];
char strMute[32];

BOOL b_MeteredNetNow = FALSE;
BOOL b_AutoClearLogFile = TRUE;
int AutoClearLogLines = 1000;
int LogLineCount = 1000;

char previousLTEProfName[256];
BOOL b_NormalLog = FALSE;		//added by TTTT

// For BarMeter Added by TTTT
//Color Chart
//黒：0
//灰色：12632256
//薄い灰色：12632256
//白：16777215
//赤：255
//紺色：8388608
//青：16711680
//水色：16776960
//緑：65280
//黄色：65535
//ピンク：16711935

BOOL b_UseBarMeterBL = FALSE;
BOOL b_BatteryLifeAvailable = TRUE;

COLORREF ColorBarMeterBL_Charge = RGB(255, 165, 0);
COLORREF ColorBarMeterBL_High = RGB(0, 0, 255);
COLORREF ColorBarMeterBL_Mid = RGB(0, 255, 0);
COLORREF ColorBarMeterBL_Low = RGB(255, 0, 0);
int BarMeterBL_Left = 230;
int BarMeterBL_Right = 220;
int BarMeterBL_Bottom = 0;
int BarMeterBL_Top = 0; 

int BarMeterBL_Threshold_High = 50;
int BarMeterBL_Threshold_Mid = 25;

int BarMeterCU_Threshold_High = 70;
int BarMeterCU_Threshold_Mid = 50;

BOOL b_BarMeterVL_Horizontal = FALSE;
BOOL b_BarMeterBL_Horizontal = FALSE;
BOOL b_BarMeterCU_Horizontal = FALSE;
BOOL b_BarMeterNet_Horizontal = FALSE;

BOOL b_BarMeterVL_HorizontalToLeft = FALSE;
BOOL b_BarMeterBL_HorizontalToLeft = FALSE;
BOOL b_BarMeterCU_HorizontalToLeft = FALSE;
BOOL b_BarMeterNet_HorizontalToLeft = FALSE;

BOOL b_UseBarMeterCU = FALSE;
COLORREF ColorBarMeterCU_High = RGB(255, 0, 0);
COLORREF ColorBarMeterCU_Mid = RGB(0, 0, 255);
COLORREF ColorBarMeterCU_Low = RGB(0, 255, 0);
int BarMeterCU_Left = 210;
int BarMeterCU_Right = 200;
int BarMeterCU_Bottom = 0;
int BarMeterCU_Top = 0;

BOOL b_UseBarMeterGU = FALSE;
COLORREF ColorBarMeterGPU = RGB(0, 255, 255);
int BarMeterGU_Left = 190;
int BarMeterGU_Right = 180;
int BarMeterGU_Bottom = 0;
int BarMeterGU_Top = 0;

BOOL b_UseBarMeterCore = FALSE;
int NumberBarMeterCore = 10;
COLORREF ColorBarMeterCore_High = RGB(255, 0, 0);
COLORREF ColorBarMeterCore_Mid = RGB(0, 0, 255);
COLORREF ColorBarMeterCore_Low = RGB(0, 255, 0);
int BarMeterCore_Left = 200;
int BarMeterCore_Right = 190;
int BarMeterCore_Bottom = 0;
int BarMeterCore_Top = 0;
int BarMeterCore_Pitch = 5;

BOOL b_UseBarMeterVL = FALSE;
COLORREF ColorBarMeterVL = RGB(0, 255, 0);
COLORREF ColorBarMeterVL_Mute = RGB(255, 0, 0);
int BarMeterVL_Left = 260; 
int BarMeterVL_Right = 250;
int BarMeterVL_Bottom = 0;
int BarMeterVL_Top = 0;

BOOL b_UseBarMeterNet = FALSE;
COLORREF ColorBarMeterNet_Recv = RGB(0, 255, 0);
COLORREF ColorBarMeterNet_Send = RGB(255, 0, 0);
int BarMeterNetRecv_Left = 305;
int BarMeterNetRecv_Right = 300;
int BarMeterNetRecv_Bottom = 0;
int BarMeterNetRecv_Top = -1;
int BarMeterNetSend_Left = 315;
int BarMeterNetSend_Right = 310;
int BarMeterNetSend_Bottom = 0;
int BarMeterNetSend_Top = 0;
BOOL b_BarMeterNet_LogGraph = FALSE;

extern BOOL b_Charging;

COLORREF MyColorTT[MAX_MYCOLORS];
COLORREF MyColorTT_CU(void);
COLORREF MyColorTT_VL(void);
COLORREF MyColorTT_BL(void);
COLORREF MyColorTT_GU(void);

COLORREF MyColorTT_Core(int iCPU);

int NetBarMeterSend, NetBarMeterRecv;
extern double net[];
int LogDigit = 4;
int LogDigit2 = 4;
int NetMIX_Length = 10;
int SSID_AP_Length = 10;

int ExtTXT_Length = 128;
char ExtTXT_String[129];

int TimerCountForSec = 1000;
int intervalTimerAdjust = 0;
BOOL b_InitialTimerAdjust = FALSE;
int startupAutoAdjustRetryRemaining = 0;
BOOL b_ModernStandbySupported = FALSE;
BOOL b_Sleeping = FALSE;

int offsetBottomOfMeter = 0;
BOOL IsHoliday_Win10(SYSTEMTIME* pt);

extern BOOL flag_VPN;
BOOL b_English = FALSE;

static RGBQUAD* m_color_start = NULL, *m_color_end;
static RGBQUAD* m_color_work_start = NULL, *m_color_work_end;

//Check_Light_Theme_Win10用
//BOOL b_System_Light_Theme = FALSE;
//BOOL b_Apps_Light_Theme = FALSE;
//BOOL b_Transparency_Theme = FALSE;

char strAdditionalMountPath[10][64];
COLORREF colorBG_original = RGB(0, 0, 0);
int currentTimeZoneBiasMin = 0;
int timezoneBiasMin[256];
int iHourTransition = -1, iMinuteTransition = -1;
int originalWidthTaskbar = 0;
int originalHeightTaskbar = 0;
int originalPosYTaskbar = 0;

int widthTaskbar = 0;
int heightTaskbar = 0;
int posXTaskbar = 0;
int posYTaskbar = 0;
BOOL bAutoRestart = TRUE;

//Win11対応関連
//Win11対応自作ウィンドウモードフラグ
BOOL bWin11Main = FALSE;
BOOL bWin11Sub = FALSE;
BOOL bWin11LayoutDegraded = FALSE;
BOOL bWin11MainClockHandleFound = FALSE;

//Win11用関連ウィンドウハンドル
HWND hwndWin11ReBarWin = NULL;
HWND hwndWin11ContentBridge = NULL;
HWND hwndWin11InnerTrayContentBridge = NULL;
HWND hwndWin11Notify = NULL;
HWND hwndWin11ClockMask = NULL;
HWND hwndOriginalWin11MainClk = NULL;

//通知ウィンドウ用
//利用設定・フラグ
BOOL bEnabledWin11Notify = TRUE;	//利用するかどうか(通知ウィンドウ自体は常に作る)
BOOL bEnableWin11NotifyIcon = TRUE;	//上記がTRUEの際にTClock-Win10オリジナルの通知アイコンを表示するか
//通知ウィンドウ描画用
HDC hdcYesWin11Notify = NULL;
HDC hdcNoWin11Notify = NULL;
HDC hdcFocusWin11Notify = NULL;
HDC hdcWin11Notify = NULL;

HBITMAP hbm_DIBSection_YesWin11Notify = NULL;
HBITMAP hbm_DIBSection_NoWin11Notify = NULL;
HBITMAP hbm_DIBSection_FocusWin11Notify = NULL;
HBITMAP hbm_DIBSection_Win11Notify = NULL;
HBITMAP hbmpIconYesWin11Notify = NULL;
HBITMAP hbmpIconNoWin11Notify = NULL;
HBITMAP hbmpIconFocusWin11Notify = NULL;

RGBQUAD* m_color_Win11Notify_start = NULL;
RGBQUAD* m_color_Win11Notify_end = NULL;
RGBQUAD* m_color_YesWin11Notify_start = NULL;
RGBQUAD* m_color_YesWin11Notify_end = NULL;
RGBQUAD* m_color_NoWin11Notify_start = NULL;
RGBQUAD* m_color_NoWin11Notify_end = NULL;
RGBQUAD* m_color_FocusWin11Notify_start = NULL;
RGBQUAD* m_color_FocusWin11Notify_end = NULL;
COLORREF colWin11Notify = RGB(255, 255, 255);
//現時点で通知が出ているかどうか
BOOL bExistWin11Notify = FALSE;
//通知ウィンドウのサイズ
int widthWin11Notify = 0;
int heightWin11Notify = 0;
//通知ウィンドウ内のアイコン左上位置とサイズ
POINT posNotifyIcon;
POINT posNotifyText;
int widthNotifyIcon, heightNotifyIcon;
int posXShowDesktopArea;

//メイン時計(自作)処理用変数
int widthWin11Clock = 0;
int heightWin11Clock = 0;
//部品サイズ(元のWin11通知領域の解析用)
int widthWin11Icon = 32;
int widthWin11Button = 30;
int origWidthWin11Tray = 0;
int origHeightWin11Tray = 0;
int defaultWin11ClockWidth = 999;
int defaultWin11NotificationWidth = 100;
int adjustWin11TrayYpos = 0;

//調整用
int adjustWin11TrayCutPosition = 0;
int adjustWin11DetectNotify = 0;
int adjustWin11ClockWidth = 0;
//配置・カット処理の結果得られる値
int cutOffWidthWin11Tray = 0;
int modifiedWidthWin11Tray = 250;
int posXMainClock = 0;

//『小さいタスクバー』かどうか
int typeWin11Taskbar = 1;
//『小さいタスクバー』でトレイ位置調整するかどうか
BOOL bAdjustTrayWin11SmallTaskbar = TRUE;
// [Win11] NativeClockMod=1 while the HideClock policy is off: the shell clock shows TClock's clock.
BOOL bWin11NativeClockMod = FALSE;
BOOL w11_is_clock_hidden(void);
BOOL w11_is_clock_enabled(void);
/* NativeClockMod=1 in the INI, whether or not the shell clock can carry it now. */
static BOOL g_nativeModWanted = FALSE;
/* The Windows clock setting this clock started with: -1 until read. A change restarts TClock. */
static int g_nativeClockEnabled = -1;
static int g_nativeChangeTicks = 0;

//通知領域用オブジェクト
HBRUSH hBrushWin11Notify;
HPEN hPenWin11Notify;

//ContentBridge移動操作トークン
//BOOL bTokenMoveContentBridge = FALSE;

//Focus Assist状態
//https://stackoverflow.com/questions/53407374/is-there-a-way-to-detect-changes-in-focus-assist-formerly-quiet-hours-in-windo
//	not_supported = -2,
//	failed = -1,
//	off = 0,
//	priority_only = 1,
//	alarms_only = 2
int intWin11FocusAssist = 0;
int intWin11FocusAssistPrev = 99;
int intWin11NotificationNumber = 0;
int intWin11NotificationNumberPrev = 999;

int offsetClockMS = 0;






BOOL b_EnableChime = FALSE; 
BOOL b_EnableBlinkOnChime = FALSE;
static WCHAR szChimeWav[MAX_PATH] = L"";
static int chimeWeekdays = 127;
static BOOL chimePaused = FALSE;
//int intVolChime = 100;
int intOffsetChimeSec = 0;
int chimeHourStart = 0;
int chimeHourEnd = 24;
BOOL b_EnableSecondaryChime = FALSE;
BOOL b_CuckooClock = FALSE;
int intOffsetSecondaryChimeSec = 1800;
static WCHAR szSecondaryChimeWav[MAX_PATH] = L"";

extern int numThermalZone;
extern int indexSelectedThermalZone;
extern int pdhTemperature;

BOOL b_WININICHANGED = FALSE;

extern BOOL b_ShowingTClockBarWin11;
BOOL b_ShowingTClockBarWin11_backup = FALSE;

BOOL bSuppressGetTaskbarColor_Win11Type2 = FALSE;

static int ClampInt(int value, int minv, int maxv)
{
	if (value < minv) return minv;
	if (value > maxv) return maxv;
	return value;
}

static COLORREF BlendColor(COLORREF c1, COLORREF c2, int ratioPercent)
{
	int r, g, b;
	int ratio = ClampInt(ratioPercent, 0, 100);

	r = (GetRValue(c1) * (100 - ratio) + GetRValue(c2) * ratio) / 100;
	g = (GetGValue(c1) * (100 - ratio) + GetGValue(c2) * ratio) / 100;
	b = (GetBValue(c1) * (100 - ratio) + GetBValue(c2) * ratio) / 100;

	return RGB(r, g, b);
}

static BOOL ReadPersonalizeDword(const char* valueName, DWORD* valueOut)
{
	HKEY hkey;
	DWORD regtype = 0;
	DWORD size = sizeof(DWORD);
	DWORD data = 0;

	if (!valueName || !valueOut) return FALSE;
	if (RegOpenKeyEx(HKEY_CURRENT_USER,
		"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
		0, KEY_QUERY_VALUE, &hkey) != ERROR_SUCCESS) {
		return FALSE;
	}
	if (RegQueryValueEx(hkey, valueName, 0, &regtype, (LPBYTE)&data, &size) == ERROR_SUCCESS
		&& regtype == REG_DWORD) {
		*valueOut = data;
		RegCloseKey(hkey);
		return TRUE;
	}
	RegCloseKey(hkey);
	return FALSE;
}

static BOOL IsLikelyValidThemeColor(COLORREF col)
{
	// 0x00000001 is a frequent sentinel here when GetThemeColor_BG_Win10 fails and returns S_FALSE.
	return (col != CLR_INVALID) && (col != 0x00000001);
}

static int ReadTaskbarEdgeFromRegistry(void)
{
	HKEY hkey;
	DWORD regType;
	DWORD size;
	DWORD value;
	LONG status;

	regType = 0;
	size = sizeof(value);
	value = 0;
	status = RegOpenKeyExW(HKEY_CURRENT_USER,
		L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced",
		0, KEY_QUERY_VALUE, &hkey);
	if (status != ERROR_SUCCESS) {
		return TC_TASKBAR_EDGE_UNKNOWN;
	}

	status = RegQueryValueExW(hkey, L"TaskbarLocation", NULL, &regType, (LPBYTE)&value, &size);
	RegCloseKey(hkey);
	if (status != ERROR_SUCCESS || regType != REG_DWORD || size != sizeof(value)) {
		return TC_TASKBAR_EDGE_UNKNOWN;
	}
	if (value > TC_TASKBAR_EDGE_BOTTOM) {
		return TC_TASKBAR_EDGE_UNKNOWN;
	}
	return (int)value;
}

#define CLKH_WIN11_MAIN          0x0001
#define CLKH_LAYOUT_DEGRADED     0x0002
#define CLKH_CLOCK_HWND_VALID    0x0004
#define CLKH_TASKBAR_HWND_VALID  0x0008
#define CLKH_TRAY_HWND_VALID     0x0010
#define CLKH_OUTER_CB_VALID      0x0020
#define CLKH_FRAME_VALID         0x0040
#define CLKH_VISIBLE_PROBE_READY 0x0080

static LRESULT clk_health_flags(void)
{
	LRESULT flags = 0;
	BOOL frameValid;
	BOOL visibleProbeReady;

	RefreshWin11TaskbarHandles();

	frameValid = (widthMainClockFrame > 0 && heightMainClockFrame > 0);
	visibleProbeReady = frameValid && IsWindow(hwndTaskBarMain);

	if (bWin11Main) flags |= CLKH_WIN11_MAIN;
	if (bWin11LayoutDegraded) flags |= CLKH_LAYOUT_DEGRADED;
	if (IsWindow(hwndClockMain)) flags |= CLKH_CLOCK_HWND_VALID;
	if (IsWindow(hwndTaskBarMain)) flags |= CLKH_TASKBAR_HWND_VALID;
	if (IsWindow(hwndTrayMain)) flags |= CLKH_TRAY_HWND_VALID;
	if (IsWindow(hwndWin11ContentBridge)) flags |= CLKH_OUTER_CB_VALID;
	if (frameValid) flags |= CLKH_FRAME_VALID;
	if (visibleProbeReady) flags |= CLKH_VISIBLE_PROBE_READY;

	if (b_DebugLog) {
		char strLog[128];
		wsprintf(strLog,
			"[ghostchk][dll] flags=0x%02X win11=%d degraded=%d frame=%dx%d",
			(unsigned int)flags,
			bWin11Main,
			bWin11LayoutDegraded,
			widthMainClockFrame,
			heightMainClockFrame);
		WriteDebugDLL_New(strLog);
	}

	return flags;
}

static LRESULT clk_request_relayout(void)
{
	if (!bWin11Main) return 0;

	RefreshWin11TaskbarHandles();
	if (!IsWindow(hwndClockMain)) return 0;

	if (b_DebugLog) {
		WriteDebugDLL_New("[ghostchk][dll] action=relayout");
	}

	SetMainClockOnTasktray_Win11();
	/* Native clock bounds of secondary taskbars arrive through the main clock window. */
	if (bWin11NativeClockMod && bEnableSubClks) SetAllSubClocks();
	PostMessage(hwndClockMain, CLOCKM_MOVEWIN11CONTENTBRIDGE, 1, 0);
	return 1;
}
static BOOL ab_uses_points(int profile)
{
 return g_abModes[profile] == AB_POINTS_SAVED || g_abModes[profile] == AB_DEFAULTS;
}

static void ab_load_runtime(void)
{
 int profile;
 for (profile = 0; profile < AB_PROFILE_COUNT; ++profile) g_abModes[profile] = ab_load(profile, &g_abPoints[profile]);
 ab_load_side(&g_abSideOffsets);
 if (g_abModes[AB_HORIZONTAL] < 0 && b_DebugLog)
  writeDebugLog_Win10("[AutoBack] Invalid or unsupported horizontal point profile; retained legacy/snapshot path", g_abModes[AB_HORIZONTAL]);
}

static BOOL ab_read_colors(void)
{
 DWORD autoBackSnapshotMain, autoBackSnapshotEdge;
 BOOL bAutoBackSnapshotExists;
 int profile = IsVertTaskbar(hwndTaskBarMain) ? AB_SIDE : AB_HORIZONTAL;
 BOOL points = profile == AB_SIDE || ab_uses_points(profile);
 const char* mainKey = points ? ab_profiles[profile].snapshots[0] : "AutoBackSnapshotColor";
 const char* edgeKey = points ? ab_profiles[profile].snapshots[1] : "AutoBackSnapshotColor2";
 autoBackSnapshotMain = GetMyRegLong("Color_Font", mainKey, 0xFFFFFFFF);
 autoBackSnapshotEdge = GetMyRegLong("Color_Font", edgeKey, 0xFFFFFFFF);
 if (profile == AB_HORIZONTAL && points && (autoBackSnapshotMain == 0xFFFFFFFF || autoBackSnapshotEdge == 0xFFFFFFFF)) {
  autoBackSnapshotMain = GetMyRegLong("Color_Font", "AutoBackSnapshotColor", 0xFFFFFFFF);
  autoBackSnapshotEdge = GetMyRegLong("Color_Font", "AutoBackSnapshotColor2", 0xFFFFFFFF);
 }
 bAutoBackSnapshotExists = autoBackSnapshotMain != 0xFFFFFFFF && autoBackSnapshotEdge != 0xFFFFFFFF;
 autoBackColorFirst = bAutoBackSnapshotExists ? (COLORREF)autoBackSnapshotMain : (points ? GetSysColor(COLOR_3DFACE) : colback);
 autoBackColorSecond = bAutoBackSnapshotExists ? (COLORREF)autoBackSnapshotEdge : (points ? GetSysColor(COLOR_3DFACE) : colback2);
 g_abColorProfile = profile;
 bAutoBackInitialized = FALSE;
 return bAutoBackSnapshotExists;
}

static BOOL ab_get_positions(const AB_OFFSETS* offsets, int positions[2])
{
 RECT task, clock;
 if (IsVertTaskbar(hwndTaskBarMain)) return FALSE;
 if (bWin11Main) GetTaskbarSize();
 if (!GetWindowRect(hwndTaskBarMain, &task) || !GetWindowRect(hwndClockMain, &clock)) return FALSE;
 return ab_place_offsets(&task, &clock, widthWin11Notify, posXShowDesktopArea,
  g_wuiCfg == TC_DISPLAY_BACKEND_WINUI, offsets, positions);
}

// Use the same normalized coordinates for markers, previews and runtime sampling.
static BOOL ab_get_automatic(const AB_OFFSETS* offsets, AB_POINTS* points)
{
 RECT task, clock;
 POINT positions[2];
 int x[2], i;
 BOOL side = IsVertTaskbar(hwndTaskBarMain);
 if (!GetWindowRect(hwndTaskBarMain, &task) || !GetWindowRect(hwndClockMain, &clock) ||
     task.right-task.left <= 1 || task.bottom-task.top <= 1) return FALSE;
 if (side) {
  MONITORINFO monitor = { sizeof(monitor) };
  if (!ab_place_side(&task, &clock, offsets, positions) ||
      !GetMonitorInfoW(MonitorFromWindow(hwndTaskBarMain, MONITOR_DEFAULTTONEAREST), &monitor)) return FALSE;
  positions[0].x = positions[1].x = ab_get_outer(&task, &monitor.rcMonitor);
 } else {
  if (!ab_get_positions(offsets, x)) return FALSE;
  for (i = 0; i < 2; ++i) {
   positions[i].x = x[i];
   positions[i].y = ReadTaskbarEdgeFromRegistry() == TC_TASKBAR_EDGE_TOP ?
    task.top+(task.bottom-task.top)/2 : task.bottom-1;
  }
 }
 points->count = 2; points->balance = offsets->balance;
 // First is clock-near (normally left/upper), second is desktop-near (right/lower).
 for (i = 0; i < 2; ++i) {
  POINT point = positions[1-i];
  points->position[i*2] = MulDiv(point.x-task.left, 10000, task.right-task.left-1);
  points->position[i*2+1] = MulDiv(point.y-task.top, 10000, task.bottom-task.top-1);
 }
 return TRUE;
}

static LRESULT ab_query_automatic(int component, LPARAM packed)
{
 AB_OFFSETS offsets = { (SHORT)LOWORD(packed), (SHORT)HIWORD(packed), 50 };
 AB_POINTS points;
 if (component < 0 || component >= 4 || offsets.clock < -200 || offsets.clock > 200 ||
     offsets.desktop < -200 || offsets.desktop > 200 || !ab_get_automatic(&offsets, &points)) return 0;
 return points.position[component] + 1;
}

static int ab_get_balance(int profile)
{
 if (ab_uses_points(profile)) return g_abPoints[profile].count == 1 ? 50 : g_abPoints[profile].balance;
 return profile == AB_SIDE ? g_abSideOffsets.balance : autoBackBlendRatio;
}

static LRESULT ab_query_legacy(int component)
{
 RECT task;
 POINT point;
 int positions[2];
 AB_OFFSETS offsets = { autoBackSampleClockOffset, autoBackSampleShowDesktopOffset, autoBackBlendRatio };
 if (component < 0 || component >= 4 || !ab_get_positions(&offsets, positions) ||
     !GetWindowRect(hwndTaskBarMain, &task) || task.right-task.left <= 1 || task.bottom-task.top <= 1) return 0;
 point.x = positions[component / 2];
 point.y = ReadTaskbarEdgeFromRegistry() == TC_TASKBAR_EDGE_TOP ? task.top+(task.bottom-task.top)/2 : task.bottom-1;
 if (ab_contains(hwndClockMain, point) || ab_contains(FindWindowW(L"TClockWinUIDllWindow", NULL), point)) return 0;
 return 1 + (component % 2 ? MulDiv(point.y-task.top, 10000, task.bottom-task.top-1) :
  MulDiv(point.x-task.left, 10000, task.right-task.left-1));
}

static void RefreshAutoBackColors(BOOL force, const char* reason)
{
	DWORD nowTick;
	DWORD intervalMs;
	DWORD transparency = 1;
	COLORREF themeColor;
	COLORREF sampleFirst;
	COLORREF sampleSecond;

	if (!bAutoBackMatchTaskbar || fillbackcolor) return;

	// Explorer restart/admin relaunch timing: refresh taskbar handles before sampling.
	RefreshWin11TaskbarHandles();
	if (!IsWindow(hwndTaskBarMain)) {
		bAutoBackInitialized = FALSE;
		if (b_DebugLog) writeDebugLog_Win10("[tclock.c][AutoBack] skip: taskbar handle not ready", 999);
		return;
	}
	if (bWin11Main && !IsWindow(hwndClockMain)) {
		bAutoBackInitialized = FALSE;
		if (b_DebugLog) writeDebugLog_Win10("[tclock.c][AutoBack] skip: posXMainClock not ready", posXMainClock);
		return;
	}

	nowTick = GetTickCount();
	intervalMs = (DWORD)ClampInt(autoBackRefreshSec, 1, 120) * 1000;
	if (!force && bAutoBackInitialized && (nowTick - tickAutoBackLastRefresh < intervalMs)) return;
	// Retry unavailable samples promptly without polling on every redraw.
	if (!force && !bAutoBackInitialized && nowTick - tickAutoBackLastAttempt < 250) return;
	tickAutoBackLastAttempt = nowTick;

	if (ReadPersonalizeDword("EnableTransparency", &transparency)) {
		bAutoBackTransparencyEnabled = (transparency != 0);
	}

	themeColor = (COLORREF)GetThemeColor_BG_Win10(hwndClockMain);
	if (!IsLikelyValidThemeColor(themeColor)) {
		themeColor = GetSysColor(COLOR_3DFACE);
	}

	sampleFirst = CLR_INVALID;
	sampleSecond = CLR_INVALID;

	if (!IsVertTaskbar(hwndTaskBarMain) && g_abModes[AB_HORIZONTAL] < 0 && !ab_has_legacy()) return;
 {
  int profile = IsVertTaskbar(hwndTaskBarMain) ? AB_SIDE : AB_HORIZONTAL;
  AB_POINTS automatic;
  const AB_POINTS* points = &g_abPoints[profile];
  COLORREF colors[2];
  if (g_abModes[profile] == AB_FUTURE || (profile == AB_SIDE && g_abModes[profile] < 0)) return;
  if (!ab_uses_points(profile)) {
   AB_OFFSETS offsets = { autoBackSampleClockOffset, autoBackSampleShowDesktopOffset, autoBackBlendRatio };
   if (profile == AB_SIDE) offsets = g_abSideOffsets;
   if (!ab_get_automatic(&offsets, &automatic)) { bAutoBackInitialized = FALSE; return; }
   points = &automatic;
  }
  if (ab_sample(hwndTaskBarMain, hwndClockMain, points, colors)) {
   sampleFirst = colors[0]; sampleSecond = colors[1];
  }
 }

	if ((sampleFirst == CLR_INVALID) || (sampleSecond == CLR_INVALID)) {
		bAutoBackInitialized = FALSE;
		if (b_DebugLog) writeDebugLog_Win10("[tclock.c][AutoBack] skip: sample color unavailable", 999);
		return;
	}

	autoBackColorFirst = sampleFirst;
	autoBackColorSecond = sampleSecond;

	if (bAutoBackTransparencyEnabled) {
		int pseudoRatio = ClampInt((autoBackAlpha * 100 + 127) / 255, 0, 100);
		if (pseudoRatio < 100) {
			// Pseudo-transparency: keep taskbar tone but blend toward theme base by AutoBackAlpha.
			autoBackColorFirst = BlendColor(themeColor, autoBackColorFirst, pseudoRatio);
			autoBackColorSecond = BlendColor(themeColor, autoBackColorSecond, pseudoRatio);
		}
	}
	else {
		// Transparency off: slightly flatten color to avoid noisy wallpaper bleed.
		autoBackColorFirst = BlendColor(autoBackColorFirst, themeColor, 20);
		autoBackColorSecond = BlendColor(autoBackColorSecond, themeColor, 20);
	}

	tickAutoBackLastRefresh = nowTick;
	bAutoBackInitialized = TRUE;

	if (b_DebugLog && reason) {
		writeDebugLog_Win10("[tclock.c][AutoBack] refreshed reason=", 999);
		writeDebugLog_Win10((LPSTR)reason, 999);
		writeDebugLog_Win10("[tclock.c][AutoBack] themeColor=", (int)themeColor);
		writeDebugLog_Win10("[tclock.c][AutoBack] sampleFirst=", (int)sampleFirst);
		writeDebugLog_Win10("[tclock.c][AutoBack] sampleSecond=", (int)sampleSecond);
		writeDebugLog_Win10("[tclock.c][AutoBack] finalMain=", (int)autoBackColorFirst);
		writeDebugLog_Win10("[tclock.c][AutoBack] finalEdge=", (int)autoBackColorSecond);
		writeDebugLog_Win10("[tclock.c][AutoBack] transparencyEnabled=", bAutoBackTransparencyEnabled);
	}
}

static BOOL SaveCurrentAutoBackSnapshotToIni(void)
{
	if (!bAutoBackMatchTaskbar || fillbackcolor ||
		g_abModes[IsVertTaskbar(hwndTaskBarMain) ? AB_SIDE : AB_HORIZONTAL] == AB_FUTURE) return FALSE;

	RefreshAutoBackColors(TRUE, "ManualSnapshotSave");
	if (!bAutoBackInitialized) return FALSE;

	if (IsVertTaskbar(hwndTaskBarMain) || ab_uses_points(AB_HORIZONTAL)) {
		int profile = IsVertTaskbar(hwndTaskBarMain) ? AB_SIDE : AB_HORIZONTAL;
		SetMyRegLong("Color_Font", ab_profiles[profile].snapshots[0], (DWORD)autoBackColorFirst);
		SetMyRegLong("Color_Font", ab_profiles[profile].snapshots[1], (DWORD)autoBackColorSecond);
		return TRUE;
	}
	SetMyRegLong("Color_Font", "BackColor", (DWORD)autoBackColorFirst);
	SetMyRegLong("Color_Font", "BackColor2", (DWORD)autoBackColorSecond);
	SetMyRegLong("Color_Font", "AutoBackSnapshotColor", (DWORD)autoBackColorFirst);
	SetMyRegLong("Color_Font", "AutoBackSnapshotColor2", (DWORD)autoBackColorSecond);
	/* Keep user checkbox state; snapshot should only store sampled colors. */
	SetMyRegLong("Color_Font", "GradDir", GRADIENT_FILL_RECT_H);
	SetMyRegLong("Color_Font", "AutoBackAlpha", (DWORD)ClampInt(autoBackAlpha, 0, 255));
	SetMyRegLong("Color_Font", "AutoBackBlendRatio", (DWORD)ClampInt(autoBackBlendRatio, 0, 100));
	SetMyRegLong("Color_Font", "AutoBackRefreshSec", (DWORD)ClampInt(autoBackRefreshSec, 1, 120));
	SetMyRegLong("Color_Font", "AutoBackSampleClockOffset", (DWORD)ClampInt(autoBackSampleClockOffset, -200, 200));
	SetMyRegLong("Color_Font", "AutoBackSampleShowDesktopOffset", (DWORD)ClampInt(autoBackSampleShowDesktopOffset, -200, 200));
	return TRUE;
}


void GetMainClock(void)
{
	BOOL bMissingWin11Handles = FALSE;

	bWin11Main = FALSE;
	bWin11LayoutDegraded = FALSE;

	//タスクバー周辺ハンドルを収集(Win10, 11共通)
	RefreshWin11TaskbarHandles();

	//TrayClockWClass(Win10までの時計)はWin11には存在しない。Win10まではこの時計を乗っ取って使う。
	hwndClockMain = FindWindowEx(hwndTrayMain, NULL, "TrayClockWClass", NULL);

	//Win11だと以下の条件が成立して関連のウィンドウのハンドルを取得する。
	if (!hwndClockMain) {
		bWin11Main = TRUE;

		//メイン時計は新しいウィンドウをタスクバー内(トレイ内ではない)に作る
		CreateWin11MainClock();

		//Explorer再起動直後はハンドルが遅れて生成されることがあるため、生成後に再探索する。
		RefreshWin11TaskbarHandles();

		bMissingWin11Handles = (!IsWindow(hwndTrayMain) || !IsWindow(hwndWin11ReBarWin) || !IsWindow(hwndWin11ContentBridge));
		if (bMissingWin11Handles) {
			WriteNormalLog_DLL("[Warning] Win11 taskbar handles are partially missing. Fallback layout mode will be used.");
		}
	}
}

/*------------------------------------------------
  initialize the clock
--------------------------------------------------*/
void InitClock()
{
	WIN32_FIND_DATAW fd;
	HANDLE hfind;
	char fname[MAX_PATH];
	BOOL b;



	if(hwndClockMain != NULL) return;
	g_clkEnding = FALSE;
	g_nativeClockEnabled = -1;
	g_nativeChangeTicks = 0;

	HookEnd();	//Ver 4.0.5.3試行。Initclock起動してからは不要なのでフック外す。不具合出るならこの行を削除する。

	GetModuleFileNameUTF8((HMODULE)hmod, fname, MAX_PATH);


	GetTaskbarSize();
	originalWidthTaskbar = widthTaskbar;
	originalHeightTaskbar = heightTaskbar;
	originalPosYTaskbar = posYTaskbar;



	del_title(fname);
	add_title(fname, "tclock-win11.ini");
	hfind = tc_find_first_file_utf8_compat(fname, &fd);
	if(hfind != INVALID_HANDLE_VALUE)
	{
		g_bIniSetting = TRUE;
		strcpy(g_inifile, fname);
		FindClose(hfind);
	}

	g_winver = CheckWinVersion_Win10();

	//if (Win11Type == 2)
	//{
	//	GetTaskbarColor_Win11Type2(FALSE);
	//}


	GetMainClock();	// get hwndClockMain; bWin11Main decided here
	if (hwndClockMain == NULL) return;

	hwndDesktop = GetDesktopWindow();
	HDC_Stored_Desktop = GetDC(hwndDesktop);
	ReleaseDC(hwndDesktop, HDC_Stored_Desktop);


	HDC_Stored_TaskbarMain = GetDC(hwndTaskBarMain);
	ReleaseDC(hwndTaskBarMain, HDC_Stored_TaskbarMain);

	if (hwndWin11ContentBridge) {
		HDC_Stored_ContentBridge_Win11 = GetDC(hwndWin11ContentBridge);
		ReleaseDC(hwndWin11ContentBridge, HDC_Stored_ContentBridge_Win11);
	}


	//SafeModeチェック
	ResolveRecoveryStartupState();
	min_ensure_defaults();
	min_read();

	//レジストリ読み込み
	if (b_MinimalMode) ReadDataMinimal();
	else ReadData();


	b_WININICHANGED = TRUE; //Win11Type2では通知アイコン更新のおまじない。



	if (b_DebugLog) {
		writeDebugLog_Win10("[tclock.c][InitClock] bWin11Main =", bWin11Main);
	}

//	CpuMoni_start(); // cpu.c
	if (!b_MinimalMode) {
		PerMoni_start(); // permon.c
		GPUMoni_start(); // gpumon.c
		TempMoni_start(); //tempmon.c
		Net_start();     // net.c
		DiskRate_start(); // diskrate.c
		CheckBatteryAvailability();
	}

	//PostMessage(hwndTClockExeMain, WM_USER, 0, (LPARAM)hwnd);
	PostMessage(hwndTClockExeMain, WM_USER, 0, (LPARAM)hwndClockMain);


	if (!b_MinimalMode) {
		InitAnalogClockData(hwndClockMain);
	}


	GetTimeZoneBias_Win10();


	//各種サイズの確保。CalcMainClockSizeはフォント決定後でないと正しい結果が得られないので、ReadDataより後で実行する。
	//また、サブクラス化するとメッセージに駆動されて動き始めるので、それより前に実行する。
	if (bWin11Main) {
		GetWin11ElementSize();
		GetWin11TrayWidth();	//これは初回起動時のみ！
		SetModifiedWidthWin11Tray();
		CalcMainClockSize();
		//if (Win11Type == 2) 
		//{
		//	SetMainClockOnTasktray_Win11();		//タスクバーの移動
		//	PostMessage(hwndClockMain, CLOCKM_MOVEWIN11CONTENTBRIDGE, 1, 0);	//ContentBridgeウィンドウのカットとTClockMain, TClockWin11Notifyの配置
		//	//COLORREF taskbarColor;
		//	//HDC tempDC = NULL;
		//	//tempDC = GetDC(hwndTaskBarMain);
		//	//taskbarColor = GetBkColor(tempDC);
		//	//ReleaseDC(hwndTaskBarMain, tempDC);
		//	//if (b_DebugLog)writeDebugLog_Win10("[tclock.c] Taskbar Backcolor = ", taskbarColor);
		//}
	}
	else {							//Win10
		GetPrevMainClockSize();
		CalcMainClockSize();
	}








	//サブクラス化
	oldWndProc = (WNDPROC)GetWindowLongPtr(hwndClockMain, GWLP_WNDPROC);
	hwndClockMainSubclass = hwndClockMain;
	SubclassWindow(hwndClockMain, WndProc);

	if (bWin11Main)		//現時点でWndProcは同じ, Removeも合わせること。
	{

		if (hwndWin11Notify) SubclassWindow(hwndWin11Notify, WndProcWin11Notify);

		//if (Win11Type == 2)
		//{
		//	oldProcTaskbarContentBridge_Win11 = (WNDPROC)GetWindowLongPtr(hwndWin11ContentBridge, GWLP_WNDPROC);
		//	SubclassWindow(hwndWin11ContentBridge, WndProcTaskbarContentBridge_Win11);
		//}
		//else
		{
			SetTraySubclassMain(hwndTrayMain, SubclassTrayProc_Win11, hwndClockMain);
		}
	}
	else 
	{
		SetTraySubclassMain(hwndTrayMain, SubclassTrayProc, hwndClockMain);
	}
	//ダブルクリック受け付けない
	SetClassLongPtr(hwndClockMain, GCL_STYLE,
	  GetClassLongPtr(hwndClockMain, GCL_STYLE) & ~CS_DBLCLKS);







	//サブディスプレイ上タスクバー時計のフック
	//メインタスクバー方向チェックとサブクロックのサブクラス化も行われる。
	if (bEnableSubClks) ActivateSubClocks();

	//上の処理に取り入れたので、問題なく動くことが確認できたら消す。
	//if (bWin11Main)
	//{
	//	SetWindowSubclass(hwndTrayMain, SubclassTrayProc_Win11,
	//		SUBCLASSTRAY_ID, (DWORD_PTR)hwndClockMain);


	//}
	//else {
	//	SetWindowSubclass(hwndTrayMain, SubclassTrayProc,
	//		SUBCLASSTRAY_ID, (DWORD_PTR)hwndClockMain);
	//}



	b = b_MinimalMode ? FALSE : GetMyRegLong("Mouse", "DropFiles", FALSE);
	DragAcceptFiles(hwndClockMain, b);

	// Win11 startup can miss the initial tray relayout path depending on message timing.
	// Force one explicit placement pass here, then a delayed bridge move.
	if (bWin11Main) {
		SetMainClockOnTasktray_Win11();
		PostMessage(hwndClockMain, CLOCKM_MOVEWIN11CONTENTBRIDGE, 1, 0);
	}




	//タスクバーの更新
	RedrawMainTaskbar();	//即時反映のために必要。必要があればWindowsのリサイズ処理を通してMainClockの再配置やサイズ更新、hdcClock再作成が実行される。

	// Initialize tooltip after taskbar redraw/setup is complete.
	if (!b_MinimalMode) {
		TooltipInit(hwndClockMain);
	}

	//ツールチップ作成
	b_Sleeping = FALSE;
	PostMessage(hwndClockMain, CLOCKM_SLEEP_AWAKE, 0, 0);

	if (bWin11Main || (!b_MinimalMode && bAutoBackMatchTaskbar && !fillbackcolor)) {
		StartupAutoAdjustPass();
		startupAutoAdjustRetryRemaining = 3;
		SetTimer(hwndClockMain, IDTIMERDLL_STARTUP_AUTOADJUST, 450, NULL);
	}

	if (b_DebugLog)writeDebugLog_Win10("[tclock.c] InitClock finished.", 999);

}

void RedrawTClock(void)
{
	if (b_DebugLog)writeDebugLog_Win10("[tclock.c] RedrawTClock called.", 999);
	HDC hdc;

	//if (Win11Type == 2) {
	//	GetTaskbarColor_Win11Type2(TRUE);
	//}

	hdc = GetDC(hwndClockMain);

	if (hdc) {
		DrawClock_New(hdc, b_WININICHANGED);		//b_WININICHANGED = TRUE のときはWin11Type2の場合に強制的に通知を更新する。
		ReleaseDC(hwndClockMain, hdc);
	}

	b_WININICHANGED = FALSE;
}

void RedrawMainTaskbar(void) 
{
	if (b_DebugLog)writeDebugLog_Win10("[tclock.c] RedrawMainTaskbar called.", 999);
	if (hwndTaskBarMain)
	{
		PostMessage(hwndTrayMain, WM_SIZE, SIZE_RESTORED, 0);
		PostMessage(hwndTaskBarMain, WM_SIZE, SIZE_RESTORED, 0);
		InvalidateRect(hwndTaskBarMain, NULL, TRUE);
	}
}


/*------------------------------------------------
  ending process
--------------------------------------------------*/
static void StartupAutoAdjustPass(void)
{
	if (!IsWindow(hwndClockMain)) return;

	if (bWin11Main) {
		SetMainClockOnTasktray_Win11();
		PostMessage(hwndClockMain, CLOCKM_MOVEWIN11CONTENTBRIDGE, 1, 0);
	}

	if (!b_MinimalMode && bAutoBackMatchTaskbar && !fillbackcolor && !bAutoBackInitialized) {
		bAutoBackInitialized = FALSE;
		RefreshAutoBackColors(TRUE, "StartupAutoAdjust");
	}

	RedrawMainTaskbar();
	RedrawTClock();
}

static BOOL wui_load_dll(void)
{
	WCHAR dllDir[MAX_PATH];
	WCHAR dllPath[MAX_PATH];
	WCHAR* slash;

	if (g_wuiDll && g_wuiCreateHost && g_wuiDestroyHost && g_wuiUpdateState && g_wuiRefreshHost && g_wuiSetTooltip && g_wuiIsTooltip) {
		return TRUE;
	}
	if (GetModuleFileNameW((HMODULE)hmod, dllDir, _countof(dllDir)) <= 0) {
		return FALSE;
	}
	slash = wcsrchr(dllDir, L'\\');
	if (!slash) slash = wcsrchr(dllDir, L'/');
	if (!slash) return FALSE;
	*slash = L'\0';
	if (swprintf_s(dllPath, _countof(dllPath), L"%s\\tcwui-win11.dll", dllDir) < 0) {
		return FALSE;
	}
	g_wuiDll = LoadLibraryW(dllPath);
	if (!g_wuiDll) return FALSE;

	g_wuiCreateHost = (BOOL(WINAPI*)(HWND))GetProcAddress(g_wuiDll, "WuiCreateHost");
	g_wuiDestroyHost = (void (WINAPI*)(void))GetProcAddress(g_wuiDll, "WuiDestroyHost");
	g_wuiUpdateState = (BOOL(WINAPI*)(const TC_DISPLAY_BACKEND_RENDER_STATE*))GetProcAddress(g_wuiDll, "WuiUpdateState");
	g_wuiApplyState = (BOOL(WINAPI*)(const TC_DISPLAY_BACKEND_RENDER_STATE*))GetProcAddress(g_wuiDll, "WuiApplyState");
	g_wuiRefreshHost = (BOOL(WINAPI*)(void))GetProcAddress(g_wuiDll, "WuiRefresh");
	g_wuiApplySecondary = (BOOL(WINAPI*)(HWND, const TC_DISPLAY_BACKEND_RENDER_STATE*, const RECT*))GetProcAddress(g_wuiDll, "WuiApplySecondary");
	g_wuiDestroySecondary = (void(WINAPI*)(HWND))GetProcAddress(g_wuiDll, "WuiDestroySecondary");
	g_wuiSetTooltip = (BOOL(WINAPI*)(const WCHAR*, BOOL, HFONT, COLORREF, UINT, UINT, UINT))GetProcAddress(g_wuiDll, "WuiSetTooltip");
	g_wuiRefreshTooltip = (BOOL(WINAPI*)(const WUI_TOOLTIP_STATE*))GetProcAddress(g_wuiDll, "WuiRefreshTooltip");
	g_wuiIsTooltip = (BOOL(WINAPI*)(HWND))GetProcAddress(g_wuiDll, "WuiIsTooltip");
	g_wuiFitTooltip = (BOOL(WINAPI*)(HWND))GetProcAddress(g_wuiDll, "WuiFitTooltip");
	if (!g_wuiCreateHost || !g_wuiDestroyHost || !g_wuiUpdateState || !g_wuiRefreshHost || !g_wuiSetTooltip || !g_wuiRefreshTooltip || !g_wuiIsTooltip || !g_wuiFitTooltip) {
		wui_unload_dll();
		return FALSE;
	}
	return TRUE;
}

static BOOL wui_fill_state(TC_DISPLAY_BACKEND_RENDER_STATE* state, SYSTEMTIME* pt, int beat100)
{
	WCHAR sW[4096];
	char s_info[4096];
	TC_FORMAT_SPANS formatSpans;
	LOGFONT lf;
	HDC hdcFace = NULL;
	HFONT hOldFace = NULL;
	BOOL releaseMeasureDC = FALSE;
	BOOL styleMatched = FALSE;
	RECT rcClient;
	int xcenter;
	int runIndex;
	LONG styledWidth = 0;
	LONG styledHeight = 0;

	if (!state) return FALSE;

	ZeroMemory(state, sizeof(*state));
	ZeroMemory(&lf, sizeof(lf));
	state->cb = sizeof(*state);
	state->textRenderer = g_wuiTextRenderer;
	state->textPos = nTextPos;
	state->vertPos = dvpos;
	state->lineHeight = dlineheight;
	state->shadowRange = nShadowRange;
	state->textColor = tc_txtclr(1);
	state->shadowColor = tc_txtclr(99);
	state->fontWeight = FW_NORMAL;
	state->fontCharSet = DEFAULT_CHARSET;
	state->clockShadow = (BYTE)(bClockShadow ? 1 : 0);
	state->clockBorder = (BYTE)(bClockBorder ? 1 : 0);
	if (hFon && GetObject(hFon, sizeof(lf), &lf) == sizeof(lf)) {
		state->fontHeight = lf.lfHeight;
		state->fontWeight = lf.lfWeight;
		state->fontItalic = (BYTE)lf.lfItalic;
		state->fontCharSet = (BYTE)lf.lfCharSet;
		hdcFace = GetDC(NULL);
		if (hdcFace) {
			hOldFace = (HFONT)SelectObject(hdcFace, hFon);
			GetTextFaceW(hdcFace, LF_FACESIZE, state->fontFace);
			if (hOldFace) SelectObject(hdcFace, hOldFace);
			ReleaseDC(NULL, hdcFace);
		}
	}
	if (!pt || !g_formatW) return FALSE;

	ZeroMemory(s_info, sizeof(s_info));
	ZeroMemory(&formatSpans, sizeof(formatSpans));
	g_wuiFrameValid = FALSE;
	g_wuiFrameRunsReady = FALSE;
	if (g_formatStyleRules.enabled || fbr_active()) fs_format_frame(sW, _countof(sW), s_info, pt, beat100, g_formatW, &formatSpans);
	else MakeFormatW(sW, _countof(sW), s_info, pt, beat100, g_formatW);
	lstrcpynW(state->text, sW, _countof(state->text));
	lstrcpynW(g_wuiFrameText, sW, _countof(g_wuiFrameText));
	CopyMemory(g_wuiFrameInfo, s_info, sizeof(g_wuiFrameInfo));
	g_wuiFrameSpans = formatSpans;
	g_wuiFrameValid = TRUE;
    if (ext_is_active() && GetClientRect(hwndClockMain, &rcClient)) {
        RECT slot;
        /* A detached image clock and the native clock mode lay out on the frame, not the window. */
        if(g_extDetachWanted || bWin11NativeClockMod)SetRect(&rcClient,0,0,widthMainClockFrame,heightMainClockFrame);
        ext_get_content(&rcClient, &slot);
        state->contentVersion = 1;
        state->contentRect = rcClient;
        // Existing analog retains its edge slot within the remaining image-clock content.
        if (nAnalogClockUseFlag == ANALOG_CLOCK_USE && nAnalogClockPos != ANALOG_CLOCK_POS_MIDDLE) {
            if (nAnalogClockPos == ANALOG_CLOCK_POS_LEFT) state->contentRect.left += sizeAClock.cx;
            else state->contentRect.right -= sizeAClock.cx;
        }
    }
	if (formatSpans.overflow || !GetClientRect(hwndClockMain, &rcClient)) return FALSE;
	/* The native clock mode window covers the shell button; the text lays out on the frame. */
	if (bWin11NativeClockMod) SetRect(&rcClient, 0, 0, widthMainClockFrame, heightMainClockFrame);
    if (state->contentVersion) rcClient = state->contentRect;
	if (!hdcClock) {
		hdcFace = GetDC(hwndClockMain);
		if (!hdcFace) return FALSE;
		releaseMeasureDC = TRUE;
	}
	else hdcFace = hdcClock;
	if (nTextPos == 1) xcenter = rcClient.left;
	else if (nTextPos == 2) xcenter = rcClient.right - nShadowRange;
	else xcenter = rcClient.left + (rcClient.right - rcClient.left) / 2;
	if (!FormatStyleBuildRuns(hdcFace, sW, s_info, &formatSpans, &styleMatched) ||
		(styleMatched && !FormatStyleLayoutRuns(hdcFace, sW, xcenter, rcClient.top,
			rcClient.right - rcClient.left, rcClient.bottom - rcClient.top, &styledWidth, &styledHeight))) {
		if (releaseMeasureDC) ReleaseDC(hwndClockMain, hdcFace);
		return FALSE;
	}
	if (styleMatched) {
		g_wuiFrameRunsReady = TRUE;
		FormatStyleUpdateWatermark(styledWidth, styledHeight);
	}
	if (releaseMeasureDC) ReleaseDC(hwndClockMain, hdcFace);
	if (!styleMatched) return TRUE;
	state->styleVersion = TC_WUI_STYLE_VERSION;
	state->baselineVersion = TC_WUI_BASELINE_VERSION;
	for (runIndex = 0; runIndex < g_formatStyleRunCount; runIndex++) {
		TC_DISPLAY_BACKEND_STYLE apiStyle;
		TC_DISPLAY_BACKEND_RUN* apiRun;
		const TC_FS_DRAW_RUN* run = &g_formatStyleRuns[runIndex];
		LOGFONTW runFont;
		DWORD styleIndex;
		if (state->runCount >= TC_WUI_MAX_RUNS) return FALSE;
		ZeroMemory(&apiStyle, sizeof(apiStyle));
		ZeroMemory(&runFont, sizeof(runFont));
		GetObjectW(run->font, sizeof(runFont), &runFont);
		apiStyle.textColor = run->style.foreColor;
		apiStyle.shadowColor = run->style.shadowColor;
		apiStyle.shadowRange = run->style.shadowRange;
		apiStyle.fontHeight = runFont.lfHeight;
		apiStyle.fontWeight = run->style.bold ? FW_BOLD : FW_NORMAL;
		apiStyle.fontItalic = run->style.italic;
		apiStyle.fontCharSet = runFont.lfCharSet;
		apiStyle.clockShadow = run->style.shadow;
		apiStyle.clockBorder = run->style.border;
		lstrcpynW(apiStyle.fontFace, run->style.fontFace, LF_FACESIZE);
		for (styleIndex = 0; styleIndex < state->styleCount; styleIndex++) {
			if (memcmp(&state->styles[styleIndex], &apiStyle, sizeof(apiStyle)) == 0) break;
		}
		if (styleIndex == state->styleCount) {
			if (state->styleCount >= TC_WUI_MAX_STYLES) return FALSE;
			state->styles[state->styleCount++] = apiStyle;
		}
		state->runBaselines[state->runCount] = run->y + run->metrics.tmAscent;
		apiRun = &state->runs[state->runCount++];
		apiRun->textStart = run->start;
		apiRun->textLength = run->length;
		apiRun->x = run->x;
		apiRun->y = run->y;
		apiRun->styleIndex = (WORD)styleIndex;
	}
	return TRUE;
}

static void wui_unload_dll(void)
{
	g_wuiCreateHost = NULL;
	g_wuiDestroyHost = NULL;
	g_wuiUpdateState = NULL;
	g_wuiApplyState = NULL;
	g_wuiRefreshHost = NULL;
	g_wuiApplySecondary = NULL;
	g_wuiDestroySecondary = NULL;
	ZeroMemory(g_wuiSubReady, sizeof(g_wuiSubReady));
	g_wuiSetTooltip = NULL;
	g_wuiRefreshTooltip = NULL;
	g_wuiIsTooltip = NULL;
	g_wuiFitTooltip = NULL;
	if (g_wuiDll) {
		FreeLibrary(g_wuiDll);
		g_wuiDll = NULL;
	}
}

static BOOL wui_tip_route(void)
{
	return bWin11Main && g_wuiDllLive;
}

BOOL WuiShowTip(const WCHAR* text, BOOL visible, HFONT font, COLORREF backColor,
	UINT initialDelay, UINT reshowDelay, UINT autoPopDelay)
{
	if (!wui_tip_route() || !g_wuiSetTooltip) return FALSE;
	return g_wuiSetTooltip(text, visible, font, backColor, initialDelay, reshowDelay, autoPopDelay);
}

BOOL WuiRefreshTip(const WUI_TOOLTIP_STATE* state)
{
	if (!wui_tip_route() || !g_wuiRefreshTooltip) return FALSE;
	return g_wuiRefreshTooltip(state);
}

BOOL WuiIsTip(HWND hwnd)
{
	if (!g_wuiIsTooltip) return FALSE;
	return g_wuiIsTooltip(hwnd);
}

static BOOL wui_fit_tooltip(HWND hwnd)
{
	if (!g_wuiFitTooltip) return FALSE;
	return g_wuiFitTooltip(hwnd);
}


static void wui_repaint(void)
{
	if (!IsWindow(hwndClockMain)) return;
	InvalidateRect(hwndClockMain, NULL, TRUE);
}

static BOOL wui_draw_probe(HDC hdc)
{
	RECT rcProbe;
	int widthProbe;
	int heightProbe;
	int copyWidth;
	int copyHeight;

	if (!hdc) return FALSE;
	if (!g_wuiViewOn) return FALSE;
	if (!g_wuiPulseOn) return FALSE;
	if (!g_wuiLocalResOn) return FALSE;
	if (!g_wuiResDC) return FALSE;
	if (GetClipBox(hdc, &rcProbe) == ERROR) return FALSE;
	widthProbe = rcProbe.right - rcProbe.left;
	heightProbe = rcProbe.bottom - rcProbe.top;
	if (widthProbe <= 0 || heightProbe <= 0) return FALSE;
	copyWidth = (widthProbe < 2) ? widthProbe : 2;
	copyHeight = (heightProbe < 2) ? heightProbe : 2;

	return BitBlt(hdc,
		rcProbe.right - copyWidth,
		rcProbe.bottom - copyHeight,
		copyWidth,
		copyHeight,
		g_wuiResDC,
		g_wuiLocalSize.cx - copyWidth,
		g_wuiLocalSize.cy - copyHeight,
		SRCCOPY);
}

static COLORREF tc_clr(COLORREF col)
{
	if (col & 0x80000000) {
		return GetSysColor(col & 0x00ffffff);
	}
	return col;
}

static COLORREF tc_txtclr(int infoval)
{
	return tc_clr(TextColorFromInfoVal(infoval));
}

void wui_close_secondary(int index)
{
 if (index < 0 || index >= MAX_SUBSCREEN) return;
 g_wuiSubReady[index] = FALSE;
 if (g_wuiDestroySecondary && hwndClockSubClk[index]) g_wuiDestroySecondary(hwndClockSubClk[index]);
}

static void wui_push_secondary(const TC_DISPLAY_BACKEND_RENDER_STATE* state)
{
 TC_DISPLAY_BACKEND_RENDER_STATE secondary = *state;
 secondary.layerPixels = (const BYTE*)m_color_start;
 secondary.layerWidth = bmi_MainClock.bmiHeader.biWidth;
 secondary.layerHeight = bmi_MainClock.bmiHeader.biHeight;
 GdiFlush();
 for (int i = 0; i < MAX_SUBSCREEN; ++i) {
  RECT source;
  if (!bWin11Sub || !g_wuiDllLive || g_wuiStyleFallback || !g_wuiApplySecondary ||
      !bEnableSpecificSubClk[i] || bSuppressUpdateSubClk[i] || !IsWindow(hwndClockSubClk[i])) {
   wui_close_secondary(i);continue;
  }
  ext_get_source(hwndClockSubClk[i], &source);
  g_wuiSubReady[i] = g_wuiApplySecondary(hwndClockSubClk[i], &secondary, &source);
  if (!g_wuiSubReady[i]) wui_close_secondary(i);
 }
}

static void wui_push_frame(TC_DISPLAY_BACKEND_RENDER_STATE* state)
{
	wui_push_secondary(state);
	/* A render-provider frame lives in the GDI layer, so WinUI composes that layer too. */
	/* The native clock mode composes the whole frame, so it always takes the layer. */
	if (g_wuiDllLive && !g_wuiStyleFallback && (IsVertTaskbar(hwndTaskBarMain) || ext_is_active() || rrt_showing() ||
		bWin11NativeClockMod) && m_color_start) {
		GdiFlush();
		state->layerPixels = (const BYTE*)m_color_start;
		state->layerWidth = bmi_MainClock.bmiHeader.biWidth;
		state->layerHeight = bmi_MainClock.bmiHeader.biHeight;
        RECT source;ext_get_source(hwndClockMain,&source);
        if(source.left || source.top || source.right!=widthMainClockFrame || source.bottom!=heightMainClockFrame){
            const BYTE* pixels=ext_pack_frame(&source);
            if(pixels){state->layerPixels=pixels;state->layerWidth=source.right-source.left;
                state->layerHeight=(bmi_MainClock.bmiHeader.biHeight>0?1:-1)*(source.bottom-source.top);}
            /* The text was laid out on the whole frame: a slot at the left or top would push it out of the crop. */
            if(pixels && (source.left || source.top)){
                if(state->contentVersion==1)OffsetRect(&state->contentRect,-source.left,-source.top);
                for(DWORD i=0;i<state->runCount && i<TC_WUI_MAX_RUNS;++i){
                    state->runs[i].x-=source.left;state->runs[i].y-=source.top;state->runBaselines[i]-=source.top;
                }
            }
        }
	}
	if (g_wuiUpdateState && g_wuiDll) {
		if (g_wuiApplyState && g_wuiDllLive) {
			g_wuiApplyState(state);
		} else {
			g_wuiUpdateState(state);
			if (g_wuiDllLive && g_wuiRefreshHost) g_wuiRefreshHost();
		}
	}
}

static BOOL wui_sync_localview(void)
{
	RECT rcTarget;
	int widthTarget;
	int heightTarget;

	if (!IsWindow(hwndClockMain)) {
		g_wuiLocalViewOn = FALSE;
		g_wuiLocalSize.cx = 0;
		g_wuiLocalSize.cy = 0;
		return FALSE;
	}
	if (!GetClientRect(hwndClockMain, &rcTarget)) {
		g_wuiLocalViewOn = FALSE;
		g_wuiLocalSize.cx = 0;
		g_wuiLocalSize.cy = 0;
		return FALSE;
	}
	widthTarget = rcTarget.right - rcTarget.left;
	heightTarget = rcTarget.bottom - rcTarget.top;
	g_wuiLocalViewOn = (widthTarget > 0) && (heightTarget > 0);
	if (!g_wuiLocalViewOn) {
		g_wuiLocalSize.cx = 0;
		g_wuiLocalSize.cy = 0;
		return FALSE;
	}
	if ((g_wuiLocalSize.cx != widthTarget) || (g_wuiLocalSize.cy != heightTarget)) {
		g_wuiLocalSize.cx = widthTarget;
		g_wuiLocalSize.cy = heightTarget;
		++g_wuiLocalGen;
	}
	return g_wuiLocalViewOn;
}

static void wui_drop_localres(void)
{
	if (g_wuiResDC && g_wuiResBmpOld) {
		SelectObject(g_wuiResDC, g_wuiResBmpOld);
		g_wuiResBmpOld = NULL;
	}
	if (g_wuiResBmp) {
		DeleteObject(g_wuiResBmp);
		g_wuiResBmp = NULL;
	}
	if (g_wuiResDC) {
		DeleteDC(g_wuiResDC);
		g_wuiResDC = NULL;
	}
	g_wuiLocalResOn = FALSE;
	g_wuiResGen = 0;
}

static BOOL wui_make_localres(void)
{
	BITMAPINFO bmiPlaceholder;
	void* bitsPlaceholder;

	if (!g_wuiLocalViewOn) {
		wui_drop_localres();
		return FALSE;
	}
	if (g_wuiLocalResOn &&
		g_wuiResGen == g_wuiLocalGen) {
		return TRUE;
	}

	wui_drop_localres();

	g_wuiResDC = CreateCompatibleDC(NULL);
	if (!g_wuiResDC) return FALSE;

	ZeroMemory(&bmiPlaceholder, sizeof(bmiPlaceholder));
	bmiPlaceholder.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bmiPlaceholder.bmiHeader.biWidth = g_wuiLocalSize.cx;
	bmiPlaceholder.bmiHeader.biHeight = -g_wuiLocalSize.cy;
	bmiPlaceholder.bmiHeader.biPlanes = 1;
	bmiPlaceholder.bmiHeader.biBitCount = 32;
	bmiPlaceholder.bmiHeader.biCompression = BI_RGB;
	bitsPlaceholder = NULL;

	g_wuiResBmp = CreateDIBSection(g_wuiResDC,
		&bmiPlaceholder, DIB_RGB_COLORS, &bitsPlaceholder, NULL, 0);
	if (!g_wuiResBmp) {
		wui_drop_localres();
		return FALSE;
	}

	g_wuiResBmpOld = SelectObject(g_wuiResDC,
		g_wuiResBmp);
	if (!g_wuiResBmpOld) {
		wui_drop_localres();
		return FALSE;
	}

	g_wuiLocalResOn = TRUE;
	g_wuiResGen = g_wuiLocalGen;
	return TRUE;
}

static BOOL wui_run_pass(void)
{
	int xRight;
	int yBottom;

	if (!g_wuiLocalViewOn || !g_wuiLocalResOn) return FALSE;
	if (!g_wuiResDC) return FALSE;
	if (g_wuiLocalSize.cx <= 0 || g_wuiLocalSize.cy <= 0) return FALSE;

	if (!PatBlt(g_wuiResDC,
		0, 0,
		g_wuiLocalSize.cx,
		g_wuiLocalSize.cy,
		BLACKNESS)) return FALSE;

	if (g_wuiViewOn && g_wuiPulseOn) {
		xRight = g_wuiLocalSize.cx - 1;
		yBottom = g_wuiLocalSize.cy - 1;
		SetPixelV(g_wuiResDC, xRight, yBottom, RGB(0, 255, 255));
		if (xRight > 0) {
			SetPixelV(g_wuiResDC, xRight - 1, yBottom, RGB(0, 255, 255));
		}
		if (yBottom > 0) {
			SetPixelV(g_wuiResDC, xRight, yBottom - 1, RGB(0, 255, 255));
		}
		if (xRight > 0 && yBottom > 0) {
			SetPixelV(g_wuiResDC, xRight - 1, yBottom - 1, RGB(0, 255, 255));
		}
	}
	return TRUE;
}

/* Display backend settings are read on settings loads (g_wuiIniValid cleared there), not per draw. */
static BOOL g_wuiIniValid;
static BOOL g_wuiIniForceGdi;
static BOOL g_wuiSideBottom;
static DWORD g_wuiIniRenderer;
static BOOL g_wuiIniRendererSet;

static void wui_refresh(BOOL drawing)
{
	int backend;

	if (!g_wuiIniValid) {
		g_wuiSideBottom = GetMyRegLong("Win11", "SideClockBottom", 0) == 1;
		g_nativeModWanted = bWin11Main && GetMyRegLong("Win11", "NativeClockMod", 0) == 1;
		if (g_nativeClockEnabled < 0) g_nativeClockEnabled = w11_is_clock_enabled() ? 1 : 0;
		/* Without the shell clock TClock keeps its own clock area. */
		bWin11NativeClockMod = g_nativeModWanted && g_nativeClockEnabled && !w11_is_clock_hidden();
		/* WinUI is the display backend; GDI only when ForceGdiDisplay=1 is added to the INI by hand. */
		g_wuiIniForceGdi = GetMyRegLong("Win11", "ForceGdiDisplay", 0) == 1;
		/* The former settings-page choice is no longer read; its stale value is removed once. */
		if (GetMyRegLong("Win11", "ExperimentalDisplayBackend", -1) != -1)
			DelMyReg_DLL("Win11", "ExperimentalDisplayBackend");
		g_wuiIniRenderer = (DWORD)GetMyRegLong("Win11", "ExperimentalTextRenderer", -1);
		g_wuiIniRendererSet = g_wuiIniRenderer != (DWORD)-1;
		g_wuiIniValid = TRUE;
	}
	if (IsWindow(hwndClockMain)) {
		if (g_wuiSideBottom) SetPropW(hwndClockMain, WUI_TASKBAR_BOTTOM_PROPERTY, (HANDLE)(INT_PTR)1);
		else RemovePropW(hwndClockMain, WUI_TASKBAR_BOTTOM_PROPERTY);
		if (bWin11NativeClockMod) SetPropW(hwndClockMain, WUI_TASKBAR_NATIVE_PROPERTY, (HANDLE)(INT_PTR)1);
		else RemovePropW(hwndClockMain, WUI_TASKBAR_NATIVE_PROPERTY);
	}
	backend = bWin11Main && !g_wuiIniForceGdi ? TC_DISPLAY_BACKEND_WINUI : TC_DISPLAY_BACKEND_GDI;
	/* The native clock session and its input surface live in the WinUI module. */
	if (IsVertTaskbar(hwndTaskBarMain) || bWin11NativeClockMod) backend = TC_DISPLAY_BACKEND_WINUI;
	g_wuiCfg = backend;
	g_wuiTextRenderer = g_wuiIniRendererSet ? g_wuiIniRenderer : (backend == TC_DISPLAY_BACKEND_WINUI ? 1u : 0u);
	if (g_wuiTextRenderer > 2) g_wuiTextRenderer = 0;

	if (g_wuiCfg == TC_DISPLAY_BACKEND_GDI) {
		g_wuiDllLive = FALSE;
		wui_stop_host();
		wui_unload_dll();
	}
	else if (bWin11Main) {
		g_wuiDllLive = FALSE;
		if (wui_load_dll() && g_wuiCreateHost && g_wuiDll && IsWindow(hwndClockMain) &&
			g_wuiCreateHost(hwndClockMain)) {
			g_wuiDllLive = TRUE;
			g_wuiHostOn = TRUE;
			g_wuiHostReady = TRUE;
			g_wuiHostLinked = TRUE;
			g_wuiDrawTried = TRUE;
			g_wuiDrawReady = TRUE;
			g_wuiOwnIntent = TRUE;
			g_wuiOwnTried = TRUE;
			g_wuiTakeTried = TRUE;
			g_wuiTakeFail = FALSE;
			g_wuiCanOwn = TRUE;
			g_wuiPulseReq = TRUE;
			g_wuiPulseOn = TRUE;
			wui_sync_localview();
			wui_make_localres();
			g_wuiDrawOn = TRUE;
			g_wuiViewOn = TRUE;
			g_wuiMode = TC_DISPLAY_BACKEND_WINUI;
			g_wuiViewMode = TC_DISPLAY_BACKEND_WINUI;
			g_wuiFallback = FALSE;
			/* Applying the next frame also places and presents the modern host. */
			if (g_wuiRefreshHost && (!drawing || !g_wuiApplyState)) g_wuiRefreshHost();
		}
		else {
			g_wuiDllLive = FALSE;
			g_wuiHostOn = FALSE;
			g_wuiHostReady = FALSE;
			g_wuiHostLinked = FALSE;
			g_wuiDrawTried = FALSE;
			g_wuiDrawReady = FALSE;
			g_wuiOwnIntent = FALSE;
			g_wuiOwnTried = FALSE;
			g_wuiTakeTried = FALSE;
			g_wuiTakeFail = TRUE;
			g_wuiCanOwn = FALSE;
			g_wuiPulseReq = FALSE;
			g_wuiPulseOn = FALSE;
			g_wuiDrawOn = FALSE;
			g_wuiViewOn = FALSE;
			g_wuiMode = TC_DISPLAY_BACKEND_GDI;
			g_wuiViewMode = TC_DISPLAY_BACKEND_GDI;
			g_wuiFallback = TRUE;
		}
	}
	else {
		g_wuiDllLive = FALSE;
		wui_stop_host();
	}

	g_wuiMode = g_wuiDrawOn ? TC_DISPLAY_BACKEND_WINUI : TC_DISPLAY_BACKEND_GDI;
	g_wuiViewMode = g_wuiViewOn ? TC_DISPLAY_BACKEND_WINUI : TC_DISPLAY_BACKEND_GDI;
	g_wuiFallback = (g_wuiCfg != g_wuiViewMode);

	if (b_DebugLog && g_wuiCfg == TC_DISPLAY_BACKEND_WINUI) {
		if (g_wuiDrawOn && g_wuiViewMode == TC_DISPLAY_BACKEND_WINUI) {
			writeDebugLog_Win10("[tclock.c][DisplayBackend] WinUI placeholder renderer is active and visible presentation ownership is on the experimental backend, with guarded GDI fallback still in place.", 999);
		}
		else if (g_wuiPulseOn) {
			writeDebugLog_Win10("[tclock.c][DisplayBackend] WinUI host has acknowledged presentation participation while visible output still remains on the guarded GDI fallback path.", 999);
		}
		else if (g_wuiCanOwn) {
			writeDebugLog_Win10("[tclock.c][DisplayBackend] WinUI presentation ownership is transferable in state, but visible presentation ownership still remains on GDI.", 999);
		}
		else if (g_wuiDrawOn) {
			writeDebugLog_Win10("[tclock.c][DisplayBackend] WinUI placeholder renderer is active, but visible presentation ownership still remains on GDI.", 999);
		}
		else if (g_wuiOwnIntent) {
			writeDebugLog_Win10("[tclock.c][DisplayBackend] WinUI presentation ownership intent exists, but visible presentation ownership still remains on GDI.", 999);
		}
		else if (g_wuiDrawReady && g_wuiLocalViewOn && g_wuiLocalResOn) {
			writeDebugLog_Win10("[tclock.c][DisplayBackend] WinUI renderer-ready is acknowledged and the local non-visual draw resource exists, but draw routing remains on GDI.", 999);
		}
		else if (g_wuiDrawReady && g_wuiLocalViewOn) {
			writeDebugLog_Win10("[tclock.c][DisplayBackend] WinUI renderer-ready is acknowledged and the local non-GDI draw-target placeholder exists, but draw routing remains on GDI.", 999);
		}
		else if (g_wuiDrawReady) {
			writeDebugLog_Win10("[tclock.c][DisplayBackend] WinUI renderer-ready was acknowledged, but draw routing remains on GDI.", 999);
		}
		else if (g_wuiDrawTried) {
			writeDebugLog_Win10("[tclock.c][DisplayBackend] WinUI renderer activation was attempted, but draw routing remains on GDI.", 999);
		}
		else if (g_wuiHostLinked) {
			writeDebugLog_Win10("[tclock.c][DisplayBackend] WinUI host is attached, but renderer activation is still gated and draw routing remains on GDI.", 999);
		}
		else if (g_wuiHostReady) {
			writeDebugLog_Win10("[tclock.c][DisplayBackend] WinUI host is ready, but paint ownership is still on GDI.", 999);
		}
		else if (g_wuiHostOn) {
			writeDebugLog_Win10("[tclock.c][DisplayBackend] WinUI host launched without ready/attach. Using GDI.", 999);
		}
		else {
			writeDebugLog_Win10("[tclock.c][DisplayBackend] Experimental WinUI backend is not available. Using GDI.", 999);
		}
	}
}

static void wui_reset_host(void)
{
	wui_drop_localres();

	g_wuiHostOn = FALSE;
	g_wuiHostReady = FALSE;
	g_wuiHostLinked = FALSE;
	g_wuiDrawTried = FALSE;
	g_wuiDrawReady = FALSE;
	g_wuiOwnIntent = FALSE;
	g_wuiOwnTried = FALSE;
	g_wuiTakeTried = FALSE;
	g_wuiTakeFail = FALSE;
	g_wuiCanOwn = FALSE;
	g_wuiPulseReq = FALSE;
	g_wuiPulseOn = FALSE;
	g_wuiLocalViewOn = FALSE;
	g_wuiLocalResOn = FALSE;
	g_wuiLocalSize.cx = 0;
	g_wuiLocalSize.cy = 0;
	g_wuiLocalGen = 0;
	g_wuiResGen = 0;
	g_wuiProbeTick = 0;
	g_wuiDrawOn = FALSE;
	g_wuiViewMode = TC_DISPLAY_BACKEND_GDI;
	g_wuiViewOn = FALSE;
	g_wuiMode = TC_DISPLAY_BACKEND_GDI;
}

static void wui_stop_host(void)
{
	g_wuiDllLive = FALSE;
	if (b_DebugLog && g_wuiDll) {
		writeDebugLog_Win10("[tclock.c][DisplayBackend] Releasing WinUI host state before taskbar window teardown.", 999);
	}

	if (g_wuiDestroyHost) g_wuiDestroyHost();
	wui_reset_host();
	wui_unload_dll();
}

static void wui_draw_gdi(HDC hdc, SYSTEMTIME* pt, int beat100)
{
	DrawClockSub(hdc, pt, beat100);
}

static void wui_draw_body(HDC hdc, SYSTEMTIME* pt, int beat100)
{
	TC_DISPLAY_BACKEND_RENDER_STATE state;
	BOOL filled;

	if (g_wuiLocalViewOn && g_wuiLocalResOn &&
		wui_run_pass()) {
		++g_wuiProbeTick;
	}
	filled = wui_fill_state(&state, (g_wuiCfg == TC_DISPLAY_BACKEND_WINUI) ? pt : NULL, beat100);
	g_wuiStyleFallback = (g_formatStyleRules.enabled || fbr_active()) && !filled;
	if (g_wuiStyleFallback) {
		ZeroMemory(&state, sizeof(state));
		state.cb = sizeof(state);
	}
	g_wuiFrameActive = TRUE;
	if (g_wuiStyleFallback) {
		DrawClockSub(hdc, pt, beat100);
		wui_push_frame(&state);
		g_wuiFrameActive = FALSE;
		g_wuiFrameRunsReady = FALSE;
		return;
	}
	g_wuiBgOnly = TRUE;
	g_wuiSubOnly = FALSE;
	DrawClockSub(hdc, pt, beat100);
	/* The provider image replaces the text WinUI would draw over the layer. */
	if (rrt_showing()) {
		state.text[0] = L'\0';
		state.runCount = 0;
	}
	wui_push_frame(&state);
	g_wuiBgOnly = FALSE;
	g_wuiSubOnly = TRUE;
	DrawClockSub(hdc, pt, beat100);
	g_wuiSubOnly = FALSE;
	g_wuiFrameActive = FALSE;
	g_wuiFrameRunsReady = FALSE;
}

static void wui_draw_main(HDC hdc, SYSTEMTIME* pt, int beat100)
{
	/* The native clock mode keeps the clock window's empty region. */
	if (bWin11Main && !bWin11NativeClockMod) tbe_update_region(hwndClockMain, hwndTaskBarMain, &g_tbeRegion);
	if (g_wuiCfg == TC_DISPLAY_BACKEND_WINUI || g_wuiMode == TC_DISPLAY_BACKEND_WINUI)
		wui_draw_body(hdc, pt, beat100);
	else
		wui_draw_gdi(hdc, pt, beat100);
}

static void RefreshClockWorkFont(void)
{
	LOGFONT lf;

	if (hFonWork) {
		DeleteObject(hFonWork);
		hFonWork = NULL;
	}

	if (!hFon) return;
	if (GetObject(hFon, sizeof(lf), &lf) != sizeof(lf)) return;

	// Work DC uses channel-tag rendering; avoid subpixel color fringing leakage.
	lf.lfQuality = ANTIALIASED_QUALITY;
	hFonWork = CreateFontIndirect(&lf);
}
void DeleteClockRes(void)
{
	TooltipDeleteRes();
	FormatStyleClearFonts();
	if (hFon) DeleteObject(hFon); hFon = NULL;
	if (hFonWork) DeleteObject(hFonWork); hFonWork = NULL;
	if (hFontNotify) DeleteObject(hFontNotify); hFontNotify = NULL;
	if (hdcClock) DeleteDC(hdcClock); hdcClock = NULL;
	if (hbmpClock) DeleteObject(hbmpClock); hbmpClock = NULL;
	if (hbmpClockOld) DeleteObject(hbmpClockOld); hbmpClockOld = NULL;
	if (hbm_DIBSection) DeleteObject(hbm_DIBSection); hbm_DIBSection = NULL;
	if (hdcClock_work) DeleteDC(hdcClock_work); hdcClock_work = NULL;
	if (hbm_DIBSection_work) DeleteObject(hbm_DIBSection_work); hbm_DIBSection_work = NULL;


	if (hpenHour) {
		DeleteObject(hpenHour); hpenHour = NULL;
	}
	if (hpenMin) {
		DeleteObject(hpenMin); hpenMin = NULL;
	}
	if (hdcAnalogClock) {
		DeleteDC(hdcAnalogClock);
		hdcAnalogClock = NULL;
	}
	if (hbmpAnalogClock) {
		DeleteObject(hbmpAnalogClock);
		hbmpAnalogClock = NULL;
	}
	if (hdcAnalogClockMask) {
		DeleteDC(hdcAnalogClockMask);
		hdcAnalogClockMask = NULL;
	}
	if (hbmpAnalogClockMask) {
		DeleteObject(hbmpAnalogClockMask);
		hbmpAnalogClockMask = NULL;
		lpbyAnalogClockMask = NULL;
	}

	if (hdcClock) {
		DeleteDC(hdcClock);
		DeleteObject(hbm_DIBSection);
	}

	if (hdcClock_work) {
		DeleteDC(hdcClock_work);
		DeleteObject(hbm_DIBSection_work);
	}

	if (hdcWin11Notify) {
		DeleteDC(hdcWin11Notify);
		DeleteObject(hbm_DIBSection_Win11Notify);
	}

	if (hdcYesWin11Notify) {
		DeleteDC(hdcYesWin11Notify);
		DeleteObject(hbm_DIBSection_YesWin11Notify);
	}

	if (hdcNoWin11Notify) {
		DeleteDC(hdcNoWin11Notify);
		DeleteObject(hbm_DIBSection_NoWin11Notify);
	}

	if (hdcFocusWin11Notify) {
		DeleteDC(hdcFocusWin11Notify);
		DeleteObject(hbm_DIBSection_FocusWin11Notify);
	}

	if (hbmpIconYesWin11Notify)
	{
		DeleteObject(hbmpIconYesWin11Notify);
	}

	if (hbmpIconNoWin11Notify)
	{
		DeleteObject(hbmpIconNoWin11Notify);
	}

	if (hbmpIconFocusWin11Notify)
	{
		DeleteObject(hbmpIconFocusWin11Notify);
	}


	

	if (!hBrushWin11Notify)DeleteObject(hBrushWin11Notify);
	if (!hPenWin11Notify)DeleteObject(hPenWin11Notify);

}

void EndClock(void)
{
	if (g_clkEnding) return;
	g_clkEnding = TRUE;
	ccr_reset();
	rrt_reset();
	fbr_reset();
	fcl_reset();

	if (b_DebugLog)writeDebugLog_Win10("[tclock.c] EndClock called.", 999);

	ext_stop_timer();
    ext_stop_surfaces();
	wui_stop_host();
	tbe_release_frame(&g_tbeFrame);
	tbe_reset_color();
	sub_refresh_edges();
	w11_close_desktop();
	acs_destroy(g_extContext);
	flp_destroy(g_flipContext);
    led_destroy(g_ledContext); g_ledContext = NULL;
	g_flipContext = NULL;
	g_extContext = NULL;
	ZeroMemory(&g_extOptions, sizeof(g_extOptions));

	if (!b_CompactMode) {
		newCodes_close_Win10();	//	-> Limited !b_CompactoMode to cope with Win10 April2018 Update
	}

	DragAcceptFiles(hwndClockMain, FALSE);


	//サブ画面の時計のサブクラス化を解除してタスクバーサイズを戻す。
	DisableAllSubClocks();


	TooltipEnd(hwndClockMain);


	DeleteClockRes();
	EndNewAPI(hwndClockMain);
	EndSysres();
	FreeBatteryLife();
	FreeCpuClock();
//	CpuMoni_end(); // cpu.c
	PerMoni_end(); // permon.c
	GPUMoni_end(); // gpumon.c
	TempMoni_end();
	Net_end();     // net.c
	DiskRate_end(); // diskrate.c

	if(hwndClockMain && IsWindow(hwndClockMain))
	{
		if(bTimer) KillTimer(hwndClockMain, IDTIMERDLL_DLLMAIN); bTimer = FALSE;
		if(bTimerSysInfo) KillTimer(hwndClockMain, IDTIMERDLL_SYSINFO);
		if(bGraphTimerStart) KillTimer(hwndClockMain, IDTIMERDLL_GRAPH); bGraphTimerStart=FALSE;
		if(bTimerCheckNetStat) KillTimer(hwndClockMain, IDTIMERDLL_CHECKNETSTAT); bTimerCheckNetStat = FALSE;
		if(bTooltipTimerStart) KillTimer(hwndClockMain, IDTIMERDLL_TIP); bTooltipTimerStart=FALSE;
		KillTimer(hwndClockMain, IDTIMERDLL_DELEYED_RESPONSE);
		KillTimer(hwndClockMain, IDTIMERDLL_STARTUP_AUTOADJUST);
		startupAutoAdjustRetryRemaining = 0;

		if (oldWndProc && hwndClockMainSubclass &&
			(WNDPROC)WndProc == (WNDPROC)GetWindowLongPtr(hwndClockMainSubclass, GWLP_WNDPROC))
		{
			SubclassWindow(hwndClockMainSubclass, oldWndProc);
		}
		hwndClockMainSubclass = NULL;
		oldWndProc = NULL;
	}

	if (bWin11Main)
	{

		//if (Win11Type == 2) {
		//	//if (bAdjustTrayWin11SmallTaskbar) {
		//	//	//タスクバー幅を戻す(位置とサイズ)
		//	//	SetWindowPos(hwndTaskBarMain, NULL, 0, originalPosYTaskbar, originalWidthTaskbar, originalHeightTaskbar,
		//	//		SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSENDCHANGING | SWP_NOREDRAW | SWP_DEFERERASE);		//SWP_NOSENDCHANGINGを入れておかないとタスクバーは移動しない！
		//	//}
		//	//else {
		//		//タスクバー幅を戻す(サイズのみ)
		//		SetWindowPos(hwndTaskBarMain, NULL, 0, 0, originalWidthTaskbar, originalHeightTaskbar,
		//			SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOZORDER | SWP_NOSENDCHANGING | SWP_NOREDRAW | SWP_DEFERERASE);		//SWP_NOSENDCHANGINGを入れておかないとタスクバーは移動しない！
		//	//}
		//}

		//if ((Win11Type == 2) && oldProcTaskbarContentBridge_Win11 && IsWindow(hwndWin11ContentBridge))
		//	 //&& ((WNDPROC)WndProcTaskbarContentBridge_Win11 == (WNDPROC)GetWindowLongPtr(hwndWin11ContentBridge, GWLP_WNDPROC)))
		//{
		//	SubclassWindow(hwndWin11ContentBridge, oldProcTaskbarContentBridge_Win11);
		//	oldProcTaskbarContentBridge_Win11 = NULL;
		//	ShowWindow(hwndWin11ContentBridge, SW_SHOW);	//これをやらないとタスクバーが消える。
		//	ShowWindow(hwndTaskBarMain, SW_SHOW);	//これをやらないとタスクバーが消える。
		//}
		//else if (Win11Type < 2)
		{
			RemoveTraySubclassMain(SubclassTrayProc_Win11);
		}

		if (IsWindow(hwndClockMain)) {
			DestroyWindow(hwndClockMain);
		}
		hwndClockMain = NULL;
		UnregisterClass("TClockMain", hmod);

		if (IsWindow(hwndWin11Notify)) {
			SubclassWindow(hwndWin11Notify, DefWindowProc);	//これをしないと中継先のユーザインターフェースに行ってしまう。
			DestroyWindow(hwndWin11Notify);
		}
		hwndWin11Notify = NULL;

		CloseClassWindows(TEXT("TClockSub"));
		CloseClassWindows(TEXT("TClockNotify"));
		CloseClassWindows(TEXT("TClockMain"));
		CloseClassWindows(TEXT("TClockBarWin11"));

		UnregisterClass("TClockNotify", hmod);

//		if (Win11Type == 2) {
////			SubclassWindow(hwndTClockBarWin11, DefWindowProc);
//			PostMessage(hwndTClockBarWin11, WM_CLOSE, 0, 0);
//			UnregisterClass("TClockBarWin11", hmod);
//		}

	}else {
		RemoveTraySubclassMain(SubclassTrayProc);
	}


	RedrawMainTaskbar();

	//この後メインウィンドウを終了するのは: PostMessage(hwndTClockExeMain, WM_USER+2, 0, 0);を実行
	//ただし、このEndClockがWndProcのWM_CLOSEで呼ばれた場合にはメインから呼ばれているので、メイン側で終了処理が行われる。
	//そのため、PostMessageをここにコードしてはいけない。
}

/*------------------------------------------------
  subclass procedure of the clock
--------------------------------------------------*/
LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	HWND tempHwnd;
	tempHwnd = hwnd;

	//このコールバック関数はhwndClockMainとの組み合わせででしか正しく動作しないので、原則としてhwnd = hwndClockMainだがコールバック関数なのでtempHwndで処理している
	//messageは、定常運転時はWM_TIMER(275)以外はめったに来ない。
//	if (b_DebugLog) writeDebugLog_Win10("[tclock.c][WndProc] Window Message was recevied, message = ", message);


	if (message >= 0xC000 && message == RegisterWindowMessageW(AB_QUERY_MESSAGE))
		return ab_query_legacy((int)wParam);
	if (message >= 0xC000 && message == RegisterWindowMessageW(AB_AUTO_QUERY_MESSAGE))
		return ab_query_automatic((int)wParam, lParam);

	switch(message) // ツールチップ対応
	{
		case WM_MOUSEMOVE:
		case WM_LBUTTONDOWN:
		case WM_RBUTTONDOWN:
		case WM_MBUTTONDOWN:
		case WM_LBUTTONUP:
		case WM_RBUTTONUP:
		case WM_MBUTTONUP:
			//if (b_DebugLog) {
			//	writeDebugLog_Win10("[tclock.c][WndProc] Mouse Event received.", 999);
			//	writeDebugLog_Win10("[tclock.c][WndProc] xPos =", (int)GET_X_LPARAM(GetMessagePos()));
			//	writeDebugLog_Win10("[tclock.c][WndProc] yPos =", (int)GET_Y_LPARAM(GetMessagePos()));
			//}
			if (bEnableTooltip) {
					TooltipOnMouseEvent(tempHwnd, message, wParam, lParam, 1);
			}
			if (b_Sleeping)
			{
				b_Sleeping = FALSE;
				if (b_DebugLog) writeDebugLog_Win10("[tclock.c][WndProc] Awake from Sleep by Mouse Action", 999);
			}
			//if (Win11Type == 2)
			//{
			//	extern BOOL b_ShowingTClockBarWin11;
			//	if (b_ShowingTClockBarWin11) {
			//		ReturnToOriginalTaskBar();
			//	}
			//}
			break;
	}

	switch(message)
	{
        case EXT_DETACH_LAYOUT:ext_refresh_layout();return 0;
		case WM_NCDESTROY:
			tbe_release_frame(&g_tbeFrame);
			tbe_reset_color();
			sub_refresh_edges();
			ZeroMemory(&g_tbeRegion, sizeof(g_tbeRegion));
			if (oldWndProc && (WNDPROC)WndProc == (WNDPROC)GetWindowLongPtr(hwnd, GWLP_WNDPROC))
			{
				SubclassWindow(hwnd, oldWndProc);
			}
			if (hwndClockMainSubclass == hwnd) hwndClockMainSubclass = NULL;
			if (hwndClockMain == hwnd) hwndClockMain = NULL;
			{
				WNDPROC forwardProc = oldWndProc;
				oldWndProc = NULL;
				if (forwardProc) return CallWindowProc(forwardProc, hwnd, message, wParam, lParam);
			}
			return DefWindowProc(hwnd, message, wParam, lParam);
		case WM_DESTROY:
			// EndClock owns intentional destruction; never notify the EXE from nested teardown.
			if (g_clkEnding) return 0;
			if (b_DebugLog) writeDebugLog_Win10("[tclock.c][WndProc()] WM_DESTROY received, bAutoRestart =", bAutoRestart);
			//何らかの理由でWM_CLOSEではなく、直接DESTROYが来たケース。WinExplorerでDestroyするとこれが呼ばれる。Explorerクラッシュ時にはこれは来ない。
			if (bWin11Main) {
				if (bAutoRestart)
				{
					//再起動する場合
					RestartTClockFromDLL();
				}
				else
				{
					//終了する場合。時計側から終了する場合にはEndClock->PostMessageでWM_USER+2を送信
					EndClock();
					PostMessage(hwndTClockExeMain, WM_USER + 2, 0, 0);		//この行をコメントアウトするとDll側だけ終了する。exemainからonTimerZombieChekckで発見して、設定に沿って終了/再起動してくれる。
				}
			}
			break;
		case (WM_USER + 100):
			// 親ウィンドウから送られ、サイズを返すメッセージ。
			// Win10RS1(=AU)では、メインクロックではタスクトレイがこのメッセージを受けて対応する(SubClassTrayProc)ので、何もしなくて良い。
			// LRESULT形式でLOWORD=時計高さ、HIWORD=時計幅を返答すると場所が確保される。

			//if (g_winver&WIN10RS1) 
			break;

		// システムの設定を反映する
		case WM_THEMECHANGED:
		case WM_DWMCOLORIZATIONCOLORCHANGED:
		case WM_SYSCOLORCHANGE:
		case WM_WININICHANGE:
		case WM_TIMECHANGE:	
            ext_stop_timer(); flp_reset(g_flipContext);
		case (WM_USER+101):		// 親ウィンドウから送られる
		{
			if (message != WM_TIMECHANGE && message != WM_USER + 101) {
				g_abThemePending = TRUE;
				tbe_reset_color();
				sub_refresh_edges();
			}
			CreateClockDC();


			//b_WININICHANGED = TRUE;		//すぐにこのフラグを立てると画面設定更新前にontimer_win10が呼ばれてしまうので、待機後(DelayedResponseToSysChangeに移動)
			if (b_DebugLog)writeDebugLog_Win10("[tclock.c][WndProc] WM_WININICHANGE etc received. message = ", message);
			SetTimer(hwndClockMain, IDTIMERDLL_DELEYED_RESPONSE, 500, NULL);

			return 0;
		}
		case WM_SIZE:
		{
			//[ToDo]Wind11対応で3.5.0.3から変えたのでWin10で問題ないか要チェック！！ ->まずかったので戻した。
			//LRESULT ret;
			//CalcMainClockSize();
			//ret = oldWndProc(hwnd, message, wParam, lParam);
			//if (b_DebugLog) {
			//	writeDebugLog_Win10("[tclock.c][WndProc] ret from oldWndProc =", (int)ret);
			//}
			//return MAKELONG(widthMainClockFrame, heightMainClockFrame);
			break;
		}
		case WM_ERASEBKGND:
			break;
		case WM_SETFOCUS:
			bGetingFocus = TRUE;
			break;
		case WM_KILLFOCUS:
			bGetingFocus = FALSE;
			break;
		case WM_PAINT:
		{
			//RedrawTClockと処理は同じだがWM_PAINTに対してはGetDC->BeginPaintとかにする必要があるらしい
			PAINTSTRUCT ps;
			HDC hdc;
			hdc = BeginPaint(tempHwnd, &ps);
			DrawClock_New(hdc, FALSE);
			EndPaint(tempHwnd, &ps);
			return 0;
		}
		case WM_TIMER:
            if (wParam == IDTIMERDLL_FLIP) {
                if (b_Sleeping || !ext_is_active()) {
                    ext_stop_timer(); flp_reset(g_flipContext);
                } else ext_draw_frame();
                return 0;
            }
//			if (b_DebugLog) writeDebugLog_Win10("[tclock.c][WndProc() WM_TIMER received with ID: ", (int)wParam);
			if (wParam == IDTIMERDLL_STARTUP_AUTOADJUST) {
				KillTimer(hwndClockMain, IDTIMERDLL_STARTUP_AUTOADJUST);
				b_Sleeping = FALSE;
				if (startupAutoAdjustRetryRemaining > 0) {
					StartupAutoAdjustPass();
					startupAutoAdjustRetryRemaining--;
					if (startupAutoAdjustRetryRemaining > 0) {
						SetTimer(hwndClockMain, IDTIMERDLL_STARTUP_AUTOADJUST, 650, NULL);
					}
				}
				return 0;
			}
			if (!b_Sleeping)
			{
				if (wParam == IDTIMERDLL_DLLMAIN)
				{
					OnTimer_Win10();
				}
				else if (wParam == IDTIMERDLL_SYSINFO)
				{
					CollectFormatSources();
				}
				else if (wParam == IDTIMERDLL_CHECKNETSTAT)
				{
					OntimerCheckNetStat_Win10(tempHwnd);
				}
				else if (wParam == IDTIMERDLL_TIP) {
				//Ver 4.1以降はOnTimer_Win10から行うこととする。タイマーも起動しないようにしている。
//					TooltipOnTimer(tempHwnd);
				}
				else if (wParam == IDTIMERDLL_DELEYED_RESPONSE) {
					KillTimer(tempHwnd, IDTIMERDLL_DELEYED_RESPONSE);
					DelayedResponseToSyschange();
				}
				else if (wParam == IDTIMERDLL_WIN11TYPE2_SHOW_TASKBAR) {
					KillTimer(hwndClockMain, IDTIMERDLL_WIN11TYPE2_SHOW_TASKBAR);
					MoveWin11ContentBridge(3);
				}
			}
			else if (wParam == IDTIMERDLL_DLLMAIN)
			{
//				if (b_DebugLog) writeDebugLog_Win10("[tclock.c][WndProc] WM_TIMER actions cancelled because b_Sleeping = TRUE", 999);
			}
			return 0;
		// マウスダウン
		case WM_LBUTTONDOWN:
		case WM_RBUTTONDOWN:
		case WM_MBUTTONDOWN:
		case WM_XBUTTONDOWN:
			if (b_MinimalMode) {
				if (message == WM_RBUTTONDOWN && (wParam & MK_LBUTTON || ((wParam&MK_CONTROL)&&(wParam&MK_SHIFT)) || bRClickMenu)) {
					return 0;
				}
				return 0;
			}
			if (message == WM_RBUTTONDOWN && (wParam & MK_LBUTTON || ((wParam&MK_CONTROL)&&(wParam&MK_SHIFT)) || bRClickMenu))
			{
				return 0;
			}
			PostMessage(hwndTClockExeMain, message, wParam, lParam);
			return 0;

		// マウスアップ
		case WM_LBUTTONUP:
		case WM_RBUTTONUP:
		case WM_MBUTTONUP:
		case WM_XBUTTONUP:
			if (b_MinimalMode) {
				if (message == WM_RBUTTONUP && (wParam & MK_LBUTTON || ((wParam&MK_CONTROL)&&(wParam&MK_SHIFT)) || bRClickMenu)) {
					DWORD mp;
					mp = GetMessagePos();
					PostMessage(hwndTClockExeMain, WM_CONTEXTMENU, (WPARAM)tempHwnd, (LPARAM)mp);
				}
				return 0;
			}
			if (message == WM_RBUTTONUP && (wParam & MK_LBUTTON || ((wParam&MK_CONTROL)&&(wParam&MK_SHIFT)) || bRClickMenu))
			{

			//		{
			//			//test code
			//			char tempString[1024];
			//			strcpy(tempString, "test45678901234567890123456789");
			//			PostMessage(tempHwnd, CLOCKM_UPDATE_EXTTEXT, NULL, (LPARAM)tempString);		//read from lParam
			////			PostMessage(tempHwnd, CLOCKM_UPDATE_EXTTEXT, NULL, NULL);					//read from tclock-win11.ini ([ETC]ExtTXT_String)
			//		}

				DWORD mp;
				mp = GetMessagePos();
				PostMessage(hwndTClockExeMain, WM_CONTEXTMENU, (WPARAM)tempHwnd, (LPARAM)mp);
				//if (bWin11Main && (Win11Type == 2)) {	//クリックによりTClockBarWin11がタスクバーより前面に来てしまうのを戻す。
				//	SetWindowPos(hwndTClockBarWin11, hwndTaskBarMain, 0, 0, 0, 0,
				//		SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_NOSENDCHANGING | SWP_SHOWWINDOW);
				//}
				return 0;
			}

			PostMessage(hwndTClockExeMain, message, wParam, lParam);
			//// ↓右クリックがWM_CONTEXTMENUに変換されないようにoldWndProcを呼ばない
			//// 呼んでしまうと独自処理を割り当てたときもメニューが開いてしまう
			////if(message == WM_RBUTTONUP) break;
			return 0;

		case WM_MOUSEWHEEL:
            /* Wheel LPARAM is a screen point; the host validates it against the live clock. */
            if (!b_MinimalMode) PostMessageW(hwndTClockExeMain, message, wParam, lParam);
            return 0;
		case WM_MOUSEMOVE:
			return 0;
		case WM_CONTEXTMENU:   // 右クリックメニュー
			// ApplicationKeyを押されたときにくる
			// 右クリックの場合は↑で自前で変換しないと､独自処理を割り当てたときも
			// メニューが開いてしまう
			//if (bRClickMenu) {


				PostMessage(hwndTClockExeMain, message, wParam, lParam);
			//}
			return 0;
		case WM_NCHITTEST: // oldWndProcに処理させない
			return DefWindowProc(tempHwnd, message, wParam, lParam);
		case WM_MOUSEACTIVATE:
			return MA_ACTIVATE;
		// ファイルのドロップ
		case WM_DROPFILES:
			PostMessage(hwndTClockExeMain, WM_DROPFILES, wParam, lParam);
			return 0;
		case WM_NOTIFY: //ツールチップのテキスト表示
		{
			LRESULT lres;
			/* The WinUI tooltip is placed after the clock's own TTN_SHOW handling, before it shows. */
			if (((LPNMHDR)lParam)->code == TTN_SHOW && WuiIsTip(((LPNMHDR)lParam)->hwndFrom)) {
				TooltipOnNotify(&lres, lParam);
				wui_fit_tooltip(((LPNMHDR)lParam)->hwndFrom);
				return TRUE;
			}
			if (TooltipOnNotify(&lres, lParam)) return lres;
			break;
		}
		case WM_COMMAND:
			if (LOWORD(wParam) == IDC_EXIT) 
			{
				if (b_DebugLog) writeDebugLog_Win10("[tclock.c][WndProc()] WM_COMMAND with 102(IDC_EXIT) received", 999);
				EndClock();	// Modified by TTTT for Win10AU (WIN10RS1) compatibility
				return 0;
			}
			else if (LOWORD(wParam) == IDC_RESTART)
			{
				if (b_DebugLog) writeDebugLog_Win10("[tclock.c][WndProc()] WM_COMMAND with IDC_RESTART received", 999);
				RestartTClockFromDLL();	// Added by TTTT
				return 0;
			}
			else if (LOWORD(wParam) == CLOCKM_REQUEST_TEMPCOUNTERINFO)
			{
				return (numThermalZone * 200 + TempMoni_get((int)lParam));
			}
			else if (LOWORD(wParam) == CLOCKM_ZOMBIECHECK_CALL)
			{
				return 255;		//呼び出し元はメインプログラム(exemain.) 255を返すと、このコード(WndProc)が生きている = 改造時計が存在する、と判断される。
			}
			else if (LOWORD(wParam) == CLOCKM_QUERY_HEALTH)
			{
				return clk_health_flags();
			}
			else if (LOWORD(wParam) == CLOCKM_REQUEST_RECOVERY)
			{
				if ((int)lParam == CLKR_RELAYOUT_ONLY) {
					return clk_request_relayout();
				}
			}
			
			else if (LOWORD(wParam) == CLOCKM_BGCOLOR_UPDATE)
			{
				tbe_reset_color();
				sub_refresh_edges();
				g_abThemePending = TRUE;
				SetTimer(hwndClockMain, IDTIMERDLL_DELEYED_RESPONSE, 500, NULL);
				return 0;
			}
			else if (LOWORD(wParam) == CLOCKM_SNAPSHOT_AUTOBACK_SAVE)
			{
				return SaveCurrentAutoBackSnapshotToIni() ? 1 : 0;
			}
			else if (!b_CompactMode)
			{
				if (LOWORD(wParam) == CLOCKM_TOGGLE_BARMETER_VOLUME) toggleBarMeterFunc_Win10(0);// Added by TTTT
				if (LOWORD(wParam) == CLOCKM_TOGGLE_BARMETER_CPU) toggleBarMeterFunc_Win10(1);// Added by TTTT
				if (LOWORD(wParam) == CLOCKM_TOGGLE_BARMETER_BATTERY) toggleBarMeterFunc_Win10(2);// Added by TTTT
			}
			return 0;

		case CLOCKM_SLEEP_IN:
			if (b_DebugLog) writeDebugLog_Win10("[tclock.c][WndProc()] CLOCKM_SLEEP_IN received", 999);
			if (b_ModernStandbySupported) b_Sleeping = TRUE;
            ext_stop_surfaces();
            ext_stop_timer(); flp_reset(g_flipContext);
			return 0;

		case CLOCKM_SLEEP_AWAKE:
			if (b_DebugLog) writeDebugLog_Win10("[tclock.c][WndProc()] CLOCKM_SLEEP_AWAKE received", 999);
			b_Sleeping = FALSE;
            flp_reset(g_flipContext);
			return 0;

		case CLOCKM_REFRESHCLOCK: // refresh the clock
		{
			if (b_DebugLog) writeDebugLog_Win10("[tclock.c][WndProc] CLOCKM_REFRESHCLOCK received", 999);
			RestartOnRefresh();
			return 0;
		}
		//case CLOCKM_UPDATE_FORMAT:
		//{
		//	if (b_DebugLog) writeDebugLog_Win10("[tclock.c][WndProc()] CLOCKM_UPDATE_FORMAT received", 999);

		//	if (wParam == 1) {
		//		strcpy_s(format, 1024, (char*)lParam);
		//	}
		//	else
		//	{
		//		GetMyRegStr("Format", "Format", format, 1024, "mm/dd ddd\\n hh:nn:ss ");
		//	}



		//	char fmt_tmp[1024];
		//	strcpy(fmt_tmp, "<%");
		//	strcat(fmt_tmp, format);
		//	strcat(fmt_tmp, "%>");
		//	strcpy(format, fmt_tmp);

		//	int prevWidth, prevHeight;
		//	prevWidth = widthMainClockFrame;
		//	prevHeight = heightMainClockFrame;

		//	CalcMainClockSize();

		//	if ((prevWidth != widthMainClockFrame) || (prevHeight != heightMainClockFrame))
		//	{
		//		if (bWin11Main) {
		//			if (Win11Type == 2)
		//			{
		//				bSuppressGetTaskbarColor_Win11Type2 = TRUE;
		//			}

		//			SetMainClockOnTasktray_Win11();
		//		}
		//		else {
		//			RedrawMainTaskbar();
		//			//b_WININICHANGED = TRUE;
		//			//RedrawTClock();
		//			//SetMainClockOnTasktray();
		//		}
		//	}

		//	return 0;
		//}
		case WM_COPYDATA:
		{
			LRESULT copied;
			if (ccr_receive((HWND)wParam, (const COPYDATASTRUCT*)lParam, &copied)) return copied;
			if (rrt_receive((HWND)wParam, (const COPYDATASTRUCT*)lParam, &copied)) return copied;
		}
			if (fbr_receive((HWND)wParam, (const COPYDATASTRUCT*)lParam)) return TRUE;
			break;
		case TCF_BRIDGE_REDRAW:
			/* wParam: collect the new lease's sources before the first published frame. */
			if (wParam) CollectFormatSources();
			RedrawTClock();
			return 0;
		case TCR_REDRAW:
			RedrawTClock();
			return 0;
		case TCF_BRIDGE_TOOLTIP:
			TooltipRefreshBridge();
			return 0;
		case CLOCKM_UPDATE_EXTTEXT:	//0x0404
		{
			g_formatStyleResizePending = FALSE;
			// To Update "ExtTXT" in format
			// PostMessage(****TCLOCK_MAIN_HWND****, 0x0404, NULL, (LPARAM)char* string);
			// if lParam == NULL, text is read from tclock-win11.ini
			// if wParam == 1, Clock resize is disabled.

			if (b_DebugLog) writeDebugLog_Win10("[tclock.c][WndProc()] CLOCKM_UPDATE_EXTTEXT received", 999);

			if (!lParam){
				GetMyRegStr("ETC", "ExtTXT_String", ExtTXT_String, 128, "");
			}
			else {
				if (strlen((char*)lParam) < 129) {
					strcpy_s(ExtTXT_String, 128, (char*)lParam);
				}
				else {
					strcpy(ExtTXT_String, "Too Long");
				}
			}

			if (wParam != 1) {
				int prevWidth, prevHeight;
				prevWidth = widthMainClockFrame;
				prevHeight = heightMainClockFrame;

				CalcMainClockSize();

				if ((prevWidth != widthMainClockFrame) || (prevHeight != heightMainClockFrame))
				{
					if (bWin11Main) {
						//if (Win11Type == 2)
						//{
						//	bSuppressGetTaskbarColor_Win11Type2 = TRUE;
						//}

						SetMainClockOnTasktray_Win11();
					}
					else {
						RedrawMainTaskbar();
						//b_WININICHANGED = TRUE;
						//RedrawTClock();
						//SetMainClockOnTasktray();
					}
				}
			}

			return 0;
		}
		case CLOCKM_VISTACALENDAR:
			if (b_DebugLog) writeDebugLog_Win10("[tclock.c][WndProc() CLOCKM_VISTACALENDAR received", 999);
			if (bWin11Main)
			{
				ShellExecuteW(NULL, L"open", L"ms-actioncenter:", NULL, NULL, SW_SHOWNORMAL);
			}
			else
			{
				CallWindowProc(oldWndProc, tempHwnd, WM_LBUTTONDOWN, 0, 0);
				CallWindowProc(oldWndProc, tempHwnd, WM_LBUTTONUP, 0, 0);
			}
			return 0;

		case CLOCKM_SHOWAVAILABLENETWORKS:
			if (b_DebugLog) writeDebugLog_Win10("[tclock.c][WndProc() CLOCKM_SHOWAVAILABLENETWORKS received", 999);
			{
				ShellExecuteW(NULL, L"open", L"ms-availablenetworks:", NULL, NULL, SW_SHOWNORMAL);
			}
			return 0;

		case CLOCKM_SHOWPROFILELIST:
			saveAndOpenProfTable(TRUE);
			return 0;
		case CLOCKM_MOVEWIN11CONTENTBRIDGE:
			if (bWin11Main) MoveWin11ContentBridge((int)wParam);
			return 0;
		case CLOCKM_REFRESHTASKBAR: // refresh other elements than clock

			SetLayeredTaskbar(tempHwnd);
			RedrawMainTaskbar();	//即時反映のために必要。必要があればWindowsのリサイズ処理を通してMainClockの再配置やサイズ更新、hdcClock再作成が実行される。

			return 0;
		case WM_WINDOWPOSCHANGING:  // サイズ調整
			break;
	}
	return CallWindowProc(oldWndProc, tempHwnd, message, wParam, lParam);
}


void DelayedResponseToSyschange(void)
{
	if (g_abThemePending) {
		g_abThemePending = FALSE;
		if (bAutoBackMatchTaskbar && !fillbackcolor) {
			bAutoBackInitialized = FALSE;
			tickAutoBackLastAttempt = 0;
			RefreshAutoBackColors(TRUE, "ThemeChange");
		}
		InvalidateRect(hwndClockMain, NULL, FALSE);
	}
	if (b_DebugLog)writeDebugLog_Win10("[subclock.c] DelayedResponseToSyschange called.", 999);
	b_WININICHANGED = TRUE;	//次のOntimer_Win10->RedrawClockのタイミングでWin11Notifyが強制更新される。


	if (bEnableSubClks) {
		CheckSubClocks();
		SetAllSubClocks();
	}

	if (bWin11Main && bWin11LayoutDegraded && IsWindow(hwndClockMain)) {
		SetMainClockOnTasktray_Win11();
	}
}

void RestartOnRefresh(void)
{
	if (b_MinimalMode) {
		RestartOnRefreshMinimal();
		return;
	}

	if (InterlockedCompareExchange(&g_refresh_in_progress, 1, 0) != 0) {
		InterlockedExchange(&g_refresh_pending, 1);
				return;
	}

	if (b_DebugLog)writeDebugLog_Win10("[tclock.c] RestartOnRefresh called. bWin11Main =", bWin11Main);

	BOOL tempBool;
	//////b_ImmediateUsageUpdate = TRUE;

	tempBool = bEnableSubClks;

	/* Ensure CustomVars [Exec/Path/JsonValue] updates from property UI are reloaded. */
	CustomFormatVarsInvalidateSettings();
	CustomFormatVarsSuppressNextPreload();
	ReadData();

	if (!tempBool && bEnableSubClks) {
		ActivateSubClocks();
	}
	else if (tempBool && !bEnableSubClks) {
		DisableAllSubClocks();
	}

	InitAnalogClockData(hwndClockMain);

	tempBool = GetMyRegLong("Mouse", "DropFiles", FALSE);
	DragAcceptFiles(hwndClockMain, tempBool);

	if (bWin11Main)
	{
		//切り落とし位置などはウィンドウ情報がないと決められないので再度呼ぶ。
		GetWin11ElementSize();
//		GetWin11TrayWidth();	//呼んではNG。すでにサイズが変わっているので誤情報を取得してしまう。
		SetModifiedWidthWin11Tray();
		//CreateWin11NotifyDC();	//不要
		//Win11ではSetMainClockOnTasktray_Win11を実行する(Win11Type == 2の場合は必要)
		//if (Win11Type == 2) {
		//	SetMainClockOnTasktray_Win11();
		//}
		if (bEnabledWin11Notify) DrawWin11Notify(TRUE);	//通知アイコンの色の反映のため
	}

	//いったんサブクロックをクリア
	for (int i = 0; i < MAX_SUBSCREEN; i++)
	{
		if (bEnableSpecificSubClk[i]) {
			ClearSpecificSubClock(i);
			bSuppressUpdateSubClk[i] = TRUE;
		}
	}

	//グラフデータクリア
	ClearGraphData();

	RedrawMainTaskbar();

	b_WININICHANGED = TRUE;
	RedrawTClock();

	TooltipOnRefresh(hwndClockMain);

	InterlockedExchange(&g_refresh_in_progress, 0);
	if (InterlockedExchange(&g_refresh_pending, 0) != 0) {
		PostMessage(hwndClockMain, CLOCKM_REFRESHCLOCK, 0, 0);
	}
}

static void InitSysInfoMinimal(DWORD sysMask)
{
	g_netDisplay = (sysMask & (FORMAT_NET | FORMAT_CONNECTION)) != 0;
	g_netEnabled = g_netDisplay;
	g_netDisplayText[0] = L'\0';
	bDispSysInfo = FALSE;
	bTimerSysInfo = FALSE;
	bGetBattery = FALSE;
	bGetMem = FALSE;
	bGetNet = FALSE;
	bGetHdd = FALSE;
	bGetCpu = FALSE;
	bGetVol = FALSE;
	bGetGpu = FALSE;
	bGetTemp = FALSE;
	memset(&msMemory, 0, sizeof(msMemory));

	if ((sysMask & FORMAT_BATTERY) != 0) {
		bGetBattery = TRUE;
		bDispSysInfo = TRUE;
	}
	if ((sysMask & FORMAT_MEMORY) != 0) {
		bGetMem = TRUE;
		bDispSysInfo = TRUE;
	}
	if ((sysMask & FORMAT_NET) != 0) {
		bGetNet = TRUE;
	}
	if ((sysMask & FORMAT_HDD) != 0) {
		bGetHdd = TRUE;
		bDispSysInfo = TRUE;
	}
	if ((sysMask & FORMAT_CPU) != 0) {
		bGetCpu = TRUE;
		bDispSysInfo = TRUE;
	}
	if ((sysMask & FORMAT_VOL) != 0) {
		bGetVol = TRUE;
		bDispSysInfo = TRUE;
	}
	if ((sysMask & FORMAT_GPU) != 0) {
		bGetGpu = TRUE;
		bDispSysInfo = TRUE;
	}
	if ((sysMask & FORMAT_TEMP) != 0) {
		bGetTemp = TRUE;
		bDispSysInfo = TRUE;
	}

	if (sysMask != 0) {
		UpdateSysRes(bGetBattery, bGetMem, bGetNet, bGetHdd, bGetCpu, bGetVol, bGetGpu, bGetTemp);
	}
}

static void StartMinimalBackends(DWORD backendMask)
{
	if ((backendMask & MINBACK_PERMON) != 0) {
		PerMoni_start();
	}
	if ((backendMask & MINBACK_GPU) != 0) {
		GPUMoni_start();
	}
	if ((backendMask & MINBACK_TEMP) != 0) {
		TempMoni_start();
	}
	if ((backendMask & MINBACK_NET) != 0) {
		Net_start();
	}
	if ((backendMask & MINBACK_DISK) != 0) {
		DiskRate_start();
	}
	if ((backendMask & MINBACK_BATTERY) != 0) {
		CheckBatteryAvailability();
	}
}

static void StartMinimalTimers(DWORD sysMask)
{
	KillTimer(hwndClockMain, IDTIMERDLL_SYSINFO);
	KillTimer(hwndClockMain, IDTIMERDLL_CHECKNETSTAT);
	KillTimer(hwndClockMain, IDTIMERDLL_GRAPH);
	intervalTimerAdjust = 10;
	b_InitialTimerAdjust = TRUE;
	SetTimer(hwndClockMain, IDTIMERDLL_DLLMAIN, TimerCountForSec, NULL);
	bTimer = TRUE;

	if (sysMask != 0) {
		SetTimer(hwndClockMain, IDTIMERDLL_SYSINFO, TimerCountForSec + OFFSETMS_TIMER_SYSINFO, NULL);
		bTimerSysInfo = TRUE;
		bTimerAdjust_SysInfo = TRUE;
	}
	else {
		bTimerSysInfo = FALSE;
		bTimerAdjust_SysInfo = FALSE;
	}

	bTimerCheckNetStat = FALSE;
	bTimerAdjust_NetStat = FALSE;
}

static BOOL tc_begin_settings(void)
{
	WCHAR path[MAX_PATH];
	WCHAR* slash;
	DWORD length;
	const WCHAR name[] = L"tclock-win11.ini";
	if (!g_bIniSetting) return FALSE;
	length = GetModuleFileNameW((HMODULE)hmod, path, _countof(path));
	if (!length || length >= _countof(path)) return FALSE;
	slash = wcsrchr(path, L'\\');
	if (!slash) slash = wcsrchr(path, L'/');
	if (!slash || (size_t)(slash + 1 - path) + _countof(name) > _countof(path)) return FALSE;
	CopyMemory(slash + 1, name, sizeof(name));
	return tc_ini_beginW(path);
}

static void tc_read_minimal(void);
static void ReadDataMinimal(void)
{
	BOOL scope = tc_begin_settings();
	tc_read_minimal();
	if (scope) tc_ini_end();
}

static void tc_read_minimal(void)
{
	char fontname[80];
	char fmt_raw[1024];
	int fontsize;
	LONG weight, italic;
	SYSTEMTIME lt;
	DWORD dwInfoFormat;
	DWORD sysMask;
	DWORD backendMask;
	LONG readDepth;

	readDepth = InterlockedIncrement(&g_depth_ReadData);
	if (readDepth > 1) {
		InterlockedDecrement(&g_depth_ReadData);
		return;
	}

	b_DebugLog = GetMyRegLong(NULL, "DebugLog", FALSE);
	SetMyRegLong(NULL, "DebugLog", b_DebugLog);
	if (b_DebugLog) writeDebugLog_Win10("[tclock.c] ReadDataMinimal called.", 999);

	UpdateSettingFile();
	ext_load_settings();
	SetMyRegLong("Status_DoNotEdit", "Win11TClockMain", bWin11Main);

	GetModuleFileNameUTF8((HMODULE)hmod, g_mydir_dll, MAX_PATH);
	del_title(g_mydir_dll);

	b_NormalLog = GetMyRegLong(NULL, "NormalLog", TRUE);
	bAutoRestart = GetMyRegLong(NULL, "AutoRestart", TRUE);
	bEnableSubClks = GetMyRegLong(NULL, "EnableOnSubDisplay", TRUE);
	SetMyRegLong(NULL, "EnableOnSubDisplay", bEnableSubClks);
	offsetClockMS = (int)(short)GetMyRegLong(NULL, "OffsetClockMS", 0);
	SetMyRegLong(NULL, "OffsetClockMS", (int)(short)offsetClockMS);
	b_ModernStandbySupported = CheckModernStandbyCapability_Win10();

	colfore = (COLORREF)GetMyRegColor("Color_Font", "ForeColor", GetSysColor(COLOR_BTNTEXT));
	SetMyRegColor("Color_Font", "ForeColor", colfore);
	ColorWeekdayText = colfore;
	colWin11Notify = colfore;
	colback = (COLORREF)GetMyRegColor("Color_Font", "BackColor", GetSysColor(COLOR_3DFACE));
	SetMyRegColor("Color_Font", "BackColor", colback);
	colback2 = (COLORREF)GetMyRegColor("Color_Font", "BackColor2", colback);
	SetMyRegColor("Color_Font", "BackColor2", colback2);
	if (!GetMyRegLong("Color_Font", "UseBackColor2", FALSE)) {
		colback2 = colback;
	}

	fillbackcolor = GetMyRegLong("Color_Font", "UseBackColor", TRUE);
	ab_load_runtime();
	bAutoBackMatchTaskbar = GetMyRegLong("Color_Font", "AutoBackMatchTaskbar", TRUE);
	SetMyRegLong("Color_Font", "AutoBackMatchTaskbar", bAutoBackMatchTaskbar);
	autoBackAlpha = (int)GetMyRegLong("Color_Font", "AutoBackAlpha", 255);
	autoBackAlpha = ClampInt(autoBackAlpha, 0, 255);
	SetMyRegLong("Color_Font", "AutoBackAlpha", autoBackAlpha);
	autoBackBlendRatio = (int)GetMyRegLong("Color_Font", "AutoBackBlendRatio", 50);
	autoBackBlendRatio = ClampInt(autoBackBlendRatio, 0, 100);
	autoBackRefreshSec = (int)GetMyRegLong("Color_Font", "AutoBackRefreshSec", 1);
	autoBackRefreshSec = ClampInt(autoBackRefreshSec, 1, 120);
	SetMyRegLong("Color_Font", "AutoBackRefreshSec", autoBackRefreshSec);
	autoBackSampleClockOffset = (int)GetMyRegLong("Color_Font", "AutoBackSampleClockOffset", 0);
	autoBackSampleClockOffset = ClampInt(autoBackSampleClockOffset, -200, 200);
	autoBackSampleShowDesktopOffset = (int)GetMyRegLong("Color_Font", "AutoBackSampleShowDesktopOffset", 0);
	autoBackSampleShowDesktopOffset = ClampInt(autoBackSampleShowDesktopOffset, -200, 200);
	bAutoBackInitialized = FALSE;
	if (!fillbackcolor) {
		ab_read_colors();
		if (bAutoBackMatchTaskbar) RefreshAutoBackColors(TRUE, "ReadDataMinimal");
		else {
			bAutoBackInitialized = TRUE;
			tickAutoBackLastRefresh = GetTickCount();
		}
	}

	grad = GetMyRegLong("Color_Font", "GradDir", GRADIENT_FILL_RECT_H);
	bClockShadow = GetMyRegLong("Color_Font", "ForeColorShadow", FALSE);
	bClockBorder = GetMyRegLong("Color_Font", "ForeColorBorder", FALSE);
	colShadow = (COLORREF)GetMyRegColor("Color_Font", "ShadowColor", RGB(0, 0, 0));
	SetMyRegColor("Color_Font", "ShadowColor", colShadow);
	nShadowRange = (int)(short)GetMyRegLong("Color_Font", "ClockShadowRange", 1);
	bRClickMenu = TRUE;

	GetMyRegStr("Color_Font", "Font", fontname, 80, "");
	fontsize = GetMyRegLong("Color_Font", "FontSize", 12);
	weight = GetMyRegLong("Color_Font", "Bold", 0);
	if (weight) weight = FW_BOLD;
	else weight = 0;
	italic = GetMyRegLong("Color_Font", "Italic", 0);
	if (hFon) DeleteObject(hFon);
	hFon = CreateMyFont(fontname, fontsize, weight, italic);
	RefreshClockWorkFont();
	SetTClockFont();
	bEnableTooltip = FALSE;

	nTextPos = GetMyRegLong("Color_Font", "TextPos", 0);
	dwidth = (int)(short)GetMyRegLong("Color_Font", "ClockWidth", 0);
	dvpos = (int)(short)GetMyRegLong("Color_Font", "VertPos", 0);
	dlineheight = (int)(short)GetMyRegLong("Color_Font", "LineHeight", 0);

	bGraph = FALSE;
	if (bGraphTimerStart) KillTimer(hwndClockMain, IDTIMERDLL_GRAPH);
	bGraphTimerStart = FALSE;
	b_UseBarMeterBL = FALSE;
	b_UseBarMeterCU = FALSE;
	b_UseBarMeterGU = FALSE;
	b_EnableChime = FALSE;
	b_EnableBlinkOnChime = FALSE;
	b_EnableSecondaryChime = FALSE;

	b_CompactMode = GetMyRegLong(NULL, "CompactMode", FALSE);
	SetMyRegLong(NULL, "CompactMode", b_CompactMode);
	if (!b_SafeMode) {
		b_SafeMode = GetMyRegLong("Status_DoNotEdit", "SafeMode", FALSE);
	}
	if (b_SafeMode) {
		/* SafeMode recovery must not create subclocks on secondary taskbars. */
		b_CompactMode = TRUE;
		bEnableSubClks = FALSE;
	}

	GetMyRegStr("ETC", "LTEString", strLTE, 32, "LTE");
	if (strlen(strLTE) == 0) strcpy(strLTE, "LTE");
	GetMyRegStr("ETC", "LTEChar", strBuf, 32, "L");
	if (strlen(strBuf) == 0) strcpy(charLTE, "L");
	else strncpy(charLTE, strBuf, 1);
	NetMIX_Length = GetMyRegLong("ETC", "NetMIX_Length", 10);
	if (!b_MinimalMode) SetMyRegLong("ETC", "NetMIX_Length", NetMIX_Length);
	SSID_AP_Length = GetMyRegLong("ETC", "SSID_AP_Length", 10);
	if (!b_MinimalMode) SetMyRegLong("ETC", "SSID_AP_Length", SSID_AP_Length);

	AdjustThreshold = (int)(short)GetMyRegLong(NULL, "AdjustThreshold", 200);
	if (AdjustThreshold < 100) AdjustThreshold = 100;
	if (AdjustThreshold > 500) AdjustThreshold = 500;
	SetMyRegLong(NULL, "AdjustThreshold", AdjustThreshold);
	TimerCountForSec = (int)(short)GetMyRegLong("Status_DoNotEdit", "TimerCountForSec", 1000);
	if (AdjustThreshold > 400) TimerCountForSec = 1000;
	else if (TimerCountForSec > 1030) TimerCountForSec = 1030;
	else if (TimerCountForSec < 970) TimerCountForSec = 970;
	SetMyRegLong("Status_DoNotEdit", "TimerCountForSec", TimerCountForSec);

	adjustWin11TrayCutPosition = (int)(short)GetMyRegLong("Win11", "AdjustCutTray", 0);
	SetMyRegLong("Win11", "AdjustCutTray", adjustWin11TrayCutPosition);
	adjustWin11ClockWidth = (int)(short)GetMyRegLong("Win11", "AdjustWin11ClockWidth", 0);
	SetMyRegLong("Win11", "AdjustWin11ClockWidth", adjustWin11ClockWidth);
	adjustWin11DetectNotify = (int)(short)GetMyRegLong("Win11", "AdjustDetectNotify", 0);
	SetMyRegLong("Win11", "AdjustDetectNotify", adjustWin11DetectNotify);
	bEnableWin11NotifyIcon = FALSE;
	SetMyRegLong("Win11", "EnableWin11NotifyIcon", FALSE);
	if (bWin11Main && hwndWin11Notify) bEnabledWin11Notify = TRUE;
	else bEnabledWin11Notify = FALSE;
	bAdjustTrayWin11SmallTaskbar = (BOOL)GetMyRegLong("Win11", "AdjustWin11IconPosition", 1);
	SetMyRegLong("Win11", "AdjustWin11IconPosition", bAdjustTrayWin11SmallTaskbar);
	g_wuiIniValid = FALSE;
	wui_refresh(FALSE);

	GetMyRegStr("Format", "Format", fmt_raw, 1024, "mm/dd ddd\\n hh:nn:ss ");
	BuildMainFormatWrapped(fmt_raw, format, (int)sizeof(format), TRUE, "[tclock.c][ReadDataMinimal]");
	{
		WCHAR wtmp[4096];
		if (g_formatW) { free(g_formatW); g_formatW = NULL; }
		if (tc_utf8_to_utf16(format, wtmp, (int)(sizeof(wtmp) / sizeof(wtmp[0]))) > 0) {
			int fwLen = lstrlenW(wtmp) + 1;
			g_formatW = (WCHAR*)malloc((size_t)fwLen * sizeof(WCHAR));
			if (g_formatW) lstrcpyW(g_formatW, wtmp);
		}
	}

	FormatStyleLoadSettings();
	dwInfoFormat = g_formatW ? FindFormatW(g_formatW) : FindFormat(format);
	bDispSecond = (dwInfoFormat & FORMAT_SECOND) ? TRUE : FALSE;
	nDispBeat = dwInfoFormat & (FORMAT_BEAT1 | FORMAT_BEAT2);
	bHour12 = GetMyRegLong("Format", "Hour12", 0);
	bHourZero = GetMyRegLong("Format", "HourZero", 0);
	GetLocalTime(&lt);
	LastTime.wDay = lt.wDay;
	b_DayChange = TRUE;
	InitFormat(&lt);

	sysMask = min_sysmask(dwInfoFormat);
	backendMask = min_backendmask(sysMask);
	StartMinimalBackends(backendMask);
	InitSysInfoMinimal(sysMask);
	StartMinimalTimers(sysMask);

	CleanSettingFile();
	InterlockedDecrement(&g_depth_ReadData);
}

static void RestartOnRefreshMinimal(void)
{
	BOOL tempBool;

	if (InterlockedCompareExchange(&g_refresh_in_progress, 1, 0) != 0) {
		InterlockedExchange(&g_refresh_pending, 1);
		return;
	}

	tempBool = bEnableSubClks;
	ReadDataMinimal();

	if (!tempBool && bEnableSubClks) ActivateSubClocks();
	else if (tempBool && !bEnableSubClks) DisableAllSubClocks();

	DragAcceptFiles(hwndClockMain, FALSE);

	if (bWin11Main) {
		GetWin11ElementSize();
		SetModifiedWidthWin11Tray();
		if (bEnabledWin11Notify) DrawWin11Notify(TRUE);
	}

	for (int i = 0; i < MAX_SUBSCREEN; i++) {
		if (bEnableSpecificSubClk[i]) {
			ClearSpecificSubClock(i);
			bSuppressUpdateSubClk[i] = TRUE;
		}
	}

	ClearGraphData();
	RedrawMainTaskbar();
	b_WININICHANGED = TRUE;
	RedrawTClock();

	InterlockedExchange(&g_refresh_in_progress, 0);
	if (InterlockedExchange(&g_refresh_pending, 0) != 0) {
		PostMessage(hwndClockMain, CLOCKM_REFRESHCLOCK, 0, 0);
	}
}




/*------------------------------------------------
　設定の読み込みとデータの初期化
--------------------------------------------------*/
#define FORMAT_TAG_NORMALIZE_NO_TAG     0
#define FORMAT_TAG_NORMALIZE_HAS_TAG    1
#define FORMAT_TAG_NORMALIZE_MALFORMED  2

static int NormalizeMainFormatTagMarkers(const char* raw, char* out, int outLen)
{
	int i = 0;
	int j = 0;
	BOOL inTag = FALSE;
	BOOL sawTag = FALSE;

	if (!out || outLen <= 0) return FORMAT_TAG_NORMALIZE_MALFORMED;
	out[0] = '\0';
	if (!raw) return FORMAT_TAG_NORMALIZE_MALFORMED;

	while (raw[i]) {
		if (j >= outLen - 1) {
			return FORMAT_TAG_NORMALIZE_MALFORMED;
		}
		if (!inTag) {
			if (raw[i] == '<' && raw[i + 1] == '%') {
				/* Preserve explicit block boundaries for named placeholders. */
				if (j + 4 >= outLen) return FORMAT_TAG_NORMALIZE_MALFORMED;
				CopyMemory(out + j, "%><%", 4); j += 4;
				inTag = TRUE;
				sawTag = TRUE;
				i += 2;
				continue;
			}
			if (raw[i] == '%' && raw[i + 1] == '>') {
				return FORMAT_TAG_NORMALIZE_MALFORMED;
			}
			out[j++] = raw[i++];
		}
		else {
			if (raw[i] == '%' && raw[i + 1] == '>') {
				if (j + 6 >= outLen) return FORMAT_TAG_NORMALIZE_MALFORMED;
				CopyMemory(out + j, "%><%\"\"", 6); j += 6;
				inTag = FALSE;
				i += 2;
				continue;
			}
			if (raw[i] == '<' && raw[i + 1] == '%') {
				return FORMAT_TAG_NORMALIZE_MALFORMED;
			}
			out[j++] = raw[i++];
		}
	}

	if (inTag) {
		return FORMAT_TAG_NORMALIZE_MALFORMED;
	}
	out[j] = '\0';
	return sawTag ? FORMAT_TAG_NORMALIZE_HAS_TAG : FORMAT_TAG_NORMALIZE_NO_TAG;
}

void BuildMainFormatWrapped(const char* raw, char* out, int outLen, BOOL logMalformed, const char* logContext)
{
	char* normalized;
	int normalize_result;
	const char* content;

	if (!raw || !out || outLen <= 0) return;
	out[0] = '\0';

	normalized = (char*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)outLen);
	if (!normalized) {
		normalize_result = FORMAT_TAG_NORMALIZE_MALFORMED;
		content = raw;
	}
	else {
		normalize_result = NormalizeMainFormatTagMarkers(raw, normalized, outLen);
		content = (normalize_result == FORMAT_TAG_NORMALIZE_HAS_TAG) ? normalized : raw;
	}

	_snprintf(out, outLen, "<%%\"\"%s%%>", content);
	out[outLen - 1] = '\0';

	if (normalize_result == FORMAT_TAG_NORMALIZE_MALFORMED && logMalformed && b_DebugLog) {
		char msg[1024];
		if (!logContext || !logContext[0]) logContext = "[tclock.c]";
		_snprintf(msg, (int)sizeof(msg), "%s malformed Format tag sequence; fallback to legacy wrap.", logContext);
		msg[sizeof(msg) - 1] = '\0';
		writeDebugLog_Win10(msg, 999);
	}

	if (normalized) {
		HeapFree(GetProcessHeap(), 0, normalized);
	}
}

static void AppendKeywordCsv(char* out, int cch_out, const char* value)
{
	int out_len;
	int value_len;

	if (value == NULL || value[0] == '\0') return;

	out_len = (int)strlen(out);
	value_len = (int)strlen(value);
	if (out_len >= cch_out - 1) return;

	if (out_len > 0) {
		if (out_len + 1 >= cch_out - 1) return;
		out[out_len++] = ',';
		out[out_len] = '\0';
	}

	if (out_len + value_len >= cch_out) {
		value_len = cch_out - out_len - 1;
	}
	if (value_len > 0) {
		lstrcpyn(out + out_len, value, value_len + 1);
	}
}

static void LoadKeywordCsv(char* out, int cch_out, const char* section, const char* combined_entry, const char* legacy_prefix)
{
	int index;
	char entry[64];
	char value[64];

	GetMyRegStr(section, combined_entry, out, cch_out, "");
	if (out[0] != '\0') return;

	for (index = 1; index <= 5; index++) {
		wsprintf(entry, "%s%d", legacy_prefix, index);
		GetMyRegStr(section, entry, value, (int)sizeof(value), "");
		AppendKeywordCsv(out, cch_out, value);
	}
}

static void LoadVpnKeywordCsv(char* out, int cch_out)
{
	LoadKeywordCsv(out, cch_out, "VPN", "VPNKeywords", "VPN_Keyword");
	if (out[0] != '\0') return;

	AppendKeywordCsv(out, cch_out, "VPN");
}

static void FormatStyleClearFonts(void)
{
	int i;
	HFONT stock = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
	for (i = 0; i < g_formatStyleFontCount; i++) {
		if (g_formatStyleFonts[i].font && g_formatStyleFonts[i].font != stock) {
			DeleteObject(g_formatStyleFonts[i].font);
		}
	}
	ZeroMemory(g_formatStyleFonts, sizeof(g_formatStyleFonts));
	g_formatStyleFontCount = 0;
}

static void FormatStyleRefreshBase(void)
{
	LOGFONTW lf;
	HDC hdc;
	HFONT oldFont;
	int dpi = 96;
	ZeroMemory(&g_formatStyleBase, sizeof(g_formatStyleBase));
	g_formatStyleBase.setMask = TC_FS_PROP_FORE_COLOR | TC_FS_PROP_FONT | TC_FS_PROP_FONT_SIZE |
		TC_FS_PROP_BOLD | TC_FS_PROP_ITALIC | TC_FS_PROP_SHADOW | TC_FS_PROP_BORDER |
		TC_FS_PROP_SHADOW_COLOR | TC_FS_PROP_SHADOW_RANGE;
	g_formatStyleBase.foreColor = colfore;
	g_formatStyleBase.shadowColor = colShadow;
	g_formatStyleBase.fontSize = 12;
	g_formatStyleBase.shadowRange = nShadowRange;
	g_formatStyleBase.shadow = (BYTE)(bClockShadow ? 1 : 0);
	g_formatStyleBase.border = (BYTE)(bClockBorder ? 1 : 0);
	ZeroMemory(&lf, sizeof(lf));
	if (!hFon || GetObjectW(hFon, sizeof(lf), &lf) != sizeof(lf)) return;
	hdc = GetDC(NULL);
	if (hdc) {
		dpi = GetDeviceCaps(hdc, LOGPIXELSY);
		oldFont = (HFONT)SelectObject(hdc, hFon);
		GetTextFaceW(hdc, LF_FACESIZE, g_formatStyleBase.fontFace);
		if (oldFont) SelectObject(hdc, oldFont);
		ReleaseDC(NULL, hdc);
	}
	if (dpi <= 0) dpi = 96;
	g_formatStyleBase.fontSize = MulDiv(abs(lf.lfHeight), 72, dpi);
	if (g_formatStyleBase.fontSize < 1) g_formatStyleBase.fontSize = 12;
	g_formatStyleBase.bold = (BYTE)(lf.lfWeight >= FW_BOLD ? 1 : 0);
	g_formatStyleBase.italic = (BYTE)(lf.lfItalic ? 1 : 0);
}

static void FormatStyleLoadSettings(void)
{
	enum { SECTION_BYTES = 32768 };
	char* section = NULL;
	WCHAR* sectionW = NULL;
	TC_FS_RULESET loaded;
	TC_FS_REPORT report;
	BOOL truncated = FALSE;
	BOOL isUtf8 = FALSE;
	UINT codePage;
	DWORD flags;
	int count;
	int usedBytes;
	int wideCount;
	int i;

	FormatStyleClearFonts();
	FormatStyleRefreshBase();
	g_formatStyleWidthWatermark = 0;
	g_formatStyleHeightWatermark = 0;
	g_formatStyleResizePending = FALSE;
	TcFormatStyleInit(&loaded);
	ZeroMemory(&report, sizeof(report));
	if (b_SafeMode || b_MinimalMode || !g_inifile[0]) {
		g_formatStyleRules = loaded;
		ZeroMemory(&g_formatStyleReport, sizeof(g_formatStyleReport));
		return;
	}
	section = (char*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, SECTION_BYTES);
	if (!section) goto fail;
	count = tc_ini_utf8_read_section_multisz_ex(g_inifile, "FormatStyle", section, SECTION_BYTES, &truncated);
	if (count <= 0) goto done;
	if (truncated) {
		report.errors = 1;
		lstrcpynW(report.message, L"FormatStyle section exceeds 32 KiB", TC_FS_DIAG_CCH);
		goto fail;
	}
	for (i = 0; i + 1 < SECTION_BYTES && (section[i] || section[i + 1]); i++) {}
	if (i + 1 >= SECTION_BYTES) goto fail;
	usedBytes = i + 2;
	tc_ini_utf8_detect_file(g_inifile, &isUtf8, NULL);
	codePage = isUtf8 ? CP_UTF8 : tc_current_ansi_codepage();
	flags = isUtf8 ? MB_ERR_INVALID_CHARS : 0;
	// Compatibility boundary: decode INI contents from UTF-8 or the configured legacy code page; paths and commands stay UTF-16.
	wideCount = MultiByteToWideChar(codePage, flags, section, usedBytes, NULL, 0);
	if (wideCount <= 1) goto fail;
	sectionW = (WCHAR*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)(wideCount + 1) * sizeof(WCHAR));
	// Compatibility boundary: convert already-read INI value bytes only; no path or command crosses this legacy-codepage boundary.
	if (!sectionW || MultiByteToWideChar(codePage, flags, section, usedBytes, sectionW, wideCount) != wideCount) goto fail;
	sectionW[wideCount] = L'\0';
	if (!TcFormatStyleLoadMulti(sectionW, wideCount + 1, &loaded, &report)) goto fail;
	if (loaded.ruleCount == 0) loaded.enabled = FALSE;

done:
	g_formatStyleRules = loaded;
	g_formatStyleReport = report;
	if (b_DebugLog && loaded.enabled) {
		writeDebugLog_Win10("[tclock.c][FormatStyle] active rules =", loaded.ruleCount);
		writeDebugLog_Win10("[tclock.c][FormatStyle] invalid rules =", loaded.invalidCount);
	}
	if (sectionW) HeapFree(GetProcessHeap(), 0, sectionW);
	if (section) HeapFree(GetProcessHeap(), 0, section);
	return;

fail:
	TcFormatStyleInit(&loaded);
	g_formatStyleRules = loaded;
	g_formatStyleReport = report;
	if (b_DebugLog) writeDebugLog_Win10("[tclock.c][FormatStyle] section disabled", 999);
	if (sectionW) HeapFree(GetProcessHeap(), 0, sectionW);
	if (section) HeapFree(GetProcessHeap(), 0, section);
}

static void tc_read_settings(void);
void ReadData(void)
{
	BOOL scope = tc_begin_settings();
	tc_read_settings();
	if (scope) tc_ini_end();
}

static void tc_read_settings(void)
{
	int i;
	char fontname[80];
	char strTemp[128];
	int fontsize;
	LONG weight, italic;
	SYSTEMTIME lt;
	DWORD dwInfoFormat;
	LONG readDepth;

	extern BOOL b_exist_DOWzone;
	b_exist_DOWzone = FALSE;

	readDepth = InterlockedIncrement(&g_depth_ReadData);
	if (readDepth > 1)
	{
				InterlockedDecrement(&g_depth_ReadData);
		return;
	}

	b_DebugLog = GetMyRegLong(NULL, "DebugLog", FALSE);
	SetMyRegLong(NULL, "DebugLog", b_DebugLog);

	if (b_DebugLog) writeDebugLog_Win10("[tclock.c] ReadData called.", 999);



	UpdateSettingFile();
	ext_load_settings();

	SetMyRegLong("Status_DoNotEdit", "Win11TClockMain", bWin11Main);

	//SetMyRegLong("Status_DoNotEdit", "WindowsType", Win11Type);

	GetModuleFileNameUTF8((HMODULE)hmod, g_mydir_dll, MAX_PATH);		//iniファイル経由でなくディレクトリ取得するように by TTTT
	del_title(g_mydir_dll);






	b_NormalLog = GetMyRegLong(NULL, "NormalLog", TRUE);

	bAutoRestart = GetMyRegLong(NULL, "AutoRestart", TRUE);

	b_DebugLog_RegAccess = GetMyRegLong(NULL, "DebugLog_RegAccess", FALSE);
	b_DebugLog_Specific = GetMyRegLong(NULL, "DebugLog_Specific", FALSE);

	b_AutoClearLogFile = GetMyRegLong(NULL, "AutoClearLogFile", TRUE);
	SetMyRegLong(NULL, "AutoClearLogFile", b_AutoClearLogFile);

	AutoClearLogLines = GetMyRegLong(NULL, "AutoClearLogLines", 1000);
	if (AutoClearLogLines < 100) AutoClearLogLines = 100;
	SetMyRegLong(NULL, "AutoClearLogLines", AutoClearLogLines);

	b_English = GetMyRegLong(NULL, "EnglishMenu", FALSE);



	bEnableSubClks = GetMyRegLong(NULL, "EnableOnSubDisplay", TRUE);
	SetMyRegLong(NULL, "EnableOnSubDisplay", bEnableSubClks);

	offsetClockMS = (int)(short)GetMyRegLong(NULL, "OffsetClockMS", 0);
	SetMyRegLong(NULL, "OffsetClockMS", (int)(short)offsetClockMS);


	//Win11でiniファイル読み出し時に無効化する場合にはコメントアウトを外す。

//	if (bWin11Main) bEnableSubClks = FALSE;
	

	//LogLineCount = AutoClearLogLines;
	LogLineCount = 0;

	b_ExistLTEProfile = GetMyRegLong("Status_DoNotEdit", "ExistLTEProfile", FALSE);

	b_ExistMeteredProfile = GetMyRegLong("Status_DoNotEdit", "ExistMeteredProfile", FALSE);

	//モダンスタンバイ対応確認
	b_ModernStandbySupported = CheckModernStandbyCapability_Win10();

	//設定番号取得


	colfore = (COLORREF)GetMyRegColor("Color_Font", "ForeColor", GetSysColor(COLOR_BTNTEXT));
//	if (colfore & 0x80000000) colfore = GetSysColor(colfore & 0x00ffffff);
	SetMyRegColor("Color_Font", "ForeColor", colfore);

	ColorWeekdayText = colfore;
	colWin11Notify = colfore;		//通知アイコンはメインテキストと同色

	colback = (COLORREF)GetMyRegColor("Color_Font", "BackColor", GetSysColor(COLOR_3DFACE));
//	if (colback & 0x80000000) colback = GetSysColor(colback & 0x00ffffff);
	SetMyRegColor("Color_Font", "BackColor", colback);

	colback2 = (COLORREF)GetMyRegColor("Color_Font", "BackColor2", colback);
//	if (colback2 & 0x80000000) colback2 = GetSysColor(colback2 & 0x00ffffff);
	SetMyRegColor("Color_Font", "BackColor2", colback2);

	if (!GetMyRegLong("Color_Font", "UseBackColor2", FALSE))
	{
		colback2 = colback;
	}


	fillbackcolor = GetMyRegLong("Color_Font", "UseBackColor", TRUE);
	ab_load_runtime();
	bAutoBackMatchTaskbar = GetMyRegLong("Color_Font", "AutoBackMatchTaskbar", TRUE);
	SetMyRegLong("Color_Font", "AutoBackMatchTaskbar", bAutoBackMatchTaskbar);
	autoBackAlpha = (int)GetMyRegLong("Color_Font", "AutoBackAlpha", 255);
	autoBackAlpha = ClampInt(autoBackAlpha, 0, 255);
	SetMyRegLong("Color_Font", "AutoBackAlpha", autoBackAlpha);
	autoBackBlendRatio = (int)GetMyRegLong("Color_Font", "AutoBackBlendRatio", 50);
	autoBackBlendRatio = ClampInt(autoBackBlendRatio, 0, 100);
	autoBackRefreshSec = (int)GetMyRegLong("Color_Font", "AutoBackRefreshSec", 1);
	autoBackRefreshSec = ClampInt(autoBackRefreshSec, 1, 120);
	SetMyRegLong("Color_Font", "AutoBackRefreshSec", autoBackRefreshSec);
	autoBackSampleClockOffset = (int)GetMyRegLong("Color_Font", "AutoBackSampleClockOffset", 0);
	autoBackSampleClockOffset = ClampInt(autoBackSampleClockOffset, -200, 200);
	autoBackSampleShowDesktopOffset = (int)GetMyRegLong("Color_Font", "AutoBackSampleShowDesktopOffset", 0);
	autoBackSampleShowDesktopOffset = ClampInt(autoBackSampleShowDesktopOffset, -200, 200);
	bAutoBackInitialized = FALSE;
	if (!fillbackcolor) {
		ab_read_colors();
		if (bAutoBackMatchTaskbar) {
			// A saved color is fallback data, not a fresh acquisition after Apply/startup.
			RefreshAutoBackColors(TRUE, "ReadData");
		}
		else {
			bAutoBackInitialized = TRUE;
			tickAutoBackLastRefresh = GetTickCount();
		}
	}

	grad = GetMyRegLong("Color_Font", "GradDir", GRADIENT_FILL_RECT_H);

	bClockShadow = GetMyRegLong("Color_Font", "ForeColorShadow", FALSE);
	bClockBorder = GetMyRegLong("Color_Font", "ForeColorBorder", FALSE);

	colShadow = (COLORREF)GetMyRegColor("Color_Font", "ShadowColor", RGB(0, 0, 0));
	//if (colShadow & 0x80000000) colShadow = GetSysColor(colShadow & 0x00ffffff);
	SetMyRegColor("Color_Font", "ShadowColor", colShadow);

	nShadowRange = (int)(short)GetMyRegLong("Color_Font", "ClockShadowRange", 1);

	bRClickMenu = GetMyRegLong("Mouse", "RightClickMenu", TRUE);


	GetMyRegStr("Color_Font", "Font", fontname, 80, "");

	fontsize = GetMyRegLong("Color_Font", "FontSize", 12);
	weight = GetMyRegLong("Color_Font", "Bold", 0);
	if(weight) weight = FW_BOLD;
	else weight = 0;
	italic = GetMyRegLong("Color_Font", "Italic", 0);

	hFon = CreateMyFont(fontname, fontsize, weight, italic);
	RefreshClockWorkFont();
	SetTClockFont();

	TooltipReadData();

	//Ver 4.1でツールチップ更新はOnTimer_Win10から実行することにしたのでコメントアウト
	//if (bTooltipTimerStart) KillTimer(hwndClockMain, IDTIMERDLL_TIP); bTooltipTimerStart = FALSE;
	//if (bEnableTooltip) {
	//	bTooltipTimerStart = SetTimer(hwndClockMain, IDTIMERDLL_TIP, 200, NULL) != 0;
	//}

	nTextPos = GetMyRegLong("Color_Font", "TextPos", 0);

	dwidth = (int)(short)GetMyRegLong("Color_Font", "ClockWidth", 0);
	dvpos = (int)(short)GetMyRegLong("Color_Font", "VertPos", 0);
	dlineheight = (int)(short)GetMyRegLong("Color_Font", "LineHeight", 0);



	bGraph = GetMyRegLong("Graph", "BackNet", FALSE);
	SetMyRegLong("Graph", "BackNet", bGraph);

	bEnableGPUGraph = GetMyRegLong("Graph", "EnableGPUGraph", TRUE);
	SetMyRegLong("Graph", "EnableGPUGraph", bEnableGPUGraph);

	bUseBarMeterColForGraph = GetMyRegLong("Graph", "UseBarMeterColForGraph", FALSE);
	SetMyRegLong("Graph", "UseBarMeterColForGraph", bUseBarMeterColForGraph);

	bLogGraph = GetMyRegLong("Graph", "LogGraph", FALSE);
	bReverseGraph = GetMyRegLong("Graph", "ReverseGraph", FALSE);
	bGraphTate = GetMyRegLong("Graph", "GraphTate", FALSE);
	NetGraphScaleRecv = GetMyRegLong("Graph", "NetGraphScaleRecv", 100);
	NetGraphScaleSend = GetMyRegLong("Graph", "NetGraphScaleSend", 100);
	ColSend = GetMyRegColor("Graph", "BackNetColSend", RGB(255, 0, 0));
	ColRecv = GetMyRegColor("Graph", "BackNetColRecv", RGB(0, 255, 0));
	ColSR = GetMyRegColor("Graph", "BackNetColSR", 0x00800080);

	ColorCPUGraph = GetMyRegColor("Graph", "ColorCPUGraph", RGB(0, 255, 0));
	ColorCPUGraph2 = GetMyRegColor("Graph", "ColorCPUGraph2", RGB(255, 0, 0));
	ColorGPUGraph = GetMyRegColor("Graph", "ColorGPUGraph", RGB(255, 0, 255));


	graphInterval = 1;
	graphMode = GetMyRegLong("Graph", "GraphMode", 1);
	//cpuHigh = GetMyRegLong("Graph", "CpuHigh", 70);
	GraphL = GetMyRegLong("Graph", "GraphLeft", 0);
	GraphT = GetMyRegLong("Graph", "GraphTop", 0);
	GraphR = GetMyRegLong("Graph", "GraphRight", 1);
	GraphB = GetMyRegLong("Graph", "GraphBottom", 1);
	GraphType = GetMyRegLong("Graph", "GraphType", 1);

	if (bLogGraph)
	{
		if (NetGraphScaleRecv > 9) LogDigit = (int)log10(NetGraphScaleRecv) + 1;
		if (NetGraphScaleSend > 9) LogDigit2 = (int)log10(NetGraphScaleSend) + 1;
	}


	previousLTEProfNum = GetMyRegLong("Status_DoNotEdit", "PreviousLTEProfNumber", 0);
	SetMyRegLong("Status_DoNotEdit", "PreviousLTEProfNumber", previousLTEProfNum);

	GetMyRegStr("Status_DoNotEdit", "PreviousLTEProfName", previousLTEProfName, 256, "");
	if (previousLTEProfName[0]) {
		SetMyRegStr("Status_DoNotEdit", "PreviousLTEProfName", previousLTEProfName);
	}

	LoadVpnKeywordCsv(strVPN_Keywords, (int)sizeof(strVPN_Keywords));
	if (strVPN_Keywords[0]) {
		SetMyRegStr("VPN", "VPNKeywords", strVPN_Keywords);
	}

	LoadKeywordCsv(strVPN_Excludes, (int)sizeof(strVPN_Excludes), "VPN", "VPNExcludeKeywords", "VPN_Exclude");
	if (strVPN_Excludes[0]) {
		SetMyRegStr("VPN", "VPNExcludeKeywords", strVPN_Excludes);
	}

	LoadKeywordCsv(strEthernet_Keywords, (int)sizeof(strEthernet_Keywords), "ETC", "EthernetKeywords", "Ethernet_Keyword");
	if (strEthernet_Keywords[0]) {
		SetMyRegStr("ETC", "EthernetKeywords", strEthernet_Keywords);
	}

	//CompactMode Added by TTTT
	b_CompactMode = GetMyRegLong(NULL, "CompactMode", FALSE);
	SetMyRegLong(NULL, "CompactMode", b_CompactMode);


	//SafeMode operation Added by TTTT
	if (!b_SafeMode) {
		b_SafeMode = GetMyRegLong("Status_DoNotEdit", "SafeMode", FALSE);
	}
	if (b_DebugLog) writeDebugLog_Win10("[tclock.c][ReadData] b_SafeMode was retrieved from tclock-win11.ini as ", b_SafeMode);

	if (b_SafeMode)
	{
		/* SafeMode recovery must not create subclocks on secondary taskbars. */
		b_CompactMode = TRUE;
		bEnableSubClks = FALSE;
	}

	GetMyRegStr("ETC", "LTEString", strLTE, 32, "LTE");
	if (strlen(strLTE) == 0) strcpy(strLTE, "LTE");

	GetMyRegStr("ETC", "LTEChar", strBuf, 32, "L");
	if (strlen(strBuf) == 0)
	{
		strcpy(charLTE, "L");
	}
	else
	{
		strncpy(charLTE, strBuf, 1);
	}


	GetMyRegStr("ETC", "MuteString", strMute, 32, "*");
	if (strlen(strMute) == 0) strcpy(strMute, "*");




	int BarMeterWidth;
	int BarMeterSpacing;

	
	b_BarMeterVL_Horizontal = GetMyRegLong("BarMeter", "BarMeterVL_Horizontal", FALSE);

	b_BarMeterBL_Horizontal = GetMyRegLong("BarMeter", "BarMeterBL_Horizontal", FALSE);
	
	b_BarMeterCU_Horizontal = GetMyRegLong("BarMeter", "BarMeterCU_Horizontal", FALSE);
	
	b_BarMeterNet_Horizontal = GetMyRegLong("BarMeter", "BarMeterNet_Horizontal", FALSE);

	
	b_BarMeterVL_HorizontalToLeft = GetMyRegLong("BarMeter", "BarMeterVL_HorizontalToLeft", FALSE);

	b_BarMeterBL_HorizontalToLeft = GetMyRegLong("BarMeter", "BarMeterBL_HorizontalToLeft", FALSE);

	b_BarMeterCU_HorizontalToLeft = GetMyRegLong("BarMeter", "BarMeterCU_HorizontalToLeft", FALSE);

	b_BarMeterNet_HorizontalToLeft = GetMyRegLong("BarMeter", "BarMeterNet_HorizontalToLeft", FALSE);



	b_UseBarMeterVL = GetMyRegLong("BarMeter", "UseBarMeterVL", 0);


	ColorBarMeterVL = (COLORREF)GetMyRegColor("BarMeter", "ColorBarMeterVL", RGB(0, 255, 0));

	ColorBarMeterVL_Mute = (COLORREF)GetMyRegColor("BarMeter", "ColorBarMeterVL_Mute", RGB(255, 0, 0));

	BarMeterVL_Right = (int)(short)GetMyRegLong("BarMeter", "BarMeterVL_Right", 290);

	BarMeterWidth = (int)(short)GetMyRegLong("BarMeter", "BarMeterVL_Width", 5);
	if (BarMeterWidth <= 0) BarMeterWidth = 5;
	BarMeterVL_Left = BarMeterVL_Right + BarMeterWidth;

	BarMeterVL_Bottom = (int)(short)GetMyRegLong("BarMeter", "BarMeterVL_Bottom", 0);
	if (BarMeterVL_Bottom < 0) BarMeterVL_Bottom = 0;

	BarMeterVL_Top = (int)(short)GetMyRegLong("BarMeter", "BarMeterVL_Top", 0);
	if (BarMeterVL_Top < 0) BarMeterVL_Top = 0;



	b_UseBarMeterBL = GetMyRegLong("BarMeter", "UseBarMeterBL", 0);


	ColorBarMeterBL_Charge = (COLORREF)GetMyRegColor("BarMeter", "ColorBarMeterBL_Charge", RGB(255, 165, 0));

	ColorBarMeterBL_High = (COLORREF)GetMyRegColor("BarMeter", "ColorBarMeterBL_High", RGB(0, 255, 0));

	ColorBarMeterBL_Mid = (COLORREF)GetMyRegColor("BarMeter", "ColorBarMeterBL_Mid", RGB(255, 255, 0));

	ColorBarMeterBL_Low = (COLORREF)GetMyRegColor("BarMeter", "ColorBarMeterBL_Low", RGB(255, 0, 0));

	BarMeterBL_Right = (int)(short)GetMyRegLong("BarMeter", "BarMeterBL_Right", 210);
	
	BarMeterWidth = (int)(short)GetMyRegLong("BarMeter", "BarMeterBL_Width", 5);
	if (BarMeterWidth <= 0) BarMeterWidth = 5;
	BarMeterBL_Left = BarMeterBL_Right + BarMeterWidth;


	BarMeterBL_Bottom = (int)(short)GetMyRegLong("BarMeter", "BarMeterBL_Bottom", 0);
	if (BarMeterBL_Bottom < 0) BarMeterBL_Bottom = 0;

	BarMeterBL_Top = (int)(short)GetMyRegLong("BarMeter", "BarMeterBL_Top", 0);
	if (BarMeterBL_Top < 0) BarMeterBL_Top = 0;


	BarMeterBL_Threshold_High = (int)(short)GetMyRegLong("BarMeter", "BarMeterBL_Threshold_High", 50);
	if (BarMeterBL_Threshold_High < 0) BarMeterBL_Threshold_High = 0;
	if (BarMeterBL_Threshold_High > 101) BarMeterBL_Threshold_High = 101;

	BarMeterBL_Threshold_Mid = (int)(short)GetMyRegLong("BarMeter", "BarMeterBL_Threshold_Mid", 20);
	if (BarMeterBL_Threshold_Mid < 0) BarMeterBL_Threshold_Mid = 0;
	if (BarMeterBL_Threshold_Mid > 101) BarMeterBL_Threshold_Mid = 101;



	b_UseBarMeterCU = GetMyRegLong("BarMeter", "UseBarMeterCU", 0);

	ColorBarMeterCU_High = (COLORREF)GetMyRegColor("BarMeter", "ColorBarMeterCU_High", RGB(255, 0, 0));

	ColorBarMeterCU_Mid = (COLORREF)GetMyRegColor("BarMeter", "ColorBarMeterCU_Mid", RGB(255, 255, 0));

	ColorBarMeterCU_Low = (COLORREF)GetMyRegColor("BarMeter", "ColorBarMeterCU_Low", RGB(0, 255, 0));


	BarMeterCU_Right = (int)(short)GetMyRegLong("BarMeter", "BarMeterCU_Right", 170);

	BarMeterWidth = (int)(short)GetMyRegLong("BarMeter", "BarMeterCU_Width", 5);
	if (BarMeterWidth <= 0) BarMeterWidth = 5;
	BarMeterCU_Left = BarMeterCU_Right + BarMeterWidth;

	BarMeterCU_Bottom = (int)(short)GetMyRegLong("BarMeter", "BarMeterCU_Bottom", 0);
	if (BarMeterCU_Bottom < 0) BarMeterCU_Bottom = 0;

	BarMeterCU_Top = (int)(short)GetMyRegLong("BarMeter", "BarMeterCU_Top", 0);
	if (BarMeterCU_Top < 0) BarMeterCU_Top = 0;


	BarMeterCU_Threshold_High = (int)(short)GetMyRegLong("BarMeter", "BarMeterCU_Threshold_High", 70);
	if (BarMeterCU_Threshold_High < 0) BarMeterCU_Threshold_High = 0;
	if (BarMeterCU_Threshold_High > 101) BarMeterCU_Threshold_High = 101;

	BarMeterCU_Threshold_Mid = (int)(short)GetMyRegLong("BarMeter", "BarMeterCU_Threshold_Mid", 50);
	if (BarMeterCU_Threshold_Mid < 0) BarMeterCU_Threshold_Mid = 0;
	if (BarMeterCU_Threshold_Mid > 101) BarMeterCU_Threshold_Mid = 101;




	b_UseBarMeterGU = GetMyRegLong("BarMeter", "UseBarMeterGU", 0);

	BarMeterGU_Right = (int)(short)GetMyRegLong("BarMeter", "BarMeterGU_Right", 175);

	BarMeterWidth = (int)(short)GetMyRegLong("BarMeter", "BarMeterCU_Width", 5);
	BarMeterGU_Left = BarMeterGU_Right + BarMeterWidth;

	BarMeterGU_Bottom = (int)(short)GetMyRegLong("BarMeter", "BarMeterGU_Bottom", 0);
	if (BarMeterGU_Bottom < 0) BarMeterGU_Bottom = 0;

	BarMeterGU_Top = (int)(short)GetMyRegLong("BarMeter", "BarMeterGU_Top", 0);
	if (BarMeterGU_Top < 0) BarMeterGU_Top = 0;


	ColorBarMeterGPU = (COLORREF)GetMyRegColor("BarMeter", "ColorBarMeterGPU", ColorGPUGraph);








	b_UseBarMeterCore = GetMyRegLong("BarMeter", "UseBarMeterCore", 0);

	NumberBarMeterCore = (int)(short)GetMyRegLong("BarMeter", "NumberBarMeterCore", 8);
	if (NumberBarMeterCore < 0)
	{
		NumberBarMeterCore = 0;
		b_UseBarMeterCore = FALSE;
	}


	ColorBarMeterCore_High = (COLORREF)GetMyRegColor("BarMeter", "ColorBarMeterCore_High", RGB(255, 0, 0));

	ColorBarMeterCore_Mid = (COLORREF)GetMyRegColor("BarMeter", "ColorBarMeterCore_Mid", RGB(255, 255, 0));

	ColorBarMeterCore_Low = (COLORREF)GetMyRegColor("BarMeter", "ColorBarMeterCore_Low", RGB(0, 255, 0));



	BarMeterWidth = (int)(short)GetMyRegLong("BarMeter", "BarMeterCore_Width", 5);
	BarMeterSpacing = (int)(short)GetMyRegLong("BarMeter", "BarMeterCore_Spacing", 2);
	BarMeterCore_Left = (int)(short)GetMyRegLong("BarMeter", "BarMeterCore_Left", 0);

	if (BarMeterWidth <= 0) BarMeterWidth = BarMeterCU_Left - BarMeterCU_Right;
	if (BarMeterSpacing < 0) BarMeterSpacing = 0;
	
	if (BarMeterCore_Left == 0)
	{
		BarMeterCore_Left = BarMeterCU_Right - BarMeterSpacing;
	}
	BarMeterCore_Right = BarMeterCore_Left - BarMeterWidth;
	BarMeterCore_Pitch = BarMeterWidth + BarMeterSpacing;

	BarMeterCore_Bottom = BarMeterCU_Bottom;
	BarMeterCore_Top = BarMeterCU_Top;







	b_UseBarMeterNet = GetMyRegLong("BarMeter", "UseBarMeterNet", 0);

	b_BarMeterNet_LogGraph = GetMyRegLong("BarMeter", "BarMeterNet_LogGraph", 0);

	ColorBarMeterNet_Send = (COLORREF)GetMyRegColor("BarMeter", "ColorBarMeterNet_Send", ColSend);


	ColorBarMeterNet_Recv = (COLORREF)GetMyRegColor("BarMeter", "ColorBarMeterNet_Recv", ColRecv);

	BarMeterNetRecv_Right = (int)(short)GetMyRegLong("BarMeter", "BarMeterNetRecv_Right", 300);


	BarMeterNetRecv_Bottom = (int)(short)GetMyRegLong("BarMeter", "BarMeterNetRecv_Bottom", 0);
	if (BarMeterNetRecv_Bottom < 0) BarMeterNetRecv_Bottom = 0;

	BarMeterNetSend_Right = (int)(short)GetMyRegLong("BarMeter", "BarMeterNetSend_Right", 310);


	BarMeterNetSend_Bottom = (int)(short)GetMyRegLong("BarMeter", "BarMeterNetSend_Bottom", 0);
	if (BarMeterNetSend_Bottom < 0) BarMeterNetSend_Bottom = 0;

	BarMeterWidth = (int)(short)GetMyRegLong("BarMeter", "BarMeterNet_Width", 5);
	if (BarMeterWidth <= 0) BarMeterWidth = 5;
	BarMeterNetRecv_Left = BarMeterNetRecv_Right + BarMeterWidth;
	BarMeterNetSend_Left = BarMeterNetSend_Right + BarMeterWidth;

	BarMeterNetRecv_Top = (int)(short)GetMyRegLong("BarMeter", "BarMeterNetRecv_Top", 0);
	if (BarMeterNetRecv_Top < 0) BarMeterNetRecv_Top = 0;


	BarMeterNetSend_Top = (int)(short)GetMyRegLong("BarMeter", "BarMeterNetSend_Top", 0);
	if (BarMeterNetSend_Top < 0) BarMeterNetSend_Top = 0;

	SetMyRegLong("Status_DoNotEdit", "BatteryLifeAvailable", 1);

	NetMIX_Length = GetMyRegLong("ETC", "NetMIX_Length", 10);
	if (!b_MinimalMode) SetMyRegLong("ETC", "NetMIX_Length", NetMIX_Length);

	SSID_AP_Length = GetMyRegLong("ETC", "SSID_AP_Length", 10);
	if (!b_MinimalMode) SetMyRegLong("ETC", "SSID_AP_Length", SSID_AP_Length);

	//ExtTXT_Length = GetMyRegLong("ETC", "ExtTXT_Length", 10);
	//SetMyRegLong("ETC", "ExtTXT_Length", ExtTXT_Length);


	//for (i = 0; i < ExtTXT_Length; i++) {
	//	ExtTXT_String[i] = ' ';
	//}
	//ExtTXT_String[ExtTXT_Length] = '\0';

	strAdditionalMountPath[10][64];

	for (i = 0; i < 10; i++) {
		sprintf(strTemp, "AdditionalMountPath%1d", i);
		GetMyRegStr("ETC", strTemp, strAdditionalMountPath[i], 64, "");
	}
	if (FAILED(fcl_reload())) fcl_reset();



	AdjustThreshold = (int)(short)GetMyRegLong(NULL, "AdjustThreshold", 200);
	if (AdjustThreshold < 100) AdjustThreshold = 100;
	if (AdjustThreshold > 500) AdjustThreshold = 500;
	SetMyRegLong(NULL, "AdjustThreshold", AdjustThreshold);


	TimerCountForSec = (int)(short)GetMyRegLong("Status_DoNotEdit", "TimerCountForSec", 1000);
	if (AdjustThreshold > 400) TimerCountForSec = 1000;
	else if (TimerCountForSec > 1030) TimerCountForSec = 1030;
	else if (TimerCountForSec < 970) TimerCountForSec = 970;
	SetMyRegLong("Status_DoNotEdit", "TimerCountForSec", TimerCountForSec);


	adjustWin11TrayCutPosition = (int)(short)GetMyRegLong("Win11", "AdjustCutTray", 0);
	SetMyRegLong("Win11", "AdjustCutTray", adjustWin11TrayCutPosition);

	adjustWin11ClockWidth = (int)(short)GetMyRegLong("Win11", "AdjustWin11ClockWidth", 0);
	SetMyRegLong("Win11", "AdjustWin11ClockWidth", adjustWin11ClockWidth);

	adjustWin11DetectNotify = (int)(short)GetMyRegLong("Win11", "AdjustDetectNotify", 0);
	SetMyRegLong("Win11", "AdjustDetectNotify", adjustWin11DetectNotify);

	bEnableWin11NotifyIcon = FALSE;
	SetMyRegLong("Win11", "EnableWin11NotifyIcon", FALSE);

	if (bWin11Main && hwndWin11Notify) {
		bEnabledWin11Notify = TRUE;
	}
	else
	{
		bEnabledWin11Notify = FALSE;
	}

	bAdjustTrayWin11SmallTaskbar = (BOOL)GetMyRegLong("Win11", "AdjustWin11IconPosition", 1);
	//if (Win11Type == 2) {
	//	bAdjustTrayWin11SmallTaskbar = FALSE;
	//}
	SetMyRegLong("Win11", "AdjustWin11IconPosition", bAdjustTrayWin11SmallTaskbar);

	g_wuiIniValid = FALSE;
	wui_refresh(FALSE);


    {
        BOOL wasActive = b_EnableChime && !chimePaused;
        b_EnableChime = GetMyRegLong("Chime", "EnableChime", 0);
        chimeWeekdays = GetMyRegLong("Chime", "Weekdays", 127) & 127;
        chimePaused = !b_EnableChime && GetMyRegLong("Chime", "Paused", FALSE);
        if (!b_EnableChime) {
            nChime = 0;
            if (wasActive) PlaySoundW(NULL, NULL, 0);
        }
        if (chimePaused) nBlink = 0;
    }

	//intVolChime = (int)(short)GetMyRegLong("Chime", "VolChime", 100);
	//SetMyRegLong("Chime", "VolChime", intVolChime);

	intOffsetChimeSec = (int)(short)GetMyRegLong("Chime", "OffsetChimeSec", 0);

	chimeHourStart = (int)(short)GetMyRegLong("Chime", "ChimeHourStart", 0);
	if ((chimeHourStart < 0) || (chimeHourStart > 23)) chimeHourStart = 0;

	chimeHourEnd = (int)(short)GetMyRegLong("Chime", "ChimeHourEnd", 24);
	if ((chimeHourEnd < 1) || (chimeHourEnd > 24)) chimeHourEnd = 0;

	{
        /* UTF-8 INI serialization boundary; audio paths remain UTF-16. */
        char encoded[MAX_PATH * 4];
        GetMyRegStr("Chime", "ChimeWav", encoded, sizeof(encoded), "");
        if (!encoded[0] || tc_utf8_to_utf16(encoded, szChimeWav, MAX_PATH) <= 0)
            wcscpy_s(szChimeWav, MAX_PATH, L"C:\\Windows\\Media\\notify.wav");
    }

	b_EnableBlinkOnChime = GetMyRegLong("Chime", "EnableBlinkOnChime", 0);

	BlinksOnChime = (int)(short)GetMyRegLong("Chime", "BlinksOnChime", 3);

	b_EnableSecondaryChime = GetMyRegLong("Chime", "EnableSecondaryChime", 0);

	b_CuckooClock = GetMyRegLong("Chime", "CuckooClock", 0);

	intOffsetSecondaryChimeSec = (int)(short)GetMyRegLong("Chime", "OffsetSecondaryChimeSec", 1800);

	{
        /* UTF-8 INI serialization boundary; audio paths remain UTF-16. */
        char encoded[MAX_PATH * 4];
        GetMyRegStr("Chime", "SecondaryChimeWav", encoded, sizeof(encoded), "");
        if (!encoded[0] || tc_utf8_to_utf16(encoded, szSecondaryChimeWav, MAX_PATH) <= 0)
            wcscpy_s(szSecondaryChimeWav, MAX_PATH, L"C:\\Windows\\Media\\chimes.wav");
    }



	indexSelectedThermalZone = GetMyRegLong("ETC", "SelectedThermalZone", 0);


	if(bGraphTimerStart) KillTimer(hwndClockMain, IDTIMERDLL_GRAPH); bGraphTimerStart = FALSE;
	if(bGraph)
		bGraphTimerStart = SetTimer(hwndClockMain, IDTIMERDLL_GRAPH, graphInterval*1000, NULL) != 0;

	CustomFormatVarsReadSettings();
	GipRead();
	CustomFormatVarsPreloadIfEnabled();
	GipTick();

	{
		char fmt_raw[1024];

		GetMyRegStr("Format", "Format", fmt_raw, 1024, "mm/dd ddd\\n hh:nn:ss " );
		BuildMainFormatWrapped(fmt_raw, format, (int)sizeof(format), TRUE, "[tclock.c][ReadData]");
		/* Convert format[] to Wide g_formatW for W-path draw (UTF-8 first, then codepage fallback). */
		{
			extern int codepage;
			WCHAR wtmp[4096];
			if (g_formatW) { free(g_formatW); g_formatW = NULL; }
			if (tc_utf8_to_utf16(format, wtmp, (int)(sizeof(wtmp) / sizeof(wtmp[0]))) > 0) {
				int fwLen = lstrlenW(wtmp) + 1;
				g_formatW = (WCHAR*)malloc((size_t)fwLen * sizeof(WCHAR));
				if (g_formatW) lstrcpyW(g_formatW, wtmp);
			}
			if (!g_formatW) {
				/* Compatibility boundary: legacy format setting may still arrive in configured ANSI codepage. */
				int fwLen = MultiByteToWideChar((UINT)codepage, 0, format, -1, NULL, 0);
				if (fwLen > 0) {
					g_formatW = (WCHAR*)malloc((size_t)fwLen * sizeof(WCHAR));
					/* Compatibility boundary: preserve ANSI fallback decode while settings migrate to UTF-8. */
					if (g_formatW && MultiByteToWideChar((UINT)codepage, 0, format, -1, g_formatW, fwLen) <= 0) {
						free(g_formatW); g_formatW = NULL;
					}
				}
			}
			if (g_formatW) {
				char formatAnsi[sizeof(format)];
				/* Compatibility boundary: maintain ANSI mirror for legacy formatter pipeline. */
				if (tc_utf16_to_ansi((UINT)codepage, g_formatW, formatAnsi, (int)sizeof(formatAnsi)) > 0) {
					lstrcpyn(format, formatAnsi, (int)sizeof(format));
				}
			}
		}
	}

	FormatStyleLoadSettings();

	dwInfoFormat = g_formatW ? FindFormatW(g_formatW) : FindFormat(format);
	bDispSecond = (dwInfoFormat&FORMAT_SECOND)? TRUE:FALSE;
	nDispBeat = dwInfoFormat & (FORMAT_BEAT1 | FORMAT_BEAT2);

	bHour12 = GetMyRegLong("Format", "Hour12", 0);
	bHourZero = GetMyRegLong("Format", "HourZero", 0);

	GetLocalTime(&lt);
	LastTime.wDay = lt.wDay;
	b_DayChange = TRUE;

	InitFormat(&lt);      // format.c

	//iClockWidth = -1;

	InitSysInfo();


	//Start Timers
	intervalTimerAdjust = 10;		// Enable first adjustment in 3 sec, added by TTTT	
	b_InitialTimerAdjust = TRUE;	// Do not change TimerCountForSec in the  first adjustment, added by TTTT
	SetTimer(hwndClockMain, IDTIMERDLL_DLLMAIN, TimerCountForSec, NULL);
	bTimer = TRUE;
	//Following Timers will be adjusted in the first call of the timeout functions
	//if (bTimerSysInfo) KillTimer(hwndClockMain, IDTIMERDLL_SYSINFO);
	//if (bTimerCheckNetStat) KillTimer(hwndClockMain, IDTIMERDLL_CHECKNETSTAT);

	SetTimer(hwndClockMain, IDTIMERDLL_SYSINFO, TimerCountForSec + OFFSETMS_TIMER_SYSINFO, NULL);
	bTimerSysInfo = TRUE;
	bTimerAdjust_SysInfo = TRUE;
	SetTimer(hwndClockMain, IDTIMERDLL_CHECKNETSTAT, TimerCountForSec + OFFSETMS_TIMER_NETSTAT, NULL);
	bTimerCheckNetStat = TRUE;
	bTimerAdjust_NetStat = TRUE;

	CleanSettingFile();
	InterlockedDecrement(&g_depth_ReadData);

}

/* The source timer owns collection; paint and snapshot capture never call this.
   Legacy masks remain separate so provider-only polling cannot acquire an
   unrelated historical drive from the legacy scanner's accumulating array. */
static void CollectFormatSources(void)
{
    FDM_WORK work;BOOL changed;UINT flags;
    if (b_MinimalMode || b_SafeMode) fcl_reset();
    changed=fcl_pending();
    fcl_take(GetTickCount64(),&work);flags=work.due.categories;
    UpdateSysRes(bGetBattery || (flags & TCF_CATEGORY_BATTERY),
        bGetMem || (flags & TCF_CATEGORY_MEMORY),bGetNet || (flags & TCF_CATEGORY_NETWORK),
        bGetHdd,bGetCpu || (flags & TCF_CATEGORY_CPU),bGetVol || (flags & TCF_CATEGORY_VOLUME),
        bGetGpu || (flags & TCF_CATEGORY_GPU),bGetTemp || (flags & TCF_CATEGORY_TEMP));
    if (flags & TCF_CATEGORY_CONNECTION) net_poll_connection(!b_MinimalMode && !b_CompactMode);
    if (!bGetHdd && (flags & TCF_CATEGORY_SPACE)) Hdd_sweep();
    if (!bGetHdd && ((flags & TCF_CATEGORY_RATE) || changed || DiskRate_pending())) DiskRate_sweep();
    if (!b_MinimalMode) {
        if (flags & TCF_CATEGORY_CUSTOM) CustomFormatVarsDemand(work.due.customVariables);
        if (flags & TCF_CATEGORY_GIP) GipTick();
    }
    fbr_mark_collected();
}

void InitSysInfo()
{
	DWORD dwInfoFormat, dwInfoTip;

	//if(bTimerSysInfo) KillTimer(hwndClockMain, IDTIMERDLL_SYSINFO);	// deactivated by TTTT
	bDispSysInfo = bTimerSysInfo = FALSE;

	bGetBattery = bGetMem = FALSE;
	memset(&msMemory, 0, sizeof(msMemory));

	dwInfoFormat = g_formatW ? FindFormatW(g_formatW) : FindFormat(format);
	dwInfoTip = TooltipFindFormat();
	g_netDisplay = (dwInfoFormat & (FORMAT_NET | FORMAT_CONNECTION)) != 0;
	g_netEnabled = ((dwInfoFormat | dwInfoTip) & (FORMAT_NET | FORMAT_CONNECTION)) != 0;
	g_netDisplayText[0] = L'\0';

	//bGetBattery = ((dwInfoFormat | dwInfoTip) & FORMAT_BATTERY) ? TRUE : FALSE;
	//if (dwInfoFormat & FORMAT_BATTERY) bDispSysInfo = TRUE;
	//if (b_UseBarMeterBL) bGetBattery = TRUE;	//Added by TTTT 2011028

	bGetBattery = TRUE; //Modified to check battery availability as default. Modified by TTTT

	bGetMem = ((dwInfoFormat | dwInfoTip) & FORMAT_MEMORY)? TRUE:FALSE;
	if(dwInfoFormat & FORMAT_MEMORY) bDispSysInfo = TRUE;

	bGetNet = (((dwInfoFormat | dwInfoTip) & FORMAT_NET)||(bGraph&&graphMode==1))? TRUE:FALSE;
	/* Network tokens redraw only after their formatted values change. */

	bGetHdd = ((dwInfoFormat | dwInfoTip) & FORMAT_HDD)? TRUE:FALSE;
	if(dwInfoFormat & FORMAT_HDD) bDispSysInfo = TRUE;

	bGetCpu = ((dwInfoFormat | dwInfoTip) & FORMAT_CPU)? TRUE:FALSE;
	if(dwInfoFormat & FORMAT_CPU) bDispSysInfo = TRUE;
	if (b_UseBarMeterCU) bGetCpu = TRUE;	//Added by TTTT 2011028
	if (bGraph && (graphMode == 2)) bGetCpu = TRUE;

	bGetVol = ((dwInfoFormat | dwInfoTip) & FORMAT_VOL)? TRUE:FALSE;
	if(dwInfoFormat & FORMAT_VOL) bDispSysInfo = TRUE;

	bGetGpu = ((dwInfoFormat | dwInfoTip) & FORMAT_GPU) ? TRUE : FALSE;
	if (dwInfoFormat & FORMAT_GPU) bDispSysInfo = TRUE;
	if (b_UseBarMeterGU) bGetGpu = TRUE;	//Added by TTTT 2011028
	if (bGraph && bEnableGPUGraph && (graphMode == 2)) bGetGpu = TRUE;

	bGetTemp = ((dwInfoFormat | dwInfoTip) & FORMAT_TEMP) ? TRUE : FALSE;
	if (dwInfoFormat & FORMAT_TEMP) bDispSysInfo = TRUE;

	if(bGetBattery || bGetMem || bGetNet || bGetHdd || bGetCpu || bGetVol || bGetGpu||bGetTemp)
	{
		UpdateSysRes(bGetBattery, bGetMem, bGetNet, bGetHdd, bGetCpu, bGetVol, bGetGpu, bGetTemp);
	}

}

/*------------------------------------------------
　描画用メモリDCの作成
 hdcClockとhdcClock_workを作る(作り直す)
--------------------------------------------------*/
void CreateClockDC(void)
{
	//COLORREF col;
	HDC hdc;
	HWND tempHwnd;
	//int tempWidth, tempHeight;


	if (b_DebugLog)writeDebugLog_Win10("[tclock.c] CreateClockDC called", 999);


	CalcMainClockSize();

	//すでにhdcClockがある場合には、消す。
	if(hdcClock)
	{
		DeleteDC(hdcClock);
		hdcClock = NULL;
	}

	if (hdcClock_work)
	{
		DeleteDC(hdcClock_work);
		hdcClock_work = NULL;
	}

	//すでにhbm_DIBSectionが存在する場合には、クリアして消す。
	if (hbm_DIBSection) {
		DeleteObject(hbm_DIBSection);
		hbm_DIBSection = NULL;
	}

	if (hbm_DIBSection_work) {
		DeleteObject(hbm_DIBSection_work);
		hbm_DIBSection_work = NULL;
	}



	tempHwnd = hwndClockMain;

	hdc = GetDC(tempHwnd);

	hdcClock = CreateCompatibleDC(hdc);
	if(!hdcClock)	//失敗した場合は諦める…起こらないはず。
	{
		if (b_DebugLog)writeDebugLog_Win10("[tclock.c][CreateClockDC] Failed to create hdcClock!", 999);
		ReleaseDC(tempHwnd, hdc);
		return;
	}

	hdcClock_work = CreateCompatibleDC(hdcClock);
	if (!hdcClock_work)
	{
		ReleaseDC(tempHwnd, hdc);
		return;
	}	

	static BITMAPINFO bmi = { { sizeof(BITMAPINFO),0,0,1,32,BI_RGB }, };
	bmi.bmiHeader.biWidth = widthMainClockFrame;
	bmi.bmiHeader.biHeight = heightMainClockFrame;
	bmi_MainClock = bmi;

	hbm_DIBSection = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, (void**)&m_color_start, NULL, 0);
	m_color_end = m_color_start + (widthMainClockFrame * heightMainClockFrame);
	SelectObject(hdcClock, hbm_DIBSection);

	hbm_DIBSection_work = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, (void**)&m_color_work_start, NULL, 0);
	m_color_work_end = m_color_work_start + (widthMainClockFrame * heightMainClockFrame);
	SelectObject(hdcClock_work, hbm_DIBSection_work);



	SetTClockFont();

	if (nTextPos == 1)
		SetTextAlign(hdcClock, TA_LEFT | TA_TOP);
	else if (nTextPos == 2)
		SetTextAlign(hdcClock, TA_RIGHT | TA_TOP);
	else
		SetTextAlign(hdcClock, TA_CENTER | TA_TOP);

	SetBkMode(hdcClock, TRANSPARENT);





	if (nTextPos == 1)
		SetTextAlign(hdcClock_work, TA_LEFT | TA_TOP);
	else if (nTextPos == 2)
		SetTextAlign(hdcClock_work, TA_RIGHT | TA_TOP);
	else
		SetTextAlign(hdcClock_work, TA_CENTER | TA_TOP);

	SetBkMode(hdcClock_work, TRANSPARENT);


	ReleaseDC(tempHwnd, hdc);
}



/*------------------------------------------------
   get date/time and beat to display
--------------------------------------------------*/
void GetDisplayTime(SYSTEMTIME* pt, int* beat100)
{
	FILETIME ft, lft;
	SYSTEMTIME lt;
	DWORDLONG tempDWL;

	GetSystemTimeAsFileTime(&ft);

	tempDWL = ((ULONGLONG)ft.dwHighDateTime << 32) + ft.dwLowDateTime;
	tempDWL += (offsetClockMS * 10000);


	ft.dwLowDateTime = (DWORD)tempDWL;
	ft.dwHighDateTime = (DWORD)(tempDWL >> 32);

	if(beat100)
	{
		DWORDLONG dl;
		SYSTEMTIME st;
		int sec;

		dl = *(DWORDLONG*)&ft + 36000000000;
		FileTimeToSystemTime((FILETIME*)&dl, &st);

		sec = st.wHour * 3600 + st.wMinute * 60 + st.wSecond;
		*beat100 = (sec * 1000) / 864;
	}

	FileTimeToLocalFileTime(&ft, &lft);
	FileTimeToSystemTime(&lft, &lt);
	memcpy(pt, &lt, sizeof(lt));
}

BOOL WINAPI FormatDisplayTextW(const WCHAR* fmt,const SYSTEMTIME* time,WCHAR* output,int capacity)
{
    char raw[LED_FORMAT_MAX*4+1],wrapped[LED_FORMAT_MAX*8+16],info[1024] = {0};
    WCHAR wrappedW[LED_FORMAT_MAX*8+16],result[LED_TEXT_MAX+2] = {0};
    SYSTEMTIME local,utc;
    DWORD infoFlags;
    int beat100;
    if(!fmt || !time || !output || capacity<1)return FALSE;
    output[0]=0;
    if(lstrlenW(fmt)>LED_FORMAT_MAX)return FALSE;
    // Text-only UTF-8 bridge to the existing clock-format wrapper; paths remain UTF-16.
    if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,fmt,-1,raw,sizeof(raw),NULL,NULL))return FALSE;
    BuildMainFormatWrapped(raw,wrapped,sizeof(wrapped),FALSE,"[LED format]");
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,wrapped,-1,wrappedW,_countof(wrappedW)))return FALSE;
    infoFlags=FindFormatW(wrappedW);
    if(infoFlags & (FORMAT_NET|FORMAT_CONNECTION))net_poll_connection(!b_MinimalMode && !b_CompactMode);
    if(infoFlags & (FORMAT_BATTERY|FORMAT_MEMORY|FORMAT_NET|FORMAT_HDD|FORMAT_CPU|FORMAT_VOL|FORMAT_GPU|FORMAT_TEMP))
        UpdateSysRes((infoFlags&FORMAT_BATTERY)!=0,(infoFlags&FORMAT_MEMORY)!=0,(infoFlags&FORMAT_NET)!=0,
            (infoFlags&FORMAT_HDD)!=0,(infoFlags&FORMAT_CPU)!=0,(infoFlags&FORMAT_VOL)!=0,
            (infoFlags&FORMAT_GPU)!=0,(infoFlags&FORMAT_TEMP)!=0);
    local=*time;utc=local;
    TzSpecificLocalTimeToSystemTime(NULL,&local,&utc);
    beat100=(((utc.wHour*3600+utc.wMinute*60+utc.wSecond+3600)%86400)*1000)/864;
    bHour12=GetMyRegLong("Format","Hour12",0);
    bHourZero=GetMyRegLong("Format","HourZero",0);
    InitFormat(&local);
    MakeFormatW(result,_countof(result),info,&local,beat100,wrappedW);
    if(lstrlenW(result)>LED_TEXT_MAX || lstrlenW(result)>=capacity)return FALSE;
    lstrcpyW(output,result);return TRUE;
}

BOOL WINAPI FormatMenuLabel_Win11(const char* fmt, char* out, int outBytes)
{
	SYSTEMTIME t;
	int beat100 = 0;
	char info[1024];
	char tmp[1024];
	WCHAR tmpW[1024];
	WCHAR outW[1024];
	DWORD dwInfo = 0;

	if (!fmt || !fmt[0] || !out || outBytes <= 0) {
		return FALSE;
	}
	out[0] = '\0';
	tmp[0] = '\0';
	info[0] = '\0';
	tmpW[0] = L'\0';
	outW[0] = L'\0';

	BuildMainFormatWrapped(fmt, tmp, (int)sizeof(tmp), FALSE, "[tclock.c][FormatMenuLabel]");
	if (tc_utf8_to_utf16(tmp, tmpW, (int)(sizeof(tmpW) / sizeof(tmpW[0]))) <= 0) {
		return FALSE;
	}

	dwInfo = FindFormatW(tmpW);
	if (dwInfo & (FORMAT_NET | FORMAT_CONNECTION)) net_poll_connection(!b_MinimalMode && !b_CompactMode);
	if (dwInfo & (FORMAT_BATTERY | FORMAT_MEMORY | FORMAT_NET | FORMAT_HDD | FORMAT_CPU | FORMAT_VOL | FORMAT_GPU | FORMAT_TEMP)) {
		UpdateSysRes(
			(dwInfo & FORMAT_BATTERY) ? TRUE : FALSE,
			(dwInfo & FORMAT_MEMORY) ? TRUE : FALSE,
			(dwInfo & FORMAT_NET) ? TRUE : FALSE,
			(dwInfo & FORMAT_HDD) ? TRUE : FALSE,
			(dwInfo & FORMAT_CPU) ? TRUE : FALSE,
			(dwInfo & FORMAT_VOL) ? TRUE : FALSE,
			(dwInfo & FORMAT_GPU) ? TRUE : FALSE,
			(dwInfo & FORMAT_TEMP) ? TRUE : FALSE
		);
	}

	GetDisplayTime(&t, &beat100);
	InitFormat(&t);
	MakeFormatW(outW, (int)(sizeof(outW) / sizeof(outW[0])), info, &t, beat100, tmpW);
	if (tc_utf16_to_utf8(outW, out, outBytes) <= 0) {
		out[0] = '\0';
	}
	return out[0] ? TRUE : FALSE;
}


void PlayChime(BOOL secondary)
{
    LPCWSTR path = secondary ? szSecondaryChimeWav : szChimeWav;
    DWORD attributes = GetFileAttributesW(path);
    if (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY))
        PlaySoundW(path, NULL, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
}

/*------------------------------------------------
　WM_TIMER の処理 New Version for TClock-Win10
 --------------------------------------------------*/
static BOOL clk_update_network(SYSTEMTIME* time, int beat100)
{
	WCHAR text[4096];
	/* The bridge redraws every tick and formats on the exe side. */
	if (!g_netDisplay || !g_formatW || fbr_active()) return FALSE;
	FormatNetworkTextW(text, _countof(text), time, beat100, g_formatW, &g_formatStyleRules);
	if (lstrcmpW(text, g_netDisplayText) == 0) return FALSE;
	lstrcpynW(g_netDisplayText, text, _countof(g_netDisplayText));
	return TRUE;
}

/* The two clock areas use different taskbar layouts, so a change of the Windows clock
   setting goes through the normal TClock restart once it has lasted three ticks. */
static void wui_watch_clock(void)
{
	if (!g_nativeModWanted || g_nativeClockEnabled < 0 ||
		(w11_is_clock_enabled() ? 1 : 0) == g_nativeClockEnabled) {
		g_nativeChangeTicks = 0;
		return;
	}
	if (++g_nativeChangeTicks != 3) return;
	WriteNormalLog_DLL("[Info] The Windows clock setting changed. Restarting TClock to switch the clock area.");
	PostMessageW(hwndClockMain, WM_COMMAND, IDC_RESTART, 0);
}

void OnTimer_Win10(void)
{
	BOOL bRedraw;
	SYSTEMTIME t;
	int beat100 = 0;
	//HDC hdc;

	wui_watch_clock();


	//if (bWin11Main && (Win11Type == 2)) {
	//	if (b_ShowingTClockBarWin11_backup) {
	//		if (b_DebugLog)writeDebugLog_Win10("[tclock.c][OnTimer_Win10] ReturnToOriginalTaskBar missed. So call it from OnTimer_Win10.", 999);
	//		MoveWin11ContentBridge(2);
	//		b_ShowingTClockBarWin11_backup = 0;
	//	}
	//	else {
	//		b_ShowingTClockBarWin11_backup = b_ShowingTClockBarWin11;
	//	}
	//}






	GetDisplayTime(&t, nDispBeat ? (&beat100) : NULL);
	if (g_netEnabled || (!b_MinimalMode && !b_CompactMode))
		net_poll_connection(!b_MinimalMode && !b_CompactMode);
	if (!b_MinimalMode) {
		CustomFormatVarsTick();
		GipTick();
	}
    if(ext_is_active() && g_extOptions.mode==EXT_MODE_LED && !g_ledOptions.columns) {
        int columns=led_get_columns(g_ledContext,&t);
        if(g_ledLayoutColumns && columns!=g_ledLayoutColumns && !g_formatStyleResizePending &&
            PostMessageW(hwndClockMain,CLOCKM_UPDATE_EXTTEXT,0,0))g_formatStyleResizePending=TRUE;
        g_ledLayoutColumns=columns;
    }

	if (b_DebugLog)
	{
		if (t.wMilliseconds < 500) writeDebugLog_Win10("[tclock.c] OnTimer_Win10 called. Delay(ms) = ", t.wMilliseconds);
		else writeDebugLog_Win10("[tclock.c] OnTimer_Win10 called. Delay(ms) = -", (1000 - t.wMilliseconds));
	}

	intervalTimerAdjust++;


	if (t.wMilliseconds > AdjustThreshold && intervalTimerAdjust > 9) // suppress multiple adjust in short time
	{
		int ms_adjust;

		if (t.wMilliseconds < 500) ms_adjust = 1025 - t.wMilliseconds;
		else ms_adjust = 2025 - t.wMilliseconds;
		
		if (!b_InitialTimerAdjust)	//Do not change TimerCountForSec in the initial adjust.
		{
			if (t.wMilliseconds < 500)
			{
				TimerCountForSec--;
			}
			else
			{
				TimerCountForSec++;
			}
		}

		if (AdjustThreshold > 400) TimerCountForSec = 1000;
		else if (TimerCountForSec > 1030) TimerCountForSec = 1030;
		else if (TimerCountForSec < 970) TimerCountForSec = 970;


		KillTimer(hwndClockMain, IDTIMERDLL_DLLMAIN);
		SetTimer(hwndClockMain, IDTIMERDLL_DLLMAIN, ms_adjust, NULL);
		bTimerDLLMainAdjust = TRUE;
		b_FlagTimerAdjust = TRUE;

		SetMyRegLong("Status_DoNotEdit", "TimerCountForSec", TimerCountForSec);

		if (b_MinimalMode) {
			if (bTimerSysInfo) {
				SetTimer(hwndClockMain, IDTIMERDLL_SYSINFO, ms_adjust + OFFSETMS_TIMER_SYSINFO, NULL);
				bTimerAdjust_SysInfo = TRUE;
			}
			bTimerAdjust_NetStat = FALSE;
		}
		else {
			SetTimer(hwndClockMain, IDTIMERDLL_SYSINFO, ms_adjust + OFFSETMS_TIMER_SYSINFO, NULL);
			bTimerAdjust_SysInfo = TRUE;
			SetTimer(hwndClockMain, IDTIMERDLL_CHECKNETSTAT, ms_adjust + OFFSETMS_TIMER_NETSTAT, NULL);
			bTimerAdjust_NetStat = TRUE;
		}

		if (b_DebugLog)
		{
			writeDebugLog_Win10("[OnTimer_Win10] IDTIMERDLL_DLLMAIN adjusted with TimerCountForSec =", TimerCountForSec);
			if (b_InitialTimerAdjust) writeDebugLog_Win10("[OnTimer_Win10] Startup Timer adjustment was performed.", 999);
				else writeDebugLog_Win10("[OnTimer_Win10] Seconds after the last Timer adjustment =", intervalTimerAdjust);
		}

		intervalTimerAdjust = 0;

	}
	else if (bTimerDLLMainAdjust)
	{
		KillTimer(hwndClockMain, IDTIMERDLL_DLLMAIN);
		bTimerDLLMainAdjust = FALSE;
		SetTimer(hwndClockMain, IDTIMERDLL_DLLMAIN, TimerCountForSec, NULL);
	}

	b_InitialTimerAdjust = FALSE;










	bRedraw = clk_update_network(&t, beat100);

	if (ext_is_active() && ((g_extOptions.mode != EXT_MODE_FLIP && g_extOptions.mode != EXT_MODE_NIXIE) || g_extOptions.seconds) &&
        LastTime.wSecond != t.wSecond) bRedraw = TRUE;
	/* A render provider draws from each second's text; the draw publishes its request. */
	else if (rrt_active()) {
		if (fbr_active()) fbr_tick(&t, beat100, g_formatW);
		bRedraw = TRUE;
	}
	/* The bridge draws on frame arrival; the tick only publishes unless the built-in text is shown. */
	else if (fbr_active()) bRedraw = fbr_tick(&t, beat100, g_formatW) || bRedraw;
	else if (bDispSecond) bRedraw = TRUE;
	else if (nDispBeat == FORMAT_BEAT1 && beatLast != (beat100 / 100)) bRedraw = TRUE;
	else if (nDispBeat == FORMAT_BEAT2 && beatLast != beat100) bRedraw = TRUE;
	else if (bDispSysInfo) bRedraw = TRUE;
	else if (LastTime.wHour != (int)t.wHour
		|| LastTime.wMinute != (int)t.wMinute) bRedraw = TRUE;
	else if (bGraphRedraw)
	{
		bGraphRedraw = FALSE;
		bRedraw = TRUE;
	}

	if (LastTime.wDay != t.wDay || LastTime.wMonth != t.wMonth ||
		LastTime.wYear != t.wYear)
	{
		InitFormat(&t); // format.c
		GetTimeZoneBias_Win10();
		b_DayChange = TRUE;
	}



	if (nBlink > 0) {
		nBlink--;
		bRedraw = TRUE;
	}

    /* A selected chime provider's current plan replaces the whole decision below. */
    if (ccr_tick(&t, chimePaused, &bRedraw)) {
        nChime = 0; /* Built-in strikes left at a handover are not replayed later. */
    }
    /* Filter the actual playback day, including offsets across midnight.
       Keep the legacy hour gates and primary-over-secondary precedence. */
    else if (chimePaused || !chm_allows_day(chimeWeekdays, t.wDayOfWeek)) {
        nChime = 0;
    } else {
        int seconds = t.wMinute * 60 + t.wSecond;
        BOOL primaryTick = (3600 + seconds - intOffsetChimeSec) % 3600 == 0;
        if (primaryTick) {
            if (b_EnableChime && chm_matches(t.wHour, seconds, intOffsetChimeSec,
                    chimeHourStart, chimeHourEnd, FALSE)) {
                int target = chm_target_hour(t.wHour, intOffsetChimeSec);
                nChime = b_CuckooClock ? (target + 11) % 12 + 1 : 1;
                if (b_DebugLog) writeDebugLog_Win10("[tclock.c] built-in chime decision, strikes", nChime);
            }
            /* Legacy blink-only and outside-audio-hours behavior is preserved.
               The new explicit pause flag suspends it without deleting settings. */
            if (b_EnableBlinkOnChime) {
                nBlink = BlinksOnChime * 2;
                bRedraw = TRUE;
            }
        } else if (b_EnableChime && b_EnableSecondaryChime &&
                   chm_matches(t.wHour, seconds, intOffsetSecondaryChimeSec,
                       chimeHourStart, chimeHourEnd, TRUE)) {
            if (b_DebugLog) writeDebugLog_Win10("[tclock.c] built-in secondary chime decision", 1);
            PlayChime(TRUE);
        }
        if (!b_EnableChime) nChime = 0;
        if (nChime > 0) {
            PlayChime(FALSE);
            --nChime;
        }
    }

	memcpy(&LastTime, &t, sizeof(t));

	if (nDispBeat == FORMAT_BEAT1) beatLast = beat100 / 100;
	else if (nDispBeat == FORMAT_BEAT2) beatLast = beat100;



	if (bRedraw)
	{
		RedrawTClock();
	}

	//Ver 4.1以降はOnTimer_Win10から行うこととする。
	if (!b_MinimalMode && bEnableTooltip) TooltipOnTimer(hwndClockMain, b_DayChange);

	//Ver4.0.4現在、exemainにおけるOnTimerZombieCheck2と二重チェックになっているのでいずれ整理が必要
	//しかもこちらの仕組みは停止動作等は実装されていない。
	SendStatusDLL2Main();	

	b_DayChange = FALSE;	//日付更新処理は1回だけ


	if (b_DebugLog) writeDebugLog_Win10("[tclock.c] OnTimer_Win10 finished.", 999);

}

/*------------------------------------------------
　DLLの動作状態をMainに送信 by TTTT
 --------------------------------------------------*/
void SendStatusDLL2Main(void)
{
	WPARAM tempwParam = 0;

	if (IsWindow(hwndTClockExeMain))
		PostMessage(hwndTClockExeMain, CLOCKM_DLLALIVE, tempwParam, 0);
}

void OnTimerUpperTaskbar(void)
{
	RECT rectTaskbar, rectWnd, rectClient;
	HWND hActiveWnd;
  


	if (!hwndTaskBarMain) return;
	if (!GetWindowRect(hwndTaskBarMain, &rectTaskbar)) return;

	hActiveWnd = GetForegroundWindow();
	if (!GetWindowRect(hActiveWnd, &rectWnd)) return;
	if (rectWnd.top == rectWnd.bottom) return;
	if (rectWnd.left == rectWnd.right) return;
	if (IsZoomed(hActiveWnd)
	 || !IsWindowVisible(hActiveWnd)
	 || (rectWnd.bottom-rectWnd.top) >= GetSystemMetrics(SM_CYFULLSCREEN)
	 || (rectWnd.right-rectWnd.left) >= GetSystemMetrics(SM_CXFULLSCREEN))
		return;
	//「デスクトップの表示」で最小化されたウィンドウを復元したときに
	//ウィンドウ位置がおかしくなる問題回避
	if (!GetClientRect(hActiveWnd, &rectClient)) return;
	if (rectClient.right == 0 && rectClient.bottom == 0) return;

	if (rectTaskbar.bottom <= (GetSystemMetrics(SM_CYSCREEN)/2))
	{
		//上タスクバー
		if (rectWnd.top < rectTaskbar.bottom)
		{
			MoveWindow(hActiveWnd, rectWnd.left, rectTaskbar.bottom,
				rectWnd.right-rectWnd.left, rectWnd.bottom-rectWnd.top, TRUE);
		}
	}
	else
	if (rectTaskbar.right <= (GetSystemMetrics(SM_CXSCREEN)/2))
	{
		//左タスクバー
		if (rectWnd.left < rectTaskbar.right)
		{
			MoveWindow(hActiveWnd, rectTaskbar.right, rectWnd.top,
				rectWnd.right-rectWnd.left, rectWnd.bottom-rectWnd.top, TRUE);
		}
	}
	else
	if (rectTaskbar.left >= (GetSystemMetrics(SM_CXSCREEN)/2))
	{
		//右タスクバー
		if (rectWnd.right > rectTaskbar.left)
		{
			MoveWindow(hActiveWnd, rectTaskbar.left-(rectWnd.right-rectWnd.left) , rectWnd.top,
				rectWnd.right-rectWnd.left, rectWnd.bottom-rectWnd.top, TRUE);
		}
	}
	else
	{
		//下タスクバー
		if (rectWnd.bottom > rectTaskbar.top)
		{
			MoveWindow(hActiveWnd, rectWnd.left, rectTaskbar.top-(rectWnd.bottom-rectWnd.top),
				rectWnd.right-rectWnd.left, rectWnd.bottom-rectWnd.top, TRUE);
		}
	}
}

/*------------------------------------------------
　時計の描画 (2.5.0.2以降では使われてない。
--------------------------------------------------*/
void DrawClock(HWND hwnd, HDC hdc)
{
	UNREFERENCED_PARAMETER(hwnd);
	if (b_DebugLog)writeDebugLog_Win10("[tclock.c] DrawClock called.", 999);
	SYSTEMTIME t;
	int beat100 = 0;

	GetDisplayTime(&t, nDispBeat?(&beat100):NULL);
	DrawClockSub(hdc, &t, beat100);
	DrawClockFocusRect(hdc);
}

void DrawClock_New(HDC hdc, BOOL b_forceUpdateWin11Notify)
{
	if (b_DebugLog)writeDebugLog_Win10("[tclock.c] DrawClock_New called.", 999);

	SYSTEMTIME t;
	int beat100 = 0;

	wui_refresh(hdcClock != NULL);

	//if (bWin11Main && (Win11Type == 2)) {
	//	GetTaskbarColor_Win11Type2(TRUE);
	//}

	//ここでWin11 Notificationも描画する。
	//先にNotificationを書く。Win11Type==2において通知更新があった場合にメインクロック描画より先にoriginalColorTaskbar_ForWin11Notifyが更新される。
	if (bEnabledWin11Notify) DrawWin11Notify(b_forceUpdateWin11Notify);

	if (hdcClock) {
		GetDisplayTime(&t, nDispBeat ? (&beat100) : NULL);
		wui_draw_main(hdc, &t, beat100);
		//		DrawClockFocusRect(hdc);
		if (b_DebugLog)writeDebugLog_Win10("[tclock.c][DrawClock_New] Drawing completed.", 999);
	}
	else {
		if (b_DebugLog)writeDebugLog_Win10("[tclock.c][DrawClock_New] Draw was canceled because of No hdcClodk.", 999);
	}

}

static POINT ptMinHand[15] = {
	{  9,  1 },	//  0
	{ 10,  1 },	//  1
	{ 11,  2 },	//  2
	{ 12,  2 }, //  3
	{ 12,  3 }, //  4
	{ 13,  3 }, //  5
	{ 13,  3 }, //  6
	{ 14,  4 }, //  7
	{ 14,  4 }, //  8
	{ 15,  5 }, //  9
	{ 15,  5 }, // 10
	{ 16,  6 }, // 11
	{ 16,  6 }, // 12
	{ 17,  7 }, // 13
	{ 17,  8 }  // 14
};

static POINT ptHourHand[15] = {
	{  9,  1 },	//  0
	{ 10,  1 },	//  1
	{ 11,  2 },	//  2
	{ 12,  2 }, //  3
	{ 12,  3 }, //  4
	{ 13,  3 }, //  5
	{ 13,  3 }, //  6
	{ 14,  4 }, //  7
	{ 14,  4 }, //  8
	{ 15,  5 }, //  9
	{ 15,  5 }, // 10
	{ 16,  6 }, // 11
	{ 16,  6 }, // 12
	{ 17,  7 }, // 13
	{ 17,  8 }  // 14
};

static double ctbl[15] = {
	0.000000,
	0.104528,
	0.207912,
	0.309017,
	0.406737,
	0.500000,
	0.587785,
	0.669131,
	0.743145,
	0.809017,
	0.866025,
	0.913545,
	0.951057,
	0.978148,
	0.994522
};

static double stbl[15] = {
	0.000000,
	0.994522,
	0.978148,
	0.951057,
	0.913545,
	0.866025,
	0.809017,
	0.743145,
	0.669131,
	0.587785,
	0.500000,
	0.406737,
	0.309017,
	0.207912,
	0.104528
};

static void GetHnadLinePos(WORD index, WORD sector, POINT tbl[], POINT pos[], int dx, int dy)
{
	int cx, cy;
	int sx, sy;
	int x, y;

	x = tbl[index].x;
	y = tbl[index].y;
	cx = (sizeAClock.cx / 2);
	cy = (sizeAClock.cy / 2);
	sx = x;
	sy = y;
	switch (sector) {
	case 0:
		sx = x;
		sy = y;
		//cy += 1;
		break;
	case 1:
		sx = (sizeAClock.cx) - y;
		sy = x;
		//cx -= 1;
		break;
	case 2:
		sx = (sizeAClock.cx) - x;
		sy = (sizeAClock.cy)- y;
		//cy -= 1;
		break;
	case 3:
		sx = y;
		sy = (sizeAClock.cy) - x;
		//cx += 1;
		break;
	}
	pos[0].x = cx + dx;
	pos[0].y = cy + dy;
	pos[1].x = sx + dx;
	pos[1].y = sy + dy;
}

//ビットマップヘッダーのチェック
static BOOL CheckBitmapHeader(LPBYTE top, DWORD dwFileSize)
{
	LPBITMAPFILEHEADER lpbmfh;
	LPBITMAPINFOHEADER lpbmih;
	LPBYTE			  lpOffBits;
	RGBQUAD			 *lprgb;

	if (dwFileSize <= sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)) {
		// サイズ異常
		return FALSE;
	}

	lpbmfh = (BITMAPFILEHEADER *)top;
	if (lpbmfh->bfType != 0x4D42) { // BM
		//ヘッダー異常
		return FALSE;
	}
	if (lpbmfh->bfSize <= sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)) {
		// サイズ異常
		return FALSE;
	}
	lpOffBits = (LPBYTE)(top + lpbmfh->bfOffBits);
	lpbmih = (BITMAPINFOHEADER *)(top + sizeof(BITMAPFILEHEADER));
	lprgb = (RGBQUAD *)(lpbmih + sizeof(BITMAPINFOHEADER));

	if (lpbmih->biSize != sizeof(BITMAPINFOHEADER)) {
		// ビットマップインフォヘッダーサイズ異常
		return FALSE;
	}

	if (lpbmih->biHeight == 0) {
		//ビットマップの高さの異常
		return FALSE;
	}

	if (lpbmih->biWidth == 0) {
		//ビットマップの幅の異常
		return FALSE;
	}
	switch (lpbmih->biBitCount) {
		case 1:
		case 4:
		case 8:
		case 16:
		case 24:
		case 32:
			break;
		default:
			//ピクセルサイズの異常
			return FALSE;
	}
	return TRUE;
}

static HBITMAP ReadBitmapData(HDC hDC, LPBYTE top, DWORD dwFileSize, SIZE *psize)
{
	LPBITMAPFILEHEADER lpbmfh;
	LPBITMAPINFO lpbmi;
	LPBITMAPINFOHEADER lpbmih;
	LPBYTE ptr;
	HBITMAP hBitmap;

	if (top == NULL) {
		return NULL;
	}
	if (!CheckBitmapHeader(top, dwFileSize)) {
		return NULL;
	}

	lpbmfh = (LPBITMAPFILEHEADER)top;
	lpbmih = (LPBITMAPINFOHEADER)(lpbmfh + 1);
	lpbmi = (LPBITMAPINFO)lpbmih;

	psize->cx = lpbmih->biWidth;
	psize->cy = lpbmih->biHeight;

	ptr = top + lpbmfh->bfOffBits;

	hBitmap = CreateDIBitmap(
		hDC,
		lpbmih,
		CBM_INIT,
		ptr,
		lpbmi,
		DIB_RGB_COLORS
	);
	if (hBitmap == NULL) {
		return NULL;
	}
	return hBitmap;
}

static HBITMAP ReadBitmapFile(HDC hDC, LPTSTR lpszFileName, SIZE *psize)
{
	HANDLE hFile;
	HANDLE hMapFile;
	LPBYTE ptr;
	DWORD dwFileSize;
	HBITMAP hBitmap;

	if (*lpszFileName == '\0') {
		return NULL;
	}
#ifdef UNICODE
	hFile = CreateFileW(
		lpszFileName,			// lpszName
		GENERIC_READ,			// fdwAccess
		FILE_SHARE_READ,		// fdwShareMode
		NULL,					// lpsa
		OPEN_EXISTING,			// fdwCreate
		FILE_ATTRIBUTE_NORMAL,	// fdwAttrsAndFlags
		NULL					// hTemplateFile
	);
#else
	{
		wchar_t wPath[MAX_PATH];
		if (tc_utf8_to_utf16(lpszFileName, wPath, (int)(sizeof(wPath) / sizeof(wPath[0]))) <= 0) {
			if (tc_ansi_to_utf16_compat(0, lpszFileName, wPath, (int)(sizeof(wPath) / sizeof(wPath[0]))) <= 0) return NULL;
		}
		hFile = CreateFileW(
			wPath,			// lpszName
			GENERIC_READ,			// fdwAccess
			FILE_SHARE_READ,		// fdwShareMode
			NULL,					// lpsa
			OPEN_EXISTING,			// fdwCreate
			FILE_ATTRIBUTE_NORMAL,	// fdwAttrsAndFlags
			NULL					// hTemplateFile
		);
	}
#endif
	if (hFile == INVALID_HANDLE_VALUE) {
		return NULL;
	}

	dwFileSize = GetFileSize(hFile, NULL);
	if (dwFileSize == 0) {
		CloseHandle(hFile);
		return NULL;
	}

	hMapFile = CreateFileMapping(
		(HANDLE)hFile,
		NULL,
		PAGE_READONLY,
		0, 0,
		NULL
	);
	if (hMapFile == NULL) {
		CloseHandle(hFile);
		return NULL;
	}

	ptr = (LPBYTE)MapViewOfFile(
		hMapFile,
		FILE_MAP_READ,
		0, 0, 0
	);
	if (ptr == NULL) {
		CloseHandle(hMapFile);
		CloseHandle(hFile);
	}

	hBitmap = ReadBitmapData(hDC, ptr, dwFileSize, psize);

	UnmapViewOfFile(ptr);

	CloseHandle(hMapFile);

	CloseHandle(hFile);

	return hBitmap;
}

static HBITMAP Create24BitBitmap(HDC hDC, SIZE *psize, LPBYTE *ppImgBuf)
{
	HBITMAP hBitmap;
	BITMAPINFO bmi = {
		{	// bmiHeader
			sizeof(BITMAPINFOHEADER),	// DWORD	biSize;
			0,							// LONG		biWidth;
			0,							// LONG		biHeight;
			1,							// WORD		biPlanes;
			24,							// WORD		biBitCount
			BI_RGB,						// DWORD	biCompression;
			0,							// DWORD	biSizeImage;
			0,							// LONG		biXPelsPerMeter;
			0,							// LONG		biYPelsPerMeter;
			0,							// DWORD	biClrUsed;
			0							// DWORD	biClrImportant;
		}, {	// bmiColors
			{
				0x00, 0x00, 0x00
			}
		}
	};

	bmi.bmiHeader.biWidth = psize->cx;
	bmi.bmiHeader.biHeight = psize->cy;
	bmi.bmiHeader.biSizeImage = WIDTHBYTES(bmi.bmiHeader.biBitCount * psize->cx) * psize->cy;

	hBitmap = CreateDIBSection(
		hDC,
		&bmi,
		DIB_RGB_COLORS,
		ppImgBuf,
		NULL,
		0
	);
//	 GdiFlush();
	return hBitmap;
}

static VOID ModifyMaskImage(SIZE *psize, LPBYTE buf)
{
	int x, y;
	int bw;
	LPBYTE ptr;
	RGBTRIPLE *prgb;
	int cy;

	if (buf == NULL) {
		return;
	}

	bw = WIDTHBYTES(24 * psize->cx);

	ptr = buf;
	cy = psize->cy / 2;
	//mask
	for (y = 0; y < cy; y++) {
		prgb = (RGBTRIPLE *)ptr;
		for (x = 0; x < psize->cx; x++) {
			if (
				(prgb->rgbtBlue  == 0xFF) &&
				(prgb->rgbtGreen == 0x00) &&
				(prgb->rgbtRed   == 0xFF)
			) {
				prgb->rgbtBlue  = 0xFF;
				prgb->rgbtGreen = 0xFF;
				prgb->rgbtRed   = 0xFF;
			} else {
				prgb->rgbtBlue  = 0x00;
				prgb->rgbtGreen = 0x00;
				prgb->rgbtRed   = 0x00;
			}
			prgb++;
		}
		ptr += bw;
	}
	//invert
	for (y = 0; y < cy; y++) {
		prgb = (RGBTRIPLE *)ptr;
		for (x = 0; x < psize->cx; x++) {
			if (
				(prgb->rgbtBlue  == 0xFF) &&
				(prgb->rgbtGreen == 0x00) &&
				(prgb->rgbtRed   == 0xFF)
			) {
				prgb->rgbtBlue  = 0x00;
				prgb->rgbtGreen = 0x00;
				prgb->rgbtRed   = 0x00;
			}
			prgb++;
		}
		ptr += bw;
	}
}

static BOOL CreateAnalogClockDC(HWND hWnd, HDC hDC, LPTSTR fname)
{
	UNREFERENCED_PARAMETER(hWnd);
	SIZE size;
	SIZE msize;
	PSTR path;



	if (hdcAnalogClock) {
		DeleteDC(hdcAnalogClock);
		hdcAnalogClock = NULL;
	}
	if (hbmpAnalogClock) {
		DeleteObject(hbmpAnalogClock);
		hbmpAnalogClock = NULL;
	}
	if (hdcAnalogClockMask) {
		DeleteDC(hdcAnalogClockMask);
		hdcAnalogClockMask = NULL;
	}
	if (hbmpAnalogClockMask) {
		DeleteObject(hbmpAnalogClockMask);
		hbmpAnalogClockMask = NULL;
		lpbyAnalogClockMask = NULL;
	}

	if (*fname == '\0') {
		return FALSE;
	}

	path = CreateFullPathName(hmod, fname);
	if (path == NULL) {
		hbmpAnalogClock = ReadBitmapFile(hDC, fname, &size);
	} else {
		hbmpAnalogClock = ReadBitmapFile(hDC, path, &size);
		free(path);
	}
	if (hbmpAnalogClock == NULL) {
		hdcAnalogClock = NULL;
		return TRUE;
	}
	sizeAnalogBitmapSize = size;
	msize = size;
	msize.cy *= 2;
	hbmpAnalogClockMask = Create24BitBitmap(hDC, &msize, &lpbyAnalogClockMask);
	if (hbmpAnalogClockMask == NULL) {
		lpbyAnalogClockMask = NULL;
		DeleteObject(hbmpAnalogClock);
		hbmpAnalogClock = NULL;
		return FALSE;
	}

	hdcAnalogClock = CreateCompatibleDC(hDC);
	if (hdcAnalogClock == NULL) {
		DeleteObject(hbmpAnalogClockMask);
		hbmpAnalogClockMask = NULL;
		lpbyAnalogClockMask = NULL;
		DeleteObject(hbmpAnalogClock);
		hbmpAnalogClock = NULL;
		return FALSE;
	}

	hdcAnalogClockMask = CreateCompatibleDC(hDC);
	if (hdcAnalogClockMask == NULL) {
		DeleteDC(hdcAnalogClock);
		hdcAnalogClock = NULL;
		DeleteObject(hbmpAnalogClockMask);
		hbmpAnalogClockMask = NULL;
		lpbyAnalogClockMask = NULL;
		DeleteObject(hbmpAnalogClock);
		hbmpAnalogClock = NULL;
		return FALSE;
	}

	SelectObject(hdcAnalogClock, hbmpAnalogClock);
	SelectObject(hdcAnalogClockMask, hbmpAnalogClockMask);

	BitBlt(hdcAnalogClockMask, 0,       0, size.cx, size.cy, hdcAnalogClock, 0, 0, SRCCOPY);
	BitBlt(hdcAnalogClockMask, 0, size.cy, size.cx, size.cy, hdcAnalogClock, 0, 0, SRCCOPY);

	ModifyMaskImage(&msize, lpbyAnalogClockMask);

	if (hdcAnalogClock) {
		DeleteDC(hdcAnalogClock);
		hdcAnalogClock = NULL;
	}
	if (hbmpAnalogClock) {
		DeleteObject(hbmpAnalogClock);
		hbmpAnalogClock = NULL;
	}

	return TRUE;
}

static VOID MakePosTable(int cx, int cy)
{
	UNREFERENCED_PARAMETER(cy);
	int x, y;
	int x2, y2;
	double c, s;
	int i;
	int r;
	int sr;


	// x2 = x * cosA - y * sinA
	// y2 = x * sinA + y * cosA
	// ラジアン = (角度)＊（π/180）
	r = cx / 2;
	sr = r;

	x = sr;
	y = 0;
	for (i = 14; i > 0; i--) {
		c = ctbl[i];
		s = stbl[i];
		x2 = (int)(x * c - y * s);
		y2 = (int)(x * s + y * c);
		ptMinHand[i].x = x2 + r;
		ptMinHand[i].y = r - y2;
	}
	ptMinHand[0].x = r;
	ptMinHand[0].y = r - sr;

	r = cx / 2;
	sr = r * 7 / 10;

	x = sr;
	y = 0;
	for (i = 14; i > 0; i--) {
		c = ctbl[i];
		s = stbl[i];
		x2 = (int)(x * c - y * s);
		y2 = (int)(x * s + y * c);
		ptHourHand[i].x = x2 + r;
		ptHourHand[i].y = r - y2;
	}
	ptHourHand[0].x = r;
	ptHourHand[0].y = r - sr;
}

static VOID SetAnalogClockSize(SIZE *s)
{
	s->cy = s->cx = (int)(short)GetMyRegLong("AnalogClock", "AnalogClockSize", ACLOCK_SIZE_CX);
	if (s->cy <= 0) {
		s->cx = ACLOCK_SIZE_CX;
		s->cy = ACLOCK_SIZE_CY;
	}
	MakePosTable(s->cx, s->cy);
}

static BOOL InitAnalogClockData(HWND hWnd)
{
    UNREFERENCED_PARAMETER(hWnd);
    // All analog modes now use the Extended Display renderer and geometry.
    nAnalogClockUseFlag = ANALOG_CLOCK_NOTUSE;
    nAnalogClockPos = ANALOG_CLOCK_POS_MIDDLE;
    sizeAClock.cx = sizeAClock.cy = 0;
    return FALSE;
}

static VOID DrawAnalogClockHand(HDC hDC, int dx, int dy, SYSTEMTIME* pt)
{
	HPEN hpenOld;
	WORD index;
	WORD sector;
	POINT posPoly[2];

	hpenOld = SelectObject(hDC, hpenHour);

	index = ((pt->wHour % 12) * 5) + (pt->wMinute / 12);
	sector = index / 15;
	index %= 15;
	GetHnadLinePos(index, sector, ptHourHand, posPoly, dx, dy);

	Polyline(hDC, posPoly, 2);

	SelectObject(hDC, hpenMin);

	index  = pt->wMinute % 15;
	sector = pt->wMinute / 15;
	GetHnadLinePos(index, sector, ptMinHand, posPoly, dx, dy);
	Polyline(hDC, posPoly, 2);

	SelectObject(hDC, hpenOld);
}

static VOID AnalogClockBlt(HDC hDC, int dx, int dy, SIZE *pdst, int sx, int sy, SIZE *psrc)
{
	if (
		(pdst->cx == sizeAnalogBitmapSize.cx) &&
		(pdst->cy == sizeAnalogBitmapSize.cy)
	) {
		BitBlt(
			hDC,
			dx, dy, pdst->cx, pdst->cy,
			hdcAnalogClockMask,
			sx, sy + sizeAnalogBitmapSize.cy,
			SRCAND
		);
		BitBlt(
			hDC,
			dx, dy, pdst->cx, pdst->cy,
			hdcAnalogClockMask,
			sx, sy,
			SRCINVERT
		);
	} else {
		StretchBlt(
			hDC,
			dx, dy, pdst->cx, pdst->cy,
			hdcAnalogClockMask,
			sx, sy + sizeAnalogBitmapSize.cy,
			psrc->cx, psrc->cy,
			SRCAND
		);
		StretchBlt(
			hDC,
			dx, dy,
			pdst->cx, pdst->cy,
			hdcAnalogClockMask,
			sx, sy,
			psrc->cx, psrc->cy,
			SRCINVERT
		);
	}
}

BOOL DrawAnalogClock(HDC hDC, SYSTEMTIME* pt, int xclock, int yclock, int wclock, int hclock)
{
	UNREFERENCED_PARAMETER(hclock);
//	RECT r;
	int sx, sy, dx, dy;
	SIZE clock_size;
	SIZE bitmapsize;



	if (hdcAnalogClockMask != NULL) {

		clock_size = sizeAClock;
		bitmapsize = sizeAnalogBitmapSize;

		if (nAnalogClockPos == ANALOG_CLOCK_POS_RIGHT) {
			sx = 0;
			dx = xclock + wclock - sizeAClock.cx + nAnalogClockHPos;
			if (dx >= xclock + wclock) {
				return FALSE;
			}
			if (dx < 0) {
				if (dx + sizeAClock.cx <= 0) {
					return FALSE;
				}
				sx = 0 - dx;
				clock_size.cx = clock_size.cx + dx;
				sx = sx * sizeAnalogBitmapSize.cx / sizeAClock.cx;
				dx = xclock;
				bitmapsize.cx = bitmapsize.cx - sx;
			}
		} else {
			if (nAnalogClockHPos < 0) {
				dx = xclock;
				if (nAnalogClockHPos + sizeAClock.cx <= 0) {
					return FALSE;
				}
				sx = 0 - nAnalogClockHPos;
				clock_size.cx = sizeAClock.cx + nAnalogClockHPos;
				sx = sx * sizeAnalogBitmapSize.cx / sizeAClock.cx;
				bitmapsize.cx = bitmapsize.cx - sx;
			} else {
				sx = 0;
				dx = xclock + nAnalogClockHPos;
			}
		}

		if (nAnalogClockVPos < 0) {
			dy = yclock;
			if (nAnalogClockVPos + sizeAClock.cy <= 0) {
				return FALSE;
			}
			sy = 0 - nAnalogClockVPos;
			clock_size.cy = sizeAClock.cy + nAnalogClockVPos;
			sy = sy * sizeAnalogBitmapSize.cy / sizeAClock.cy;
			bitmapsize.cy = bitmapsize.cy - sy;
		} else {
			sy = 0;
			dy = yclock + nAnalogClockVPos;
		}
		AnalogClockBlt(hDC, dx, dy, &clock_size, sx, sy, &bitmapsize);
	}

	if (nAnalogClockPos == ANALOG_CLOCK_POS_RIGHT) {
		dx = xclock + wclock - sizeAClock.cx + nAnalogClockHPos;
		dy = yclock + nAnalogClockVPos;
	} else {
		dx = xclock + nAnalogClockHPos;
		dy = yclock + nAnalogClockVPos;
	}
	DrawAnalogClockHand(hDC, dx, dy, pt);

	return TRUE;
}

static BOOL LocalDrawAnalogClock(HDC hDC, SYSTEMTIME* pt, int xclock, int yclock, int wclock, int hclock)
{
//	RECT r;
	static WORD lastSec = 0xFFFF;
	static WORD lastMin = 0xFFFF;
	static WORD lastHour = 0xFFFF;

	if (nAnalogClockUseFlag != ANALOG_CLOCK_USE) {
		return FALSE;
	}


	return DrawAnalogClock(hDC, pt, xclock, yclock, wclock, hclock);
}

static void DrawClockFocusRect(HDC hdc)
{
	if (bGetingFocus != FALSE) {
		RECT rc;

		GetClientRect(hwndClockMain, &rc);
		DrawFocusRect(hdc, &rc);
	}
}





void Textout_Tclock_Win10_3(int x, int y, const char* sp, int len, int infoval)
{
	COLORREF textshadow, textcol_dow, textcol_temp;

	if (g_wuiBgOnly) return;

	textshadow = TextColorFromInfoVal(99);
	textcol_dow = TextColorFromInfoVal(88);
	textcol_temp = TextColorFromInfoVal(infoval);

//	if (fillbackcolor || (bWin11Main && (Win11Type == 2))) 
	if (fillbackcolor)
	{
		if (bClockShadow)
		{
			SetTextColor(hdcClock, textshadow);
			ClockTextOutCompat(hdcClock, x + nShadowRange, y + nShadowRange, sp, len);
		}
		if (bClockBorder)
		{
			SetTextColor(hdcClock, textshadow);
			ClockTextOutCompat(hdcClock, x - 1, y + 1, sp, len);
			ClockTextOutCompat(hdcClock, x + 1, y - 1, sp, len);
			ClockTextOutCompat(hdcClock, x + 1, y + 1, sp, len);
			ClockTextOutCompat(hdcClock, x, y - 1, sp, len);
			ClockTextOutCompat(hdcClock, x + 1, y, sp, len);
			ClockTextOutCompat(hdcClock, x - 1, y - 1, sp, len);
		}
		SetTextColor(hdcClock, textcol_temp);
		ClockTextOutCompat(hdcClock, x, y, sp, len);

	}
	else 
	{
		//3.4.5.2 (2021/10/14) by TTTT
		//hdcClock_workにいったん書き込んでフォント周りのαを取得する
		//Rチャネル->textcol
		//Gチャネル->textcol_DoWzone
		//Bチャネル->textshadow
		//のそれぞれのα値が得られる

		if (bClockShadow)
		{
			SetTextColor(hdcClock_work, RGB(0, 0, 255));
			ClockTextOutCompat(hdcClock_work, x + nShadowRange, y + nShadowRange, sp, len);
		}
		if (bClockBorder)
		{
			SetTextColor(hdcClock_work, RGB(0, 0, 255));
			ClockTextOutCompat(hdcClock_work, x - 1, y + 1, sp, len);
			ClockTextOutCompat(hdcClock_work, x + 1, y - 1, sp, len);
			ClockTextOutCompat(hdcClock_work, x + 1, y + 1, sp, len);
			ClockTextOutCompat(hdcClock_work, x, y - 1, sp, len);
			ClockTextOutCompat(hdcClock_work, x + 1, y, sp, len);
			ClockTextOutCompat(hdcClock_work, x - 1, y - 1, sp, len);
		}

		{
			BOOL use_dow_channel = TextColorFromInfoVal(infoval) == TextColorFromInfoVal(88);

			if (use_dow_channel) {
				SetTextColor(hdcClock_work, RGB(0, 255, 0));
			}
			else {
				SetTextColor(hdcClock_work, RGB(255, 0, 0));
			}
		}

		ClockTextOutCompat(hdcClock_work, x, y, sp, len);
	}
}

static BOOL FormatStyleFontMatchesBase(const TC_FS_STYLE* style)
{
	return style && style->fontSize == g_formatStyleBase.fontSize &&
		style->bold == g_formatStyleBase.bold && style->italic == g_formatStyleBase.italic &&
		wcscmp(style->fontFace, g_formatStyleBase.fontFace) == 0;
}

static HFONT FormatStyleGetFont(const TC_FS_STYLE* style)
{
	int i;
	TC_FS_FONT_ENTRY* entry;
	if (!style) return NULL;
	if (FormatStyleFontMatchesBase(style)) return hFon;
	for (i = 0; i < g_formatStyleFontCount; i++) {
		entry = &g_formatStyleFonts[i];
		if (entry->size == style->fontSize && entry->bold == style->bold &&
			entry->italic == style->italic && wcscmp(entry->face, style->fontFace) == 0) return entry->font;
	}
	if (g_formatStyleFontCount >= TC_FS_FONT_CACHE_MAX) return NULL;
	entry = &g_formatStyleFonts[g_formatStyleFontCount];
	ZeroMemory(entry, sizeof(*entry));
	lstrcpynW(entry->face, style->fontFace, LF_FACESIZE);
	entry->size = style->fontSize;
	entry->bold = style->bold;
	entry->italic = style->italic;
	entry->font = CreateMyFontW(entry->face, entry->size,
		entry->bold ? FW_BOLD : FW_NORMAL, entry->italic ? TRUE : FALSE);
	if (!entry->font) return NULL;
	g_formatStyleFontCount++;
	return entry->font;
}

static BOOL FormatStyleEqual(const TC_FS_STYLE* left, const TC_FS_STYLE* right)
{
	return left && right && left->foreColor == right->foreColor &&
		left->shadowColor == right->shadowColor && left->fontSize == right->fontSize &&
		left->shadowRange == right->shadowRange && left->bold == right->bold &&
		left->italic == right->italic && left->shadow == right->shadow &&
		left->border == right->border && wcscmp(left->fontFace, right->fontFace) == 0;
}

static BOOL FormatStyleBuildRuns(HDC hdc, const WCHAR* text, const char* info,
	const TC_FORMAT_SPANS* spans, BOOL* matchedAny)
{
	int textLength;
	int position = 0;
	int spanIndex = 0;
	int line = 0;
	HFONT oldFont;
	if (matchedAny) *matchedAny = FALSE;
	g_formatStyleRunCount = 0;
	if (!hdc || !text || !info || !spans || spans->overflow) return FALSE;
	textLength = lstrlenW(text);
	if (!TcFormatStyleValidateFrame(text, textLength, spans)) return FALSE;
	if (spans->resolved) {
		int i;
		for (i = 0; i < spans->count; i++) g_formatStyleOverlays[i] = spans->items[i].style;
	}
	else if (spans->count && !TcFormatStyleResolveFrame(&g_formatStyleRules, text, textLength, spans,
		g_formatStyleOverlays, TC_FORMAT_MAX_SPANS)) return FALSE;
	spanIndex = 0;
	while (position < textLength) {
		const TC_FORMAT_SPAN* span = NULL;
		TC_FS_STYLE style;
		BYTE zone;
		int end;
		TC_FS_DRAW_RUN* run;
		int newlineLength = TcFormatStyleGetNewlineLength(text, textLength, position);
		if (newlineLength > 0) {
			position += newlineLength;
			line++;
			continue;
		}
		while (spanIndex < spans->count && position >= spans->items[spanIndex].start + spans->items[spanIndex].length) spanIndex++;
		if (spanIndex < spans->count && position >= spans->items[spanIndex].start &&
			position < spans->items[spanIndex].start + spans->items[spanIndex].length) span = &spans->items[spanIndex];
		end = textLength;
		if (span) {
			end = span->start + span->length;
		}
		else if (spanIndex < spans->count && spans->items[spanIndex].start > position) {
			end = spans->items[spanIndex].start;
		}
		while (end > position && position < textLength) {
			int next = position;
			zone = (BYTE)info[position];
			style = g_formatStyleBase;
			style.foreColor = tc_clr(TextColorFromInfoVal((int)zone));
			// Per-kind plugin colors need runs even when no format rule matches.
			if (matchedAny && style.foreColor != tc_clr(TextColorFromInfoVal(1))) *matchedAny = TRUE;
			style.shadowColor = tc_clr(TextColorFromInfoVal(99));
			if (span) {
				TcFormatStyleMerge(&style, &g_formatStyleOverlays[spanIndex]);
				if (g_formatStyleOverlays[spanIndex].setMask && matchedAny) *matchedAny = TRUE;
			}
			while (next < end && text[next] != L'\r' && text[next] != L'\n' && (BYTE)info[next] == zone) next++;
			if (next == position) break;
			if (g_formatStyleRunCount > 0) {
				run = &g_formatStyleRuns[g_formatStyleRunCount - 1];
				if (run->line == line && run->start + run->length == position && FormatStyleEqual(&run->style, &style)) {
					run->length += next - position;
					position = next;
					continue;
				}
			}
			if (g_formatStyleRunCount >= TC_FS_DRAW_MAX_RUNS) return FALSE;
			run = &g_formatStyleRuns[g_formatStyleRunCount++];
			ZeroMemory(run, sizeof(*run));
			run->start = position;
			run->length = next - position;
			run->line = line;
			run->style = style;
			position = next;
		}
		if (TcFormatStyleGetNewlineLength(text, textLength, position) > 0) continue;
		if (position < end) position++;
	}
	if (!matchedAny || !*matchedAny) {
		g_formatStyleRunCount = 0;
		return TRUE;
	}
	oldFont = (HFONT)GetCurrentObject(hdc, OBJ_FONT);
	for (position = 0; position < g_formatStyleRunCount; position++) {
		SIZE size;
		TC_FS_DRAW_RUN* run = &g_formatStyleRuns[position];
		run->font = FormatStyleGetFont(&run->style);
		if (!run->font) {
			g_formatStyleRunCount = 0;
			if (oldFont) SelectObject(hdc, oldFont);
			return FALSE;
		}
		SelectObject(hdc, run->font);
		ZeroMemory(&run->metrics, sizeof(run->metrics));
		GetTextMetricsW(hdc, &run->metrics);
		if (!ClockGetTextExtentCompatW(hdc, text + run->start, run->length, &size)) {
			size.cx = run->length * run->metrics.tmAveCharWidth;
		}
		run->width = size.cx;
	}
	if (oldFont) SelectObject(hdc, oldFont);
	return TRUE;
}

static BOOL FormatStyleLayoutRuns(HDC hdc, const WCHAR* text, int xcenter, int yclock,
	int wclock, int hclock, LONG* measuredWidth, LONG* measuredHeight)
{
	enum { MAX_LINES = 256 };
	int lineWidth[MAX_LINES];
	int lineAscent[MAX_LINES];
	int lineDescent[MAX_LINES];
	int lineCount = 1;
	int line;
	int i;
	int textLength;
	int top;
	int totalHeight = 0;
	int maxWidth = 0;
	TEXTMETRICW baseMetrics;
	HFONT oldFont;
	UNREFERENCED_PARAMETER(wclock);
	if (!hdc || !text || g_formatStyleRunCount <= 0) return FALSE;
	textLength = lstrlenW(text);
	for (i = 0; i < textLength; i++) {
		int newlineLength = TcFormatStyleGetNewlineLength(text, textLength, i);
		if (newlineLength > 0) {
			lineCount++;
			i += newlineLength - 1;
		}
	}
	if (lineCount > MAX_LINES) return FALSE;
	ZeroMemory(lineWidth, sizeof(lineWidth));
	ZeroMemory(lineAscent, sizeof(lineAscent));
	ZeroMemory(lineDescent, sizeof(lineDescent));
	oldFont = (HFONT)GetCurrentObject(hdc, OBJ_FONT);
	if (hFon) SelectObject(hdc, hFon);
	ZeroMemory(&baseMetrics, sizeof(baseMetrics));
	GetTextMetricsW(hdc, &baseMetrics);
	for (line = 0; line < lineCount; line++) {
		lineAscent[line] = baseMetrics.tmAscent;
		lineDescent[line] = baseMetrics.tmDescent;
	}
	for (i = 0; i < g_formatStyleRunCount; i++) {
		TC_FS_DRAW_RUN* run = &g_formatStyleRuns[i];
		if (run->line < 0 || run->line >= lineCount) return FALSE;
		lineWidth[run->line] += run->width;
		if (lineAscent[run->line] < run->metrics.tmAscent) lineAscent[run->line] = run->metrics.tmAscent;
		if (lineDescent[run->line] < run->metrics.tmDescent) lineDescent[run->line] = run->metrics.tmDescent;
	}
	for (line = 0; line < lineCount; line++) {
		if (maxWidth < lineWidth[line]) maxWidth = lineWidth[line];
		totalHeight += lineAscent[line] + lineDescent[line];
		if (line + 1 < lineCount) totalHeight += 2 + dlineheight;
	}
	if (lineCount == 1) top = (hclock - totalHeight) / 2 + yclock;
	else top = (baseMetrics.tmHeight - baseMetrics.tmInternalLeading) / 4 - baseMetrics.tmInternalLeading / 2 + yclock;
	for (line = 0; line < lineCount; line++) {
		int x;
		int baseline = top + lineAscent[line];
		if (nTextPos == 1) x = xcenter;
		else if (nTextPos == 2) x = xcenter - lineWidth[line];
		else x = xcenter - lineWidth[line] / 2;
		for (i = 0; i < g_formatStyleRunCount; i++) {
			TC_FS_DRAW_RUN* run = &g_formatStyleRuns[i];
			if (run->line != line) continue;
			run->x = x;
			run->y = baseline - run->metrics.tmAscent + dvpos;
			x += run->width;
		}
		top += lineAscent[line] + lineDescent[line] + 2 + dlineheight;
	}
	if (oldFont) SelectObject(hdc, oldFont);
	if (measuredWidth) *measuredWidth = maxWidth;
	if (measuredHeight) *measuredHeight = totalHeight;
	return TRUE;
}

static void FormatStyleUpdateWatermark(LONG textWidth, LONG textHeight)
{
	int i;
	int padding = 0;
	int extent = 0;
	LONG requiredWidth;
	LONG requiredHeight;
	for (i = 0; i < g_formatStyleRunCount; i++) {
		const TC_FS_DRAW_RUN* run = &g_formatStyleRuns[i];
		int runExtent = run->style.border ? 1 : 0;
		if (run->style.shadow && runExtent < run->style.shadowRange) runExtent = run->style.shadowRange;
		if (padding < run->metrics.tmAveCharWidth) padding = run->metrics.tmAveCharWidth;
		if (extent < runExtent) extent = runExtent;
	}
	if (padding <= 0) padding = 1;
	requiredWidth = textWidth + padding * 2 + dwidth + extent;
	requiredHeight = textHeight + padding / 2 + dheight + extent;
	if (nAnalogClockUseFlag == ANALOG_CLOCK_USE && nAnalogClockPos != ANALOG_CLOCK_POS_MIDDLE) {
		requiredWidth += sizeAClock.cx;
	}
	if (requiredWidth > g_formatStyleWidthWatermark) g_formatStyleWidthWatermark = requiredWidth;
	if (requiredHeight > g_formatStyleHeightWatermark) g_formatStyleHeightWatermark = requiredHeight;
	if (!g_formatStyleResizePending && IsWindow(hwndClockMain) &&
		(requiredWidth > widthMainClockContent || requiredHeight > heightMainClockContent)) {
		if (PostMessage(hwndClockMain, CLOCKM_UPDATE_EXTTEXT, 0, 0))
			g_formatStyleResizePending = TRUE;
	}
}

static void FormatStyleDrawOpaque(const WCHAR* text)
{
	int i;
	HFONT oldFont;
	int oldBkMode;
	if (!text || g_wuiBgOnly) return;
	oldFont = (HFONT)GetCurrentObject(hdcClock, OBJ_FONT);
	oldBkMode = SetBkMode(hdcClock, TRANSPARENT);
	for (i = 0; i < g_formatStyleRunCount; i++) {
		const TC_FS_DRAW_RUN* run = &g_formatStyleRuns[i];
		SelectObject(hdcClock, run->font);
		if (run->style.shadow) {
			SetTextColor(hdcClock, run->style.shadowColor);
			ClockTextOutCompatW(hdcClock, run->x + run->style.shadowRange,
				run->y + run->style.shadowRange, text + run->start, run->length);
		}
		if (run->style.border) {
			SetTextColor(hdcClock, run->style.shadowColor);
			ClockTextOutCompatW(hdcClock, run->x - 1, run->y + 1, text + run->start, run->length);
			ClockTextOutCompatW(hdcClock, run->x + 1, run->y - 1, text + run->start, run->length);
			ClockTextOutCompatW(hdcClock, run->x + 1, run->y + 1, text + run->start, run->length);
			ClockTextOutCompatW(hdcClock, run->x, run->y - 1, text + run->start, run->length);
			ClockTextOutCompatW(hdcClock, run->x + 1, run->y, text + run->start, run->length);
			ClockTextOutCompatW(hdcClock, run->x - 1, run->y - 1, text + run->start, run->length);
		}
		SetTextColor(hdcClock, run->style.foreColor);
		ClockTextOutCompatW(hdcClock, run->x, run->y, text + run->start, run->length);
	}
	SetBkMode(hdcClock, oldBkMode);
	if (oldFont) SelectObject(hdcClock, oldFont);
}

static void FormatStyleClearMask(void)
{
	RGBQUAD* pixel;
	for (pixel = m_color_work_start; pixel < m_color_work_end; pixel++) *(unsigned*)pixel = 0xFF000000;
}

static void FormatStyleCompositeMask(COLORREF colorValue)
{
	RGBQUAD* dst;
	RGBQUAD* mask;
	BYTE red = GetRValue(colorValue);
	BYTE green = GetGValue(colorValue);
	BYTE blue = GetBValue(colorValue);
	for (dst = m_color_start, mask = m_color_work_start; dst < m_color_end; dst++, mask++) {
		unsigned alpha = mask->rgbRed;
		unsigned inverse;
		if (mask->rgbGreen > alpha) alpha = mask->rgbGreen;
		if (mask->rgbBlue > alpha) alpha = mask->rgbBlue;
		if (!alpha) continue;
		inverse = 255 - alpha;
		dst->rgbRed = (BYTE)((red * alpha + dst->rgbRed * inverse) / 255);
		dst->rgbGreen = (BYTE)((green * alpha + dst->rgbGreen * inverse) / 255);
		dst->rgbBlue = (BYTE)((blue * alpha + dst->rgbBlue * inverse) / 255);
		dst->rgbReserved = (BYTE)(alpha + dst->rgbReserved * inverse / 255);
	}
}

static void FormatStyleDrawTransparent(const WCHAR* text)
{
	int i;
	HFONT oldFont;
	int oldBkMode;
	if (!text || g_wuiBgOnly) return;
	oldFont = (HFONT)GetCurrentObject(hdcClock_work, OBJ_FONT);
	oldBkMode = SetBkMode(hdcClock_work, TRANSPARENT);
	SetTextColor(hdcClock_work, RGB(255, 255, 255));
	for (i = 0; i < g_formatStyleRunCount; i++) {
		const TC_FS_DRAW_RUN* run = &g_formatStyleRuns[i];
		SelectObject(hdcClock_work, run->font);
		if (run->style.shadow || run->style.border) {
			FormatStyleClearMask();
			if (run->style.shadow) ClockTextOutCompatW(hdcClock_work,
				run->x + run->style.shadowRange, run->y + run->style.shadowRange,
				text + run->start, run->length);
			if (run->style.border) {
				ClockTextOutCompatW(hdcClock_work, run->x - 1, run->y + 1, text + run->start, run->length);
				ClockTextOutCompatW(hdcClock_work, run->x + 1, run->y - 1, text + run->start, run->length);
				ClockTextOutCompatW(hdcClock_work, run->x + 1, run->y + 1, text + run->start, run->length);
				ClockTextOutCompatW(hdcClock_work, run->x, run->y - 1, text + run->start, run->length);
				ClockTextOutCompatW(hdcClock_work, run->x + 1, run->y, text + run->start, run->length);
				ClockTextOutCompatW(hdcClock_work, run->x - 1, run->y - 1, text + run->start, run->length);
			}
			FormatStyleCompositeMask(run->style.shadowColor);
		}
		FormatStyleClearMask();
		ClockTextOutCompatW(hdcClock_work, run->x, run->y, text + run->start, run->length);
		FormatStyleCompositeMask(run->style.foreColor);
	}
	SetBkMode(hdcClock_work, oldBkMode);
	if (oldFont) SelectObject(hdcClock_work, oldFont);
}

void Textout_Tclock_Win10_3W(int x, int y, const WCHAR* spW, int wlen, int infoval)
{
	COLORREF textshadow, textcol_dow, textcol_temp;

	if (g_wuiBgOnly) return;

	textshadow = TextColorFromInfoVal(99);
	textcol_dow = TextColorFromInfoVal(88);
	textcol_temp = TextColorFromInfoVal(infoval);

	if (fillbackcolor)
	{
		if (bClockShadow)
		{
			SetTextColor(hdcClock, textshadow);
			ClockTextOutCompatW(hdcClock, x + nShadowRange, y + nShadowRange, spW, wlen);
		}
		if (bClockBorder)
		{
			SetTextColor(hdcClock, textshadow);
			ClockTextOutCompatW(hdcClock, x - 1, y + 1, spW, wlen);
			ClockTextOutCompatW(hdcClock, x + 1, y - 1, spW, wlen);
			ClockTextOutCompatW(hdcClock, x + 1, y + 1, spW, wlen);
			ClockTextOutCompatW(hdcClock, x, y - 1, spW, wlen);
			ClockTextOutCompatW(hdcClock, x + 1, y, spW, wlen);
			ClockTextOutCompatW(hdcClock, x - 1, y - 1, spW, wlen);
		}
		SetTextColor(hdcClock, textcol_temp);
		ClockTextOutCompatW(hdcClock, x, y, spW, wlen);
	}
	else
	{
		if (bClockShadow)
		{
			SetTextColor(hdcClock_work, RGB(0, 0, 255));
			ClockTextOutCompatW(hdcClock_work, x + nShadowRange, y + nShadowRange, spW, wlen);
		}
		if (bClockBorder)
		{
			SetTextColor(hdcClock_work, RGB(0, 0, 255));
			ClockTextOutCompatW(hdcClock_work, x - 1, y + 1, spW, wlen);
			ClockTextOutCompatW(hdcClock_work, x + 1, y - 1, spW, wlen);
			ClockTextOutCompatW(hdcClock_work, x + 1, y + 1, spW, wlen);
			ClockTextOutCompatW(hdcClock_work, x, y - 1, spW, wlen);
			ClockTextOutCompatW(hdcClock_work, x + 1, y, spW, wlen);
			ClockTextOutCompatW(hdcClock_work, x - 1, y - 1, spW, wlen);
		}
		{
			BOOL use_dow_channel = TextColorFromInfoVal(infoval) == TextColorFromInfoVal(88);
			if (use_dow_channel) { SetTextColor(hdcClock_work, RGB(0, 255, 0)); }
			else { SetTextColor(hdcClock_work, RGB(255, 0, 0)); }
		}
		ClockTextOutCompatW(hdcClock_work, x, y, spW, wlen);
	}
}


static COLORREF tpc_query_color(int kind)
{
    static struct { UINT kind; COLORREF value; } cache[16];
    static UINT used;
    static DWORD stamp;
    static COLORREF base;
    static BOOL vpn;
    DWORD now = GetTickCount();
    DWORD_PTR result = 0;
    TC_TEXT_CONTEXT context = { sizeof(context) };
    TPI_SEND_RESULT transport;
    UINT i;
    if (now - stamp >= 1000 || base != ColorWeekdayText || vpn != flag_VPN) {
        used = 0;stamp = now;base = ColorWeekdayText;vpn = flag_VPN;
    }
    for (i = 0; i < used; ++i) if (cache[i].kind == (UINT)kind) return cache[i].value;
    context.kind = (UINT)kind;context.base = ColorWeekdayText;
    GetLocalTime(&context.time);context.holiday = IsHoliday_Win10(&context.time);context.vpn = flag_VPN;
    transport = tpi_send(hwndTClockExeMain, hwndClockMain, TC_PLUGIN_COLOR_DATA,
        &context, sizeof(context), 50, &result);
    if (transport != TPI_REPLIED || !(result & 0x01000000u)) result = ColorWeekdayText;
    else result = (ColorWeekdayText & 0xff000000u) | (result & 0x00ffffffu);
    if (used < _countof(cache)) { cache[used].kind = (UINT)kind;cache[used++].value = (COLORREF)result; }
    return (COLORREF)result;
}
COLORREF TextColorFromInfoVal(int infoval)
{
    COLORREF color = infoval == 99 ? colShadow : tpc_query_color(infoval);
    if (nBlink % 2) color = (~color & 0x00ffffffu) | 0xff000000u;
    return color;
}












/*------------------------------------------------
  draw the clock
--------------------------------------------------*/
void DrawClockSub(HDC hdc, SYSTEMTIME* pt, int beat100)
{

	if (b_DebugLog) writeDebugLog_Win10("[tclock.c] DrawClockSub called.", 999);

	RECT rcClock;

	TEXTMETRIC tm;
	int hf, y;
	WCHAR sW[4096]; char s_info[4096]; WCHAR *pw, *spW; char *p_info, *sp_info;
	TC_FORMAT_SPANS formatSpans;
	BOOL useStyledText = FALSE;
	BOOL styleMatched = FALSE;
	BOOL renderFrame = FALSE;
	LONG styledTextWidth = 0;
	LONG styledTextHeight = 0;
	//COLORREF s_col[1024];
	SIZE sz;
	int xclock, yclock, wclock, hclock;
	int xcenter;
	COLORREF textcol, textshadow, textcol_dow;

	RGBQUAD* color;
	RGBQUAD* color_work;

	extern BOOL b_exist_DOWzone;
	extern int pos_DOWzone;
	extern int length_DOWzone;
	extern int dow_DOWzone;








	//3.4.5.2 (2021/10/14) by TTTT
	//3.4.4.1までは以下のように取得した背景色を背景として設定していた。TextOutの際の縁の色に影響を与えるため。
//	SetBkColor(hdcClock, colorBG_original);

	//3.4.5.2からは、完全な透過合成の処理ができるようになったので、真っ黒で大丈夫になった(背景色は使わないでも処理できるようになった。
	//さらに文字はいったんhdcClock_workに出力するので以下の行は実際は不要になった。グラフはhdcClockに直接出力するが、境界部での中間色処理がないので背景設定も不要
//	SetTextColor(hdcClock, textcol);
//	SetBkColor(hdcClock, RGB(0, 0, 0));


	SetBkColor(hdcClock_work, RGB(0,0,0));	//_workのビットマップは背景を黒にしてフォントのαを取得するためのワークエリアとする。

	for (color = m_color_start; color < m_color_end; ++color) {
		//To write memory, the order is 0xRRrrggbb, different from colorref = 0x00bbggrr
		//rgbReserved(25-32ビット)はアルファ値として利用されるが、ここではいったんFFを入れる。TextOut関数やグラフ記述処理で書き換えが起こると0になることを利用して後の処理を行う。


		//3.4.4.1までは以下のように取得した背景色を入れていた。TextOutの際の縁の色に影響を与えるため。
	//	*(unsigned*)color = 0xFF000000 | (colorBG_original & 0x0000FF00) | ((colorBG_original & 0xFF) << 16) | ((colorBG_original >> 16) & 0xFF);
		//3.4.5.2 (2021/10/14)からは、完全な透過合成の処理ができるようになったので、真っ黒で大丈夫になった(背景色は使わないでも処理できるようになった。
		*(unsigned*)color = 0xFF000000;
	}


	for (color = m_color_work_start; color < m_color_work_end; ++color) {
		//透過表示用のビットマップにも同様の処理を施す。
		//To write memory, the order is 0xRRrrggbb, different from colorref = 0x00bbggrr
		//rgbReserved(25-32ビット)はアルファ値として利用されるが、ここではいったんFFを入れる。TextOut関数やグラフ記述処理で書き換えが起こると0になることを利用して後の処理を行う。
		*(unsigned*)color = 0xFF000000;	
	}

	GetClientRect(hwndClockMain, &rcClock);
    if(g_extDetachWanted || bWin11NativeClockMod)SetRect(&rcClock,0,0,widthMainClockFrame,heightMainClockFrame);


	if (!hdcClock) return;

	//FillClock();
	FillBack(hdcClock, widthMainClockFrame, heightMainClockFrame);

	//if (bWin11Main && (Win11Type == 2))		//Win11Type2での上端の色が違う部分を再現する。
	//{
	//	for (color = m_color_end - widthMainClockFrame; color <m_color_end ; ++color) {
	//		*(unsigned*)color = originalColorTaskbarEdge;
	//	}
	//}
	

	for (int i = 0; i < (int)_countof(s_info); i++)
	{
		*(s_info + i) = 0x00;
	}

	if (!g_formatW) return;
	if (g_wuiFrameActive && g_wuiFrameValid) {
		lstrcpynW(sW, g_wuiFrameText, _countof(sW));
		CopyMemory(s_info, g_wuiFrameInfo, sizeof(s_info));
		formatSpans = g_wuiFrameSpans;
	}
	else if (g_formatStyleRules.enabled || fbr_active()) {
		fs_format_frame(sW, _countof(sW), s_info, pt, beat100, g_formatW, &formatSpans);
	}
	else {
		MakeFormatW(sW, _countof(sW), s_info, pt, beat100, g_formatW);
		ZeroMemory(&formatSpans, sizeof(formatSpans));
	}
	/* A fresh render-provider frame replaces the text (drawn in rrt_blend below). */
	renderFrame = rrt_take(pt, sW, (UINT)widthMainClockFrame, (UINT)heightMainClockFrame, acs_get_dpi(hwndClockMain),
		(g_bVertTaskbar ? TC_RENDER_VERTICAL : 0) | (g_wuiFrameActive ? TC_RENDER_WINUI : 0),
		ext_is_active() ? "not applied, extended display mode" : NULL);
	if (renderFrame) {
		sW[0] = L'\0';
		ZeroMemory(&formatSpans, sizeof(formatSpans));
	}

	xclock = 0;
	yclock = 0;
	wclock = rcClock.right;
	hclock = rcClock.bottom;
    if (ext_is_active()) {
        RECT slot;
        ext_get_content(&rcClock, &slot);
        xclock = rcClock.left; yclock = rcClock.top;
        wclock = rcClock.right-rcClock.left; hclock = rcClock.bottom-rcClock.top;
    }


	if (nAnalogClockUseFlag == ANALOG_CLOCK_USE) 
	{
		if (nAnalogClockPos == ANALOG_CLOCK_POS_MIDDLE) {
			if(nTextPos == 1) {
				xcenter = xclock;
			} else if(nTextPos == 2) {
				xcenter = wclock + xclock - nShadowRange;
			} else {
				xcenter = wclock / 2 + xclock;
			}
		} else if (nAnalogClockPos == ANALOG_CLOCK_POS_LEFT) {
			if(nTextPos == 1) {
				xcenter = xclock + sizeAClock.cx;
			} else if(nTextPos == 2) {
				xcenter = wclock + xclock - nShadowRange;
			} else {
				xcenter = (wclock - sizeAClock.cx) / 2 + xclock + sizeAClock.cx;
			}
		} else {
			if(nTextPos == 1) {
				xcenter = xclock;
			} else if(nTextPos == 2) {
				xcenter = wclock + xclock - nShadowRange - sizeAClock.cx;
			} else {
				xcenter = (wclock - sizeAClock.cx) / 2 + xclock;
			}
		}
	} else {
		if(nTextPos == 1) {
			xcenter = xclock;
		} else if(nTextPos == 2) {
			xcenter = wclock + xclock - nShadowRange;
		} else {
			xcenter = wclock / 2 + xclock;
		}
	}


	if (g_wuiFrameActive && g_wuiFrameRunsReady) {
		useStyledText = TRUE;
		styleMatched = TRUE;
	}
	else if (!formatSpans.overflow &&
		FormatStyleBuildRuns(hdcClock, sW, s_info, &formatSpans, &styleMatched) && styleMatched &&
		FormatStyleLayoutRuns(hdcClock, sW, xcenter, yclock, wclock, hclock, &styledTextWidth, &styledTextHeight)) {
		useStyledText = TRUE;
		FormatStyleUpdateWatermark(styledTextWidth, styledTextHeight);
	}

	LocalDrawAnalogClock(hdcClock, pt, xclock, yclock, wclock, hclock);

	//3.4.5.2 (2021/10/14) by TTTT
	//背景透過モードでアナログ時計の周りの黒を透過する。
	if (!fillbackcolor) {
		for (color = m_color_start; color < m_color_end; ++color) {
			if (*(unsigned*)color == 0x00000000) *(unsigned*)color = 0xFF000000;
		}
	}


	if (nAnalogClockUseFlag == ANALOG_CLOCK_USE)
	{
		if (nAnalogClockPos == ANALOG_CLOCK_POS_MIDDLE) {
			if (bGraph&&NetGraphScaleRecv>0 && (xclock + wclock)>0 && (yclock + hclock)>0)
				DrawGraph(hdcClock, xclock, yclock, wclock, hclock);
		}
		else {
			if (bGraph&&NetGraphScaleRecv>0 && (xclock + wclock)>0 && (yclock + hclock)>0)
				DrawGraph(hdcClock, xclock, yclock, wclock + sizeAClock.cx, hclock);
		}
	}
	else {
		if (bGraph&&NetGraphScaleRecv>0 && (xclock + wclock)>0 && (yclock + hclock)>0)
			DrawGraph(hdcClock, xclock, yclock, wclock, hclock);
	}



	//グラフ類の描画 on hdcClock
	if (b_UseBarMeterBL && b_BatteryLifeAvailable)
	{
		DrawBarMeter(hwndClockMain, hdcClock, wclock, hclock, BarMeterBL_Right, BarMeterBL_Left,
			BarMeterBL_Bottom, BarMeterBL_Top, iBatteryLife, MyColorTT_BL(), b_BarMeterBL_Horizontal, b_BarMeterBL_HorizontalToLeft);
	}


	if (b_UseBarMeterCU)
	{
		DrawBarMeter(hwndClockMain, hdcClock, wclock, hclock, BarMeterCU_Right, BarMeterCU_Left,
			BarMeterCU_Bottom, BarMeterCU_Top, totalCPUUsage, MyColorTT_CU(), b_BarMeterCU_Horizontal, b_BarMeterCU_HorizontalToLeft);
	}

	if (b_UseBarMeterGU)
	{
		DrawBarMeter(hwndClockMain, hdcClock, wclock, hclock, BarMeterGU_Right, BarMeterGU_Left,
			BarMeterGU_Bottom, BarMeterGU_Top, totalGPUUsage, MyColorTT_GU(), b_BarMeterCU_Horizontal, b_BarMeterCU_HorizontalToLeft);
	}

	if (!b_BarMeterCU_Horizontal && b_UseBarMeterCore)
	{
		for (int i = 0; i < NumberBarMeterCore; i++)
			DrawBarMeter(hwndClockMain, hdcClock, wclock, hclock, (BarMeterCore_Right - i * BarMeterCore_Pitch), (BarMeterCore_Left - i * BarMeterCore_Pitch),
				BarMeterCore_Bottom, BarMeterCore_Top, CPUUsage[i], MyColorTT_Core(CPUUsage[i]), b_BarMeterCU_Horizontal, b_BarMeterCU_HorizontalToLeft);

	}



	if (b_UseBarMeterVL)
	{
		DrawBarMeter(hwndClockMain, hdcClock, wclock, hclock, BarMeterVL_Right, BarMeterVL_Left,
			BarMeterVL_Bottom, BarMeterVL_Top, iVolume, MyColorTT_VL(), b_BarMeterVL_Horizontal, b_BarMeterVL_HorizontalToLeft);
	}


	if (b_UseBarMeterNet)
	{
		if (b_BarMeterNet_LogGraph)
		{
			if (net[2] == 0)
			{
				NetBarMeterRecv = 0;
			}
			else
			{
				NetBarMeterRecv = (int)((LogDigit - 1 + log10(net[2]) - log10(NetGraphScaleRecv * 1024)) * 100 / LogDigit);
			}
			if (net[3] == 0)
			{
				NetBarMeterSend = 0;
			}
			else
			{
				NetBarMeterSend = (int)((LogDigit2 - 1 + log10(net[3]) - log10(NetGraphScaleSend * 1024)) * 100 / LogDigit2);
			}
		}
		else
		{
			NetBarMeterRecv = (int)(net[2] / (NetGraphScaleRecv * 1024) * 100);
			NetBarMeterSend = (int)(net[3] / (NetGraphScaleSend * 1024) * 100);
		}



		{
			DrawBarMeter(hwndClockMain, hdcClock, wclock, hclock, BarMeterNetSend_Right, BarMeterNetSend_Left,
				BarMeterNetSend_Bottom, BarMeterNetSend_Top, NetBarMeterSend, ColorBarMeterNet_Send, b_BarMeterNet_Horizontal, b_BarMeterNet_HorizontalToLeft);
			DrawBarMeter(hwndClockMain, hdcClock, wclock, hclock, BarMeterNetRecv_Right, BarMeterNetRecv_Left,
				BarMeterNetRecv_Bottom, BarMeterNetRecv_Top, NetBarMeterRecv, ColorBarMeterNet_Recv, b_BarMeterNet_Horizontal, b_BarMeterNet_HorizontalToLeft);
		}
	}




	//文字の出力



	//w = 0;
	if (useStyledText) {
		if (fillbackcolor) FormatStyleDrawOpaque(sW);
	}
	else {
	GetTextMetrics(hdcClock, &tm);
	hf = tm.tmHeight - tm.tmInternalLeading;
	pw = sW;
	p_info = s_info;
	y = hf / 4 - tm.tmInternalLeading / 2 + yclock;
//	SIZE size1, size2, size3;
	//int xOffset;
	int currentzoneval;
	int zonelength;
	int tempXpos;
	int zonecount = 0;

	while (*pw)
	{
		spW = pw;
		sp_info = p_info;
		//xOffset = 0;

		while (*pw && *pw != L'\r')	//前者が成立したときに文字列終了でループから抜ける。
		{
			pw++;
			p_info++;
		}
		if (*pw == L'\r') {
			int newlineLength = pw[1] == L'\n' ? 2 : 1;
			*pw = L'\0';
			pw += newlineLength;
			*p_info = 0;
			p_info += newlineLength;
		}		//改行マークを文字列終端マークにいったん置換 -> 最終行以外, pは次行の先頭アドレス
		if (*pw == L'\0' && spW == sW)					//1行フォーマットの場合
		{
			y = (hclock - tm.tmHeight) / 2 - tm.tmInternalLeading / 4 + yclock;
		}
		if (ClockGetTextExtentCompatW(hdcClock, spW, (int)wcslen(spW), &sz) == 0)
		{
			sz.cx = (LONG)wcslen(spW) * tm.tmAveCharWidth;
			sz.cy = tm.tmHeight;
		}
		//if (w < sz.cx) w = sz.cx;


		if (nTextPos == 1)
		{
			tempXpos = xcenter;
		}
		else if (nTextPos == 2)
		{
			tempXpos = xcenter - sz.cx;
		}
		else
		{
			tempXpos = xcenter - sz.cx / 2;
		}

		while (*sp_info)
		{
			zonecount++;

			currentzoneval = (int)*sp_info;
			zonelength = 0;
			while (*sp_info && ((int)*sp_info == currentzoneval))	//行端は*sp_infoが0なので自動的に抜ける。
			{
				zonelength++;
				*sp_info++;
			}

			ClockGetTextExtentCompatW(hdcClock, spW, zonelength, &sz);

			if (nTextPos == 1)
			{
				//tempXpos = xcenter;
			}
			else if (nTextPos == 2)
			{
				tempXpos += sz.cx;
			}
			else
			{
				tempXpos += sz.cx / 2;
			}

			Textout_Tclock_Win10_3W(tempXpos, y + dvpos, spW, zonelength, currentzoneval);

			if (nTextPos == 1)
			{
				tempXpos += sz.cx;
			}
			else if (nTextPos == 2)
			{
				//tempXpos = xcenter + sz.cx;
			}
			else
			{
				tempXpos += sz.cx / 2;
			}


			spW = sW + (sp_info - s_info);

		}

		y += hf; if (*pw) y += 2 + dlineheight;
	}
	}

//	if (b_DebugLog)writeDebugLog_Win10("[tclock.c][drawclocksub] Text out,zonecount =", zonecount);


	//3.4.5.2 (2021/10/14) by TTTT
	//この時点で、非透過の場合はhdcClockに転送すべき画像が出来上がっており、すべての画素でrgbReserved = 0になっているので、それを255にすればよい。
	//背景透過の場合は、以下のプロセスになる。
	//hdcClock(ビットマップ先頭アドレス:m_color_start) 背景はテーマ背景色+rgbReserved=255、グラフ書き込んだところだけrgbReservedが0になっている。
	//hdcClock_work(ビットマップ先頭アドレス:m_color_work_start)背景は黒+rgbReserved=255、文字書き込んだところがrgbReservedが0になっている。
	//rが0でないところはtextcol, gが0でないところはtextcol_WoDzone, bが0でないところはtextshadowの色をつけるべきところ。
	//r, g, bをαとみなして、color_workのデータからcolorのデータを作っていく。


	textcol = TextColorFromInfoVal(1);	//引数1で、VPN色もしくは通常色が自動的に得られる。
	textshadow = TextColorFromInfoVal(99);
	textcol_dow = TextColorFromInfoVal(88);

//	if (fillbackcolor || (bWin11Main && (Win11Type == 2))) {	//背景非透過の場合
	if (fillbackcolor) {	//背景非透過の場合
		for (color = m_color_start; color < m_color_end; ++color) {
			color->rgbReserved = 255;
		}
	}
	else{			//背景透過の場合
		unsigned channel;
		BYTE back_alpha = 0;
		BOOL apply_auto_back_alpha = FALSE;
		BYTE temp_alpha;
		BYTE textcol_r, textcol_g, textcol_b;

		if (bAutoBackMatchTaskbar) {
			apply_auto_back_alpha = TRUE;
			if (bAutoBackTransparencyEnabled) {
				back_alpha = (BYTE)ClampInt(autoBackAlpha, 0, 255);
			}
			else {
				back_alpha = 255;
			}
		}
		else {
			// AutoBack OFF still needs stable alpha over fixed snapshot background.
			apply_auto_back_alpha = TRUE;
			back_alpha = (BYTE)ClampInt(autoBackAlpha, 0, 255);
		}

		textcol_r = GetRValue(textcol);
		textcol_g = GetGValue(textcol);
		textcol_b = GetBValue(textcol);

		BYTE textcol_dow_r, textcol_dow_g, textcol_dow_b;
		textcol_dow_r = GetRValue(textcol_dow);
		textcol_dow_g = GetGValue(textcol_dow);
		textcol_dow_b = GetBValue(textcol_dow);

		BYTE textshadow_r, textshadow_g, textshadow_b;
		textshadow_r = GetRValue(textshadow);
		textshadow_g = GetGValue(textshadow);
		textshadow_b = GetBValue(textshadow);

		if (useStyledText) {
			for (color = m_color_start; color < m_color_end; ++color) {
				if (color->rgbReserved == 0) {
					color->rgbReserved = 255;
				}
				else if (apply_auto_back_alpha && back_alpha > 0) {
					if (back_alpha < 255) {
						color->rgbRed = (BYTE)((unsigned)color->rgbRed * back_alpha / 255);
						color->rgbGreen = (BYTE)((unsigned)color->rgbGreen * back_alpha / 255);
						color->rgbBlue = (BYTE)((unsigned)color->rgbBlue * back_alpha / 255);
					}
					color->rgbReserved = back_alpha;
				}
				else {
					color->rgbReserved = 255;
				}
			}
			FormatStyleDrawTransparent(sW);
		}
		else for (color = m_color_start, color_work = m_color_work_start; color<m_color_end; ++color, ++color_work) {
			//BYTE temp_rgbReserved = color->rgbReserved;
//			if (color->rgbReserved == 255) {								//グラフドットがないところ
			if (color_work->rgbReserved == 0) {								//文字があるところ(周辺の低輝度輪郭まで含む)
				if (color_work->rgbRed > 10) {
					//			*(unsigned*)color = ((unsigned)(color_work->rgbRed)) << 24 | (textcol & 0x0000FF00) | ((textcol & 0xFF) << 16) | ((textcol >> 16) & 0xFF);
					temp_alpha = color_work->rgbRed;
					channel = textcol_r * temp_alpha / 255;
					color->rgbRed = (channel>255 ? 255 : (BYTE)channel);
					channel = textcol_g * temp_alpha / 255;
					color->rgbGreen = (channel>255 ? 255 : (BYTE)channel);
					channel = textcol_b * temp_alpha / 255;
					color->rgbBlue = (channel>255 ? 255 : (BYTE)channel);
					color->rgbReserved = temp_alpha;
				}
				else if (color_work->rgbGreen > 10) {
					//			*(unsigned*)color = ((unsigned)(color_work->rgbGreen)) << 24 | (textcol_dow & 0x0000FF00) | ((textcol_dow & 0xFF) << 16) | ((textcol_dow >> 16) & 0xFF);
					temp_alpha = color_work->rgbGreen;
					channel = textcol_dow_r * temp_alpha / 255;
					color->rgbRed = (channel>255 ? 255 : (BYTE)channel);
					channel = textcol_dow_g * temp_alpha / 255;
					color->rgbGreen = (channel>255 ? 255 : (BYTE)channel);
					channel = textcol_dow_b * temp_alpha / 255;
					color->rgbBlue = (channel>255 ? 255 : (BYTE)channel);
					color->rgbReserved = temp_alpha;
				}
				else if (color_work->rgbBlue > 10) {
					//			*(unsigned*)color = ((unsigned)(color_work->rgbBlue)) << 24 | (textshadow & 0x0000FF00) | ((textshadow & 0xFF) << 16) | ((textshadow >> 16) & 0xFF);
					temp_alpha = color_work->rgbBlue;
					channel = textshadow_r * temp_alpha / 255;
					color->rgbRed = (channel>255 ? 255 : (BYTE)channel);
					channel = textshadow_g * temp_alpha / 255;
					color->rgbGreen = (channel>255 ? 255 : (BYTE)channel);
					channel = textshadow_b * temp_alpha / 255;
					color->rgbBlue = (channel>255 ? 255 : (BYTE)channel);
					color->rgbReserved = temp_alpha;

				}
				else {
					*(unsigned*)color = 0x00000000;		//文字の周辺で輝度が低いところ=透明
				}
			}
			else if (color->rgbReserved == 0) //グラフドットがあるところ=非透明
			{								
				color->rgbReserved = 255;	
			}
			else {//グラフドットがないところ=透明
				if (apply_auto_back_alpha && (back_alpha > 0)) {
					if (back_alpha < 255) {
						color->rgbRed = (BYTE)((unsigned)color->rgbRed * back_alpha / 255);
						color->rgbGreen = (BYTE)((unsigned)color->rgbGreen * back_alpha / 255);
						color->rgbBlue = (BYTE)((unsigned)color->rgbBlue * back_alpha / 255);
					}
					color->rgbReserved = back_alpha;
				}
				else {
					/* Keep current background pixel; avoid transparent accumulation artifacts when AutoBack is OFF. */
					color->rgbReserved = 255;
				}
			}
		}
	}

	//hdcClock_workはここでお役御免なので、サブクロック描画の際の透過率算出用に再利用する(赤チャネルだけ)
	if (renderFrame) rrt_blend(m_color_start, (UINT)widthMainClockFrame, (UINT)heightMainClockFrame, bmi_MainClock.bmiHeader.biHeight < 0);
	ext_draw_clock(pt);
	for (color = m_color_start, color_work = m_color_work_start; color < m_color_end; ++color, ++color_work) {
		color_work->rgbRed = color->rgbReserved;
	}


	//202110月時点のWindowsではrgbReservedを透明度(255:非透明, 0:透明,ただしクリア)としてhdcにコピーしたら、そののちはαブレンドしてくれる。
	//ただしr, g, bの値もあらかじめαをかけておく必要がある。
	//Alphaブレンドの設定のAC_SRC_ALPHAのところの説明が該当する。
	//https://docs.microsoft.com/ja-jp/windows/win32/api/wingdi/ns-wingdi-blendfunction?redirectedfrom=MSDN

	//TransparentBltとかいう関数があることを後から知ったが、すでにうまく行っているのでいじらない。困ったら調べること。


	//点滅処理は、フォントのみ反転として、TextColorFromInfoVal()の機能として実装
	RECT present;ext_get_source(hwndClockMain,&present);
	/* The native clock mode window has an empty region; the shell clock shows the frame. */
	if (!g_wuiSubOnly && !bWin11NativeClockMod) {
		HDC source = hdcClock;
		POINT origin = {present.left, present.top};
		BOOL complete = TRUE;
		RECT edge;
		COLORREF edgeColor = bWin11Main ? tbe_sample_strip(NULL, hwndClockMain, hwndTaskBarMain, &edge) : CLR_INVALID;
		if (edgeColor != CLR_INVALID) {
			// Keep the shared subclock/detached source intact; compose only the final main crop.
			complete = tbe_copy_frame(&g_tbeFrame, hdcClock, &present, bmi_MainClock.bmiHeader.biHeight < 0);
			if (complete) {
				tbe_write_strip(g_tbeFrame.pixels, g_tbeFrame.size.cx, g_tbeFrame.size.cy, &edge, edgeColor);
				source = g_tbeFrame.dc; origin.x = 0; origin.y = 0;
			}
		}
		// Allocation/copy failure leaves the previous complete visible frame intact.
		if (complete && !fillbackcolor) {
			BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
			MyAlphaBlend(hdc, 0, 0, present.right-present.left, present.bottom-present.top,
				source, origin.x, origin.y, present.right-present.left, present.bottom-present.top, blend);
		}
		else if (complete) {
			BitBlt(hdc, 0, 0, present.right-present.left, present.bottom-present.top,
				source, origin.x, origin.y, SRCCOPY);
		}
	}

	HDC hdcSub = NULL;
	HDC hdcSubBuffer = NULL;
	HBITMAP hbm_tempDIBSection = NULL;
	RGBQUAD* temp_m_color_start = NULL, *temp_m_color_end;

	HBITMAP hbm_tempDIBSection2 = NULL;
	RGBQUAD* temp_m_color_start2 = NULL, *temp_m_color_end2;

	for (int i = 0; i < MAX_SUBSCREEN; i++) {
		if (bEnableSpecificSubClk[i]) {
            if (g_wuiSubOnly && g_wuiSubReady[i]) continue;
            /* Native clock mode: only the WinUI surface feeds the shell clock; no GDI sub clock. */
            if (bWin11Sub && bWin11NativeClockMod) continue;
            RECT source;SIZE frame;
            ext_get_source(hwndClockSubClk[i],&source);
            ext_get_frame(hwndClockSubClk[i],widthSubClock[i],heightSubClock[i],&frame);
            sub_prepare_edge(i);
			hdcSub = NULL;
			hdcSub = GetDC(hwndClockSubClk[i]);		//サブディスプレイの時計が存在するとhdcSubが存在することになる。
			if (hdcSub != NULL)
			{

				if (bWin11Sub && hwndOriginalWin11SubClk[i]) {
					if (IsWindowVisible(hwndOriginalWin11SubClk[i]))
					{
						if (b_DebugLog) writeDebugLog_Win10("[tclock.c][DrawClockSub] Original Win11 Clock on Subscreen is visible -> Hide, Index =", i);
						SetWindowVisible_Win10(hwndOriginalWin11SubClk[i], FALSE);
					}
				}



				if (bSuppressUpdateSubClk[i])
				{
					//HBRUSH tempHbrush;
					//tempHbrush = CreateSolidBrush(RGB(0, 0, 0));
					//SelectObject(hdcSub, tempHbrush);
					PatBlt(hdcSub, 0, 0, widthSubClock[i], heightSubClock[i], BLACKNESS);
					//DeleteObject(tempHbrush);
				}
				else
				{
				//StretchBltは、HALFTONEモード+SRCCOPYでないと画質が落ちるが、その組み合わせだとrgbReservedはすべて0になってしまう。
				//rgbReservedを求めるために、hdcClock_workの赤チャネルを使って別途StretcBltで計算する。


					hdcSubBuffer = CreateCompatibleDC(hdcSub);

					BITMAPINFO bmi = { { sizeof(BITMAPINFO),0,0,1,32,BI_RGB }, };
					bmi.bmiHeader.biWidth = widthSubClock[i];
					bmi.bmiHeader.biHeight = heightSubClock[i];

					hbm_tempDIBSection = CreateDIBSection(hdcSub, &bmi, DIB_RGB_COLORS, (void**)&temp_m_color_start, NULL, 0);
					temp_m_color_end = temp_m_color_start + (widthSubClock[i] * heightSubClock[i]);

					hbm_tempDIBSection2 = CreateDIBSection(hdcSub, &bmi, DIB_RGB_COLORS, (void**)&temp_m_color_start2, NULL, 0);
					temp_m_color_end2 = temp_m_color_start2 + (widthSubClock[i] * heightSubClock[i]);



					SelectObject(hdcSubBuffer, hbm_tempDIBSection);
					SetStretchBltMode(hdcSubBuffer, HALFTONE);
					SetBrushOrgEx(hdcSubBuffer, 0, 0, NULL);
					StretchBlt(hdcSubBuffer, 0, 0, frame.cx, frame.cy, hdcClock_work, source.left, source.top, source.right-source.left, source.bottom-source.top, SRCCOPY);

					SelectObject(hdcSubBuffer, hbm_tempDIBSection2);
					SetStretchBltMode(hdcSubBuffer, HALFTONE);
					SetBrushOrgEx(hdcSubBuffer, 0, 0, NULL);
					StretchBlt(hdcSubBuffer, 0, 0, frame.cx, frame.cy, hdcClock, source.left, source.top, source.right-source.left, source.bottom-source.top, SRCCOPY);

					GdiFlush();
					for (color = temp_m_color_start, color_work = temp_m_color_start2; color < temp_m_color_end; ++color, ++color_work)
					{
						color_work->rgbReserved = color->rgbRed;
					}

					sub_write_edge(i, temp_m_color_start2, widthSubClock[i], heightSubClock[i]);
					BitBlt(hdcSub, 0, 0, frame.cx, frame.cy, hdcSubBuffer, 0, 0, SRCCOPY);

				}

				ReleaseDC(hwndClockSubClk[i], hdcSub);
				DeleteDC(hdcSubBuffer);
				DeleteObject(hbm_tempDIBSection);
				DeleteObject(hbm_tempDIBSection2);
			}
			else {
				if (b_DebugLog)	writeDebugLog_Win10("[tclock.c][DrawClockSub] Clock on SubDisplay Disabled !! ID = ", i);
				DisableSpecificSubClock(i);
			}
		}
	}





	//決してここでRedrawTClockを実行してはいけない！ -> コード内で無限ループになる！！
	//決してここでRedrawMainTaskbarを実行してはいけない！ -> Windows経由で無限ループになる！！

//NG!!!!!	RedrawMainTaskbar();	
}

/*------------------------------------------------
paint graph, added by TTTT
--------------------------------------------------*/
void DrawBarMeter(HWND hwnd, HDC hdc, int wclock, int hclock, int bar_right, int bar_left, int bar_bottom, int bar_top, int value, COLORREF color, BOOL b_Horizontal, BOOL b_ToLeft)
{
	UNREFERENCED_PARAMETER(hwnd);
	//hwndは使われていない。

	RECT barRect;
	HBRUSH hbr;
	int scale;

	if (bar_left > wclock || bar_right > wclock || bar_left <= bar_right) return;
	//if (bar_top >= 0 && bar_top < bar_bottom) return;
	if (bar_top >= hclock - bar_bottom) return;

	if (value < 0) return;

	if (value > 100) value = 100;

	barRect.bottom = hclock - bar_bottom - offsetBottomOfMeter;

	barRect.top = bar_top;

	barRect.left = wclock - bar_left;
	barRect.right = wclock - bar_right;

	if (b_Horizontal)
	{
		scale = barRect.left - barRect.right;
		if (b_ToLeft) {
			barRect.left = barRect.right + (scale * value / 100);
		}else{
			barRect.right = barRect.left - (scale * value / 100);
		}
	}
	else
	{
		scale = barRect.bottom - barRect.top;
		barRect.top = barRect.bottom - (scale * value / 100);
	}

	hbr = CreateSolidBrush(color);
	FillRect(hdc, &barRect, hbr);
	DeleteObject(hbr);
}


/*------------------------------------------------
paint graph, added by TTTT
--------------------------------------------------*/
void DrawBarMeter2(HWND hwnd, HDC hdc, int wclock, int hclock, int bar_right, int bar_left, int bar_bottom, int bar_top, int value, COLORREF color, BOOL b_Horizontal)
{
	UNREFERENCED_PARAMETER(hwnd);
	//hwndは使われていない。

	RECT barRect;
	HBRUSH hbr;
	int scale;

	if (bar_left > wclock || bar_right > wclock || bar_left <= bar_right) return;
	//if (bar_top >= 0 && bar_top < bar_bottom) return;
	if (bar_top >= hclock - bar_bottom) return;

	if (value < 0) return;

	if (value > 100) value = 100;

	barRect.bottom = hclock - bar_bottom - offsetBottomOfMeter;

	//if (bar_top < 0)
	//{
	//	barRect.top = 0;
	//}
	//else
	//{
	//	barRect.top = hclock - bar_top;
	//}

	barRect.top = bar_top;

	barRect.left = wclock - bar_left;
	barRect.right = wclock - bar_right;

	if (b_Horizontal)
	{
		scale = barRect.left - barRect.right;
		barRect.right = barRect.left - (scale * value / 100);
	}
	else
	{
		scale = barRect.bottom - barRect.top;
		barRect.top = barRect.bottom - (scale * value / 100);
	}

	hbr = CreateSolidBrush(color);
	FillRect(hdc, &barRect, hbr);
	DeleteObject(hbr);
}


void ClearGraphData(void) 
{
	for (int i = 0; i < MAXGRAPHLOG; i++)
	{
		recvlog[i] = 0;
		sendlog[i] = 0;
	}
}



/*------------------------------------------------
  paint graph
--------------------------------------------------*/
void DrawGraph(HDC hdc, int xclock, int yclock, int wclock, int hclock)
{
	int i, x, y, d;
	double one_dots = 0, one_dotr = 0;
	int graphSizeS;
	int graphSizeR;
	HPEN penSR, penR, penS;
	HPEN penCU_M = NULL, penCU_H = NULL;


	getGraphVal();

	//int LogDigit = 4;

	if(GraphL>wclock||GraphT>hclock)return;
	xclock+=GraphL;
	yclock+=GraphT;
	wclock-=GraphL + GraphR;
	hclock-=GraphT + GraphB + offsetBottomOfMeter;
	if(wclock > 0 && hclock > 0)
	{
		if (graphMode == 1)	//NET
		{
			penSR = CreatePen(PS_SOLID, 1, ColSR);
			penR = CreatePen(PS_SOLID, 1, ColRecv);
			penS = CreatePen(PS_SOLID, 1, ColSend);
		}
		else 
		{
			penSR = CreatePen(PS_SOLID, 1, ColorCPUGraph2);
			if (bUseBarMeterColForGraph) 
			{
				penR = CreatePen(PS_SOLID, 1, ColorBarMeterCU_Low);
				penCU_M = CreatePen(PS_SOLID, 1, ColorBarMeterCU_Mid);
				penCU_H = CreatePen(PS_SOLID, 1, ColorBarMeterCU_High);
				penS = CreatePen(PS_SOLID, 1, ColorBarMeterGPU);
			}
			else {
				penR = CreatePen(PS_SOLID, 1, ColorCPUGraph);
				penS = CreatePen(PS_SOLID, 1, ColorGPUGraph);
			}
		}
		HGDIOBJ oldPen = SelectObject(hdc, (HGDIOBJ)penSR);

		// Network
		if (graphMode == 1)
		{
			one_dotr = (double)(NetGraphScaleRecv  * 1024);
			one_dots = (double)(NetGraphScaleSend * 1024);
		}
		// CPU
		else if (graphMode == 2)
		{
			one_dotr = (double)100;
			one_dots = (double)100;
		}



		// 横方向
		if ( bGraphTate )
		{
			//one_dotr /= (double)(xclock + wclock);
			//one_dots /= (double)(xclock + wclock);
			one_dotr /= (double)wclock;
			one_dots /= (double)wclock;
			MoveToEx(hdc, (xclock + wclock) - 1, yclock, NULL);
			for(y = yclock;y < (yclock + hclock);y++)
			{
				if (bReverseGraph)
				{
					i = y - yclock;
					d = -1;
				}
				else
				{
					i = (yclock+hclock)-y-1;
					d = 1;
				}
				if(i >= 0 && i < MAXGRAPHLOG)
				{
					if(bLogGraph == TRUE && graphMode == 1)	//NET, Log
					{
						graphSizeS = (int)((LogDigit2 - 1 + log10(sendlog[i]) - log10(NetGraphScaleSend * 1024)) * wclock / LogDigit2);
						graphSizeR = (int)((LogDigit - 1 + log10(recvlog[i]) - log10(NetGraphScaleRecv * 1024)) * wclock / LogDigit);
						//if (graphSizeS < 0)graphSizeS = 0;
						//if (graphSizeR < 0)graphSizeR = 0;
					}
					else
					{
						graphSizeS = (int)(sendlog[i] / one_dots);
						graphSizeR = (int)(recvlog[i] / one_dotr);
					}
					if (graphSizeS < 0)graphSizeS = 0;
					if (graphSizeR < 0)graphSizeR = 0;

					if(GraphType == 1)	//棒グラフ
					{
//						MoveToEx(hdc, (xclock + wclock) - 1, y, NULL);
						MoveToEx(hdc, (xclock + wclock) , y, NULL);

						if (graphMode == 1) {			//Net

							if (graphSizeR > graphSizeS)
							{
								if (graphSizeS >= 0)
								{
									SelectObject(hdc, (HGDIOBJ)penS);
									LineTo(hdc, max((xclock + wclock) - graphSizeS, xclock), y);
								}
								if (graphSizeR > graphSizeS)
								{
									SelectObject(hdc, (HGDIOBJ)penR);
									LineTo(hdc, max((xclock + wclock) - graphSizeR, xclock), y);
								}
							}
							else
							{
								if (graphSizeR >= 0)
								{
									SelectObject(hdc, (HGDIOBJ)penR);
									LineTo(hdc, max((xclock + wclock) - graphSizeR, xclock), y);
								}
								if (graphSizeR < graphSizeS)
								{
									SelectObject(hdc, (HGDIOBJ)penS);
									LineTo(hdc, max((xclock + wclock) - graphSizeS, xclock), y);
								}
							}
						}
						else if (bEnableGPUGraph)	//CPU + GPU
						{
							if (graphSizeR > graphSizeS)
							{
								if (graphSizeS >= 0)
								{
									SelectObject(hdc, (HGDIOBJ)penS);
									LineTo(hdc, max((xclock + wclock) - graphSizeS, xclock), y);
								}
								if (graphSizeR > graphSizeS)
								{
									if (bUseBarMeterColForGraph) {
										if (recvlog[i] >= BarMeterCU_Threshold_High)
										{
											SelectObject(hdc, (HGDIOBJ)penCU_H);
										}
										else if (recvlog[i] >= BarMeterCU_Threshold_Mid)
										{
											SelectObject(hdc, (HGDIOBJ)penCU_M);
										}
										else
										{
											SelectObject(hdc, (HGDIOBJ)penR);
										}
									}
									else {
										SelectObject(hdc, (HGDIOBJ)penR);
									}
									LineTo(hdc, max((xclock + wclock) - graphSizeR, xclock), y);
								}
							}
							else
							{
								if (graphSizeR >= 0)
								{
									if (bUseBarMeterColForGraph) {
										if (recvlog[i] >= BarMeterCU_Threshold_High)
										{
											SelectObject(hdc, (HGDIOBJ)penCU_H);
										}
										else if (recvlog[i] >= BarMeterCU_Threshold_Mid)
										{
											SelectObject(hdc, (HGDIOBJ)penCU_M);
										}
										else
										{
											SelectObject(hdc, (HGDIOBJ)penR);
										}
									}
									else {
										SelectObject(hdc, (HGDIOBJ)penR);
									}
									LineTo(hdc, max((xclock + wclock) - graphSizeR, xclock), y);
								}
								if (graphSizeR < graphSizeS)
								{
									SelectObject(hdc, (HGDIOBJ)penS);
									LineTo(hdc, max((xclock + wclock) - graphSizeS, xclock), y);
								}
							}
						}
						else {			//Only CPU
							if (bUseBarMeterColForGraph) {
								if (totalCPUUsage >= BarMeterCU_Threshold_High)
								{
									SelectObject(hdc, (HGDIOBJ)penCU_H);
								}
								else if (totalCPUUsage >= BarMeterCU_Threshold_Mid)
								{
									SelectObject(hdc, (HGDIOBJ)penCU_M);
								}
								else
								{
									SelectObject(hdc, (HGDIOBJ)penR);
								}
							}
							else {
								SelectObject(hdc, (HGDIOBJ)penR);
							}
							LineTo(hdc, max((xclock + wclock) - graphSizeR, xclock), y);
						}

					}
					else if(GraphType==2)	//折れ線
					{
						if(i<MAXGRAPHLOG)
						{
							if(graphMode==1)	//Net
							{
								int SendThis;
								int RecvThis;
								int SendPrev;
								int RecvPrev;

								if (bLogGraph)
								{
									if (sendlog[i] == 0) SendThis = 0;
									else SendThis = (int)((LogDigit2 - 1 + log10(sendlog[i]) - log10(NetGraphScaleSend * 1024)) * wclock / LogDigit2);
									if (recvlog[i] == 0) RecvThis = 0;
									else RecvThis = (int)((LogDigit - 1 + log10(recvlog[i]) - log10(NetGraphScaleRecv * 1024)) * wclock / LogDigit);
									if (sendlog[i+1] == 0) SendPrev = 0;
									else SendPrev = (int)((LogDigit2 - 1 + log10(sendlog[i + 1]) - log10(NetGraphScaleSend * 1024)) * wclock / LogDigit2);
									if (recvlog[i+1] == 0) RecvPrev = 0;
									else RecvPrev = (int)((LogDigit - 1 + log10(recvlog[i + 1]) - log10(NetGraphScaleRecv * 1024)) * wclock / LogDigit);

									if (SendThis < 0)SendThis = 0;
									if (RecvThis < 0)RecvThis = 0;
									if (SendPrev < 0)SendPrev = 0;
									if (RecvPrev < 0)RecvPrev = 0;
								}
								else
								{
									SendThis = (int)(sendlog[i] / (NetGraphScaleSend * 1024) * wclock);
									RecvThis = (int)(recvlog[i] / (NetGraphScaleRecv * 1024) * wclock);
									SendPrev = (int)(sendlog[i + 1] / (NetGraphScaleSend * 1024) * wclock);
									RecvPrev = (int)(recvlog[i + 1] / (NetGraphScaleRecv * 1024) * wclock);
								}


								MoveToEx(hdc, max(xclock+wclock- SendPrev, xclock),y-d,NULL);
								SelectObject(hdc,(HGDIOBJ)penS);
								LineTo(hdc, max(xclock+wclock - SendThis, xclock),y);
								MoveToEx(hdc, max(xclock+wclock- RecvPrev, xclock),y-d,NULL);
								SelectObject(hdc,(HGDIOBJ)penR);
								LineTo(hdc, max(xclock+wclock- RecvThis, xclock),y);
							}
							else if(graphMode==2)	//CPU
							{
								if (bEnableGPUGraph) {
									MoveToEx(hdc, max((xclock + wclock) - (int)(sendlog[i + 1] / one_dots), xclock), y - d, NULL);
									SelectObject(hdc, (HGDIOBJ)penS);
									LineTo(hdc, max((xclock + wclock) - (int)(sendlog[i] / one_dots), xclock), y);
								}

								MoveToEx(hdc,max((xclock+wclock)-(int)(recvlog[i+1]/one_dotr), xclock),y-d,NULL);
								if (bUseBarMeterColForGraph) {
									if (recvlog[i] >= BarMeterCU_Threshold_High)
									{
										SelectObject(hdc, (HGDIOBJ)penCU_H);
									}
									else if (recvlog[i] >= BarMeterCU_Threshold_Mid)
									{
										SelectObject(hdc, (HGDIOBJ)penCU_M);
									}
									else
									{
										SelectObject(hdc, (HGDIOBJ)penR);
									}
								}
								else {
									SelectObject(hdc, (HGDIOBJ)penR);
								}
								LineTo(hdc,max((xclock+wclock)-(int)(recvlog[i]/one_dotr), xclock),y);

							}
						}
					}
				}
			}
		}

    // 縦方向
		else
		{
			//one_dotr/=(double)(yclock+hclock);
			//one_dots/=(double)(yclock+hclock);
			one_dotr /= (double)hclock;
			one_dots /= (double)hclock;
			for(x = xclock;x < (xclock + wclock);x++)
			{
				if (bReverseGraph)
				{
					i = x - xclock;
					d = -1;
				}
				else
				{
					i = (xclock+wclock)-x-1;
					d = 1;
				}
				if(i >= 0 && i < MAXGRAPHLOG)
				{
					if(bLogGraph == TRUE && graphMode == 1)
					{

						graphSizeS = (int)((LogDigit2 - 1 + log10(sendlog[i]) - log10(NetGraphScaleSend * 1024)) * hclock / LogDigit2);
						graphSizeR = (int)((LogDigit - 1 + log10(recvlog[i]) - log10(NetGraphScaleRecv * 1024)) * hclock / LogDigit);
						//if (graphSizeS < 0)graphSizeS = 0;
						//if (graphSizeR < 0)graphSizeR = 0;
					}
					else
					{
						graphSizeS = (int)(sendlog[i] / one_dots);
						graphSizeR = (int)(recvlog[i] / one_dotr);
					}
					if (graphSizeS < 0)graphSizeS = 0;
					if (graphSizeR < 0)graphSizeR = 0;

					if(GraphType==1)	//棒グラフ
					{
//						MoveToEx(hdc, x, (yclock + hclock) - 1,NULL);
						MoveToEx(hdc, x, (yclock + hclock) , NULL);

						if (graphMode == 1) {		//Net
							if (graphSizeR > graphSizeS)
							{
								if (graphSizeS >= 0)
								{
									SelectObject(hdc, (HGDIOBJ)penS);
									LineTo(hdc, x, max((yclock + hclock) - graphSizeS, yclock));
								}
								if (graphSizeR > graphSizeS)
								{
									SelectObject(hdc, (HGDIOBJ)penR);
									LineTo(hdc, x, max((yclock + hclock) - graphSizeR, yclock));
								}
							}
							else
							{
								if (graphSizeR >= 0)
								{
									SelectObject(hdc, (HGDIOBJ)penR);
									LineTo(hdc, x, max((yclock + hclock) - graphSizeR, yclock));
								}
								if (graphSizeR < graphSizeS)
								{
									SelectObject(hdc, (HGDIOBJ)penS);
									LineTo(hdc, x, max((yclock + hclock) - graphSizeS, yclock));
								}
							}
						}
						else if (bEnableGPUGraph)	//CPU + GPU
						{
							if (graphSizeR > graphSizeS)
							{
								if (graphSizeS >= 0)
								{
									SelectObject(hdc, (HGDIOBJ)penS);
									LineTo(hdc, x, max((yclock + hclock) - graphSizeS, yclock));
								}
								if (graphSizeR > graphSizeS)
								{
									if (bUseBarMeterColForGraph) {
										if (recvlog[i] >= BarMeterCU_Threshold_High)
										{
											SelectObject(hdc, (HGDIOBJ)penCU_H);
										}
										else if (recvlog[i] >= BarMeterCU_Threshold_Mid)
										{
											SelectObject(hdc, (HGDIOBJ)penCU_M);
										}
										else
										{
											SelectObject(hdc, (HGDIOBJ)penR);
										}
									}
									else {
										SelectObject(hdc, (HGDIOBJ)penR);
									}
									LineTo(hdc, x, max((yclock + hclock) - graphSizeR, yclock));
								}
							}
							else
							{
								if (graphSizeR >= 0)
								{
									if (bUseBarMeterColForGraph) {
										if (recvlog[i] >= BarMeterCU_Threshold_High)
										{
											SelectObject(hdc, (HGDIOBJ)penCU_H);
										}
										else if (recvlog[i] >= BarMeterCU_Threshold_Mid)
										{
											SelectObject(hdc, (HGDIOBJ)penCU_M);
										}
										else
										{
											SelectObject(hdc, (HGDIOBJ)penR);
										}
									}
									else {
										SelectObject(hdc, (HGDIOBJ)penR);
									}
									LineTo(hdc, x, max((yclock + hclock) - graphSizeR, yclock));
								}
								if (graphSizeR < graphSizeS)
								{
									SelectObject(hdc, (HGDIOBJ)penS);
									LineTo(hdc, x, max((yclock + hclock) - graphSizeS, yclock));
								}
							}
						}
						else 			//Only CPU
						{
							if (bUseBarMeterColForGraph) {
								if (recvlog[i] >= BarMeterCU_Threshold_High)
								{
									SelectObject(hdc, (HGDIOBJ)penCU_H);
								}
								else if (recvlog[i] >= BarMeterCU_Threshold_Mid)
								{
									SelectObject(hdc, (HGDIOBJ)penCU_M);
								}
								else
								{
									SelectObject(hdc, (HGDIOBJ)penR);
								}
							}
							else {
								SelectObject(hdc, (HGDIOBJ)penR);
							}
							LineTo(hdc, x, max((yclock + hclock) - graphSizeR, yclock));
						}
					}
					else if(GraphType==2)	//折れ線
					{
						if(i<MAXGRAPHLOG)
						{
							if(graphMode==1)	//Net
							{
								int SendThis;
								int RecvThis;
								int SendPrev;
								int RecvPrev;

								if (bLogGraph)
								{
									if (sendlog[i] == 0) SendThis = 0;
									else SendThis = (int)((LogDigit2 - 1 + log10(sendlog[i]) - log10(NetGraphScaleSend * 1024)) * hclock / LogDigit2);
									if (recvlog[i] == 0) RecvThis = 0;
									else RecvThis = (int)((LogDigit - 1 + log10(recvlog[i]) - log10(NetGraphScaleRecv * 1024)) * hclock / LogDigit);
									if (sendlog[i + 1] == 0) SendPrev = 0;
									else SendPrev = (int)((LogDigit2 - 1 + log10(sendlog[i + 1]) - log10(NetGraphScaleSend * 1024)) * hclock / LogDigit2);
									if (recvlog[i + 1] == 0) RecvPrev = 0;
									else RecvPrev = (int)((LogDigit - 1 + log10(recvlog[i + 1]) - log10(NetGraphScaleRecv * 1024)) * hclock / LogDigit);

									if (SendThis < 0)SendThis = 0;
									if (RecvThis < 0)RecvThis = 0;
									if (SendPrev < 0)SendPrev = 0;
									if (RecvPrev < 0)RecvPrev = 0;
								}
								else
								{
									SendThis = (int)(sendlog[i] / (NetGraphScaleSend * 1024) * hclock);
									RecvThis = (int)(recvlog[i] / (NetGraphScaleRecv * 1024) * hclock);
									SendPrev = (int)(sendlog[i+1] / (NetGraphScaleSend * 1024) * hclock);
									RecvPrev = (int)(recvlog[i+1] / (NetGraphScaleRecv * 1024) * hclock);
								}
								MoveToEx(hdc, x - d, max(yclock + hclock - SendPrev, yclock), NULL);
								SelectObject(hdc, (HGDIOBJ)penS);
								LineTo(hdc, x, max(yclock + hclock - SendThis, yclock));
								MoveToEx(hdc, x - d, max(yclock + hclock - RecvPrev, yclock), NULL);
								SelectObject(hdc, (HGDIOBJ)penR);
								LineTo(hdc, x, max(yclock + hclock - RecvThis, yclock));
							}
							else if(graphMode==2)	//CPU
							{
								if (bEnableGPUGraph) {
									MoveToEx(hdc, x - d, max((yclock + hclock) - (int)(sendlog[i + 1] / one_dots), yclock), NULL);
									SelectObject(hdc, (HGDIOBJ)penS);
									LineTo(hdc, x, max((yclock + hclock) - (int)(sendlog[i] / one_dots), yclock));
								}

								MoveToEx(hdc,x-d,max((yclock+hclock)-(int)(recvlog[i+1]/one_dotr), yclock),NULL);
								if (bUseBarMeterColForGraph) {
									if (recvlog[i] >= BarMeterCU_Threshold_High)
									{
										SelectObject(hdc, (HGDIOBJ)penCU_H);
									}
									else if (recvlog[i] >= BarMeterCU_Threshold_Mid)
									{
										SelectObject(hdc, (HGDIOBJ)penCU_M);
									}
									else
									{
										SelectObject(hdc, (HGDIOBJ)penR);
									}
								}
								else {
									SelectObject(hdc,(HGDIOBJ)penR);
								}
								LineTo(hdc,x,max((yclock+hclock)-(int)(recvlog[i]/one_dotr), yclock));

							}
						}
					}
				}
			}
		}
		SelectObject(hdc,oldPen);
		DeleteObject(penSR);
		DeleteObject(penR);
		DeleteObject(penS);
		if ((graphMode == 2) && (bUseBarMeterColForGraph)) {
			if (penCU_M) DeleteObject(penCU_M);
			if (penCU_H) DeleteObject(penCU_H);
		}
	}
}

void getGraphVal()
{
	int i;
	extern double net[];

	if (graphMode == 1)
	{

		for(i=MAXGRAPHLOG-1;i>=0;i--)
		{
			sendlog[i+1]=sendlog[i];
			recvlog[i+1]=recvlog[i];
		}
		sendlog[0] = net[3];
		recvlog[0] = net[2];


	}
	else if (graphMode == 2)
	{
			for(i=MAXGRAPHLOG-1;i>=0;i--)
		{
			sendlog[i+1]=sendlog[i];
			recvlog[i+1]=recvlog[i];
		}
		recvlog[0] = (double)totalCPUUsage;
		sendlog[0] = (double)totalGPUUsage;

		//cpu_u = totalCPUUsage;
		//if (cpu_u >= cpuHigh)
		//{
		//	recvlog[0]=(double)cpu_u;
		//	sendlog[0]=cpuHigh;
		//}
		//else
		//{
		//	recvlog[0]=(double)cpu_u;
		//	sendlog[0]=(double)cpu_u;
		//}
	}
	bGraphRedraw = TRUE;
}




void FillBack(HDC hdcTarget, int width, int height) 
{
	RECT tempRect;
	HBRUSH hbr;
	COLORREF col;


	tempRect.left = 0;
	tempRect.right = width;
	tempRect.top = 0;
	tempRect.bottom = height;



	if (!fillbackcolor)
	{
		if (g_abColorProfile != (IsVertTaskbar(hwndTaskBarMain) ? AB_SIDE : AB_HORIZONTAL)) ab_read_colors();
		if (bAutoBackMatchTaskbar) RefreshAutoBackColors(FALSE, "FillBack");
  // Native border composition is independent of these two background endpoints.
  ab_fill_gradient(hdcTarget, width, height, autoBackColorFirst, autoBackColorSecond,
   ab_get_balance(IsVertTaskbar(hwndTaskBarMain) ? AB_SIDE : AB_HORIZONTAL), IsVertTaskbar(hwndTaskBarMain));
	}
	else
	{
		if (colback == colback2)	
		{
			col = colback;
			hbr = CreateSolidBrush(col);
			FillRect(hdcTarget, &tempRect, hbr);
			DeleteObject(hbr);
		}
		else if ((width == widthWin11Notify) && (grad == 0) && bEnabledWin11Notify)	//横グラデでWin11Notifyのウィンドウの場合は第2色で塗りつぶす
		{
			col = colback2;
			hbr = CreateSolidBrush(col);
			FillRect(hdcTarget, &tempRect, hbr);
			DeleteObject(hbr);
		}
		else
		{
			COLORREF col2;

			col = colback;
			col2 = colback2;

			GradientFillBack(hdcTarget, width, height, col, col2, grad);
		}
	}

}



//使われていない。適当なタイミングで消す。
/*------------------------------------------------
  paint background of clock
--------------------------------------------------*/
void FillClock()
{
	RECT tempRect;
	HBRUSH hbr;
	COLORREF col;


	tempRect.left = 0;
	tempRect.right = widthMainClockFrame;
	tempRect.top = 0;
	tempRect.bottom = heightMainClockFrame;



	if (!fillbackcolor)
	{
		//以前はここに時計背景をhdcClockに収容してその上に書き込むコードがあったが、2021年10月時点で機能しないものになっている。
		//Windowsのタスクバー構造が完全に変わっていてその方式が復活する可能性はないので、削除
		//透明化は、時計のビットマップを透過合成対応にして実現している。
	}
	else 
	{
		if (colback == colback2)
		{
			col = colback;
			hbr = CreateSolidBrush(col);
			FillRect(hdcClock, &tempRect, hbr);
			DeleteObject(hbr);
		}
		else
		{
			COLORREF col2;

			col = colback;
			col2 = colback2;

			GradientFillBack(hdcClock, widthMainClockFrame, heightMainClockFrame, col, col2, grad);
		}
	}
}

// TClockの中身のサイズを計算
// OnCalcRectのオリジナルコードを引継ぎ
// 時計エリアより小さい場合の補正を含まない。正しい描画領域を決めるには
// CalcMainClockSize()を呼ぶこと。この関数も呼ばれた上で、時計エリアに合うように適切な補正がなされる。
// この関数だけ呼ぶと、widthMainClockContent, heightMainClockContentはタスクバー幅(縦タスクバー)やタスクバー高さ(横タスクバー)より小さくなってしまうので、
// 直接呼ばないこと。
void CalcMainClockContentSize(void)
{
	SYSTEMTIME t;
	int beat100 = 0;
	LONG w, h;
	HDC hdc;
	HGDIOBJ hOldFont = NULL;
	TEXTMETRIC tm;
	WCHAR sW[4096]; WCHAR *pw, *spW;
	char s_info[4096];
	TC_FORMAT_SPANS formatSpans;
	BOOL styleMatched = FALSE;
	BOOL useStyledSize = FALSE;
	SIZE sz;
	int hf;
	int styleExtent = 0;
	int stylePadding = 0;


	hdc = GetDC(hwndClockMain);

	if (hFon) hOldFont = SelectObject(hdc, hFon);	//ここでフォントを設定している。
	GetTextMetrics(hdc, &tm);

	GetDisplayTime(&t, nDispBeat ? (&beat100) : NULL);
	ZeroMemory(s_info, sizeof(s_info));
	ZeroMemory(&formatSpans, sizeof(formatSpans));
	if (g_formatW) {
		if (g_formatStyleRules.enabled || fbr_active()) fs_format_frame(sW, _countof(sW), s_info, &t, beat100, g_formatW, &formatSpans);
		else MakeFormatW(sW, _countof(sW), s_info, &t, beat100, g_formatW);
	} else {
		sW[0] = L'\0';
	}

	pw = sW; w = 0; h = 0;
	hf = tm.tmHeight - tm.tmInternalLeading;
	if (!formatSpans.overflow &&
		FormatStyleBuildRuns(hdc, sW, s_info, &formatSpans, &styleMatched) && styleMatched &&
		FormatStyleLayoutRuns(hdc, sW, 0, 0, 0, 0, &w, &h)) {
		int runIndex;
		useStyledSize = TRUE;
		for (runIndex = 0; runIndex < g_formatStyleRunCount; runIndex++) {
			const TC_FS_DRAW_RUN* run = &g_formatStyleRuns[runIndex];
			int extent = run->style.border ? 1 : 0;
			if (run->style.shadow && extent < run->style.shadowRange) extent = run->style.shadowRange;
			if (styleExtent < extent) styleExtent = extent;
			if (stylePadding < run->metrics.tmAveCharWidth) stylePadding = run->metrics.tmAveCharWidth;
		}
	}
	while (!useStyledSize && *pw)
	{
		spW = pw;
		while (*pw && *pw != L'\r') pw++;
		if (*pw == L'\r') { *pw = L'\0'; pw += 2; }
		if (ClockGetTextExtentCompatW(hdc, spW, (int)wcslen(spW), &sz) == 0)
			sz.cx = (LONG)wcslen(spW) * tm.tmAveCharWidth;
		if (w < sz.cx) w = sz.cx;
		h += hf; if (*pw) h += 2 + dlineheight;
	}

	if (nAnalogClockUseFlag == ANALOG_CLOCK_USE)
	{
		if (nAnalogClockPos != ANALOG_CLOCK_POS_MIDDLE) {
			w += sizeAClock.cx;
		}
	}

	w += (useStyledSize && stylePadding > 0 ? stylePadding : tm.tmAveCharWidth) * 2;
	w += dwidth;
	h += hf / 2 + dheight;
	if (useStyledSize && styleExtent > 0)
	{
		h += styleExtent; w += styleExtent;
	}
	else if (bClockShadow)
	{
		h += nShadowRange; w += nShadowRange;
	}
	if (g_formatStyleRules.enabled || fbr_active()) {
		if (w < g_formatStyleWidthWatermark) w = g_formatStyleWidthWatermark;
		if (h < g_formatStyleHeightWatermark) h = g_formatStyleHeightWatermark;
	}
	if (h < 4) h = 4;
	{
		LONG renderWidth, renderHeight;
		if (rrt_measure(&renderWidth, &renderHeight)) {
			w = renderWidth;
			h = renderHeight;
		}
	}

//	if (hFon) SelectObject(hdc, hOldFont);		//この先ずっとTClockが稼働するので、戻さなくてよい。
	ReleaseDC(hwndClockMain, hdc);



	if (g_bVertTaskbar) h += ext_get_slot();
	else w += ext_get_slot();
	widthMainClockContent = w;
	heightMainClockContent = h;

	//タスクバー領域より小さい場合には修正する。
	if (g_bVertTaskbar) 
	{
		if (widthMainClockContent < widthMainClockFrame) widthMainClockContent = widthMainClockFrame;	//縦タスクバーより幅が狭い場合には幅をタスクバーにあわせる。
	}
	else {
		if (heightMainClockContent < heightMainClockFrame) heightMainClockContent = heightMainClockFrame; //横タスクバーより高さが狭い場合には高さをタスクバーにあわせる
	}

	if (b_DebugLog) {
		writeDebugLog_Win10("[tclock.c][CalcMainClockContentSize] Clock Content Width = ", w);
		writeDebugLog_Win10("[tclock.c][CalcMainClockContentSize] Clock Content Height = ", h);
	}

}

// TClockの収容フレームサイズを計算
// CalcMainClockCOntetSizeを呼ぶので
// 時計のコンテンツのサイズも計算することになる。
// タスクバー方向の判定も行う。
// FrameはContentと同じか小さい
// 縦型の場合は高さは常に同じで、幅はContentの右が切れる(Frameは左から切れ目まで)可能性がある。
// 横型の場合は幅は常に同じで、下はContentの下が切れる(Frameは上から切れ目まで)可能性がある。
void CalcMainClockSize(void)
{
	RECT tempRect;

	g_bVertTaskbar = IsVertTaskbar(hwndTaskBarMain);

	if (!GetWindowRect(hwndTaskBarMain, &tempRect)) return;
	if (tempRect.right <= tempRect.left || tempRect.bottom <= tempRect.top) return;
	// Content minimums must use the current taskbar thickness, not the previous orientation.
	if (g_bVertTaskbar) widthMainClockFrame = tempRect.right - tempRect.left;
	else heightMainClockFrame = tempRect.bottom - tempRect.top;
	CalcMainClockContentSize();

	if (g_bVertTaskbar) {
		widthMainClockFrame = tempRect.right - tempRect.left;
		heightMainClockFrame = heightMainClockContent;
	}
	else {
		widthMainClockFrame = widthMainClockContent;

		//Win11Type2でWin11の時計より小さくならないようにする。-->表示はOKだがタスクトレイオーバーフローのクリックが別のトレイアイコンに届くのを避けるため必要
		//if (bWin11Main && (Win11Type == 2)) {
		//	int widthMinimum = defaultWin11ClockWidth + defaultWin11NotificationWidth; // +10;		//10ドット分は、クリックでメニューが開けるように。
		//	if (bEnabledWin11Notify) {
		//		widthMinimum -= widthWin11Notify;
		//	}

		//	if (widthMainClockFrame < widthMinimum)
		//	{
		//		widthMainClockFrame = widthMinimum;
		//	}
		//}

		heightMainClockFrame = tempRect.bottom - tempRect.top;
	}

	/* Status values: write only when the measured size changed since the last write. */
	{
		static int writtenWidth = -1, writtenHeight = -1;
		if (widthMainClockFrame != writtenWidth &&
			SetMyRegLong("Status_DoNotEdit", "ClockWidth", widthMainClockFrame)) writtenWidth = widthMainClockFrame;
		if (heightMainClockFrame != writtenHeight &&
			SetMyRegLong("Status_DoNotEdit", "ClockHeight", heightMainClockFrame)) writtenHeight = heightMainClockFrame;
	}

	if (b_DebugLog) {
		writeDebugLog_Win10("[tclock.c][CalcMainClockContentSize] Clock Frame Width = ", widthMainClockFrame);
		writeDebugLog_Win10("[tclock.c][CalcMainClockContentSize] Clock Frame Height = ", heightMainClockFrame);
	}

}

void UpdateSysRes(BOOL bbattery, BOOL bmem, BOOL bnet, BOOL bhdd, BOOL bcpu, BOOL bvol, BOOL bgpu, BOOL btemp)
{



//	if (b_DebugLog) writeDebugLog_Win10("[tclock.c] UpdateSysRes called. ", 999);

	if (bTimerAdjust_SysInfo)
	{
		bTimerAdjust_SysInfo = FALSE;
		SetTimer(hwndClockMain, IDTIMERDLL_SYSINFO, TimerCountForSec, NULL);
	}

	if(bbattery)
	{
		iBatteryLife = GetBatteryLifePercent();

		if (iBatteryLife > 100 && b_BatteryLifeAvailable)
		{
			b_BatteryLifeAvailable = FALSE;
			SetMyRegLong("Status_DoNotEdit", "BatteryLifeAvailable", 0);
			if (b_UseBarMeterBL)
			{
				b_UseBarMeterBL = FALSE;
				SetMyRegLong("BarMeter", "UseBarMeterBL", 0);
			}
			bGetBattery = FALSE;
		}
	}



	if(bmem)
	{
		msMemory.dwLength = sizeof(msMemory);
		GlobalMemoryStatusEx(&msMemory);
	}

	if(bvol)
	{
		getMasterVolume_Win10();
	}


	//if(bpermon || bcpu)
	//{
	//	PerMoni_get();
	//}
	if (bcpu)
	{
		UpdateCpuClock();
		PerMoni_get();
	}

	if (bgpu)
	{
		GPUMoni_get();
	}

	if(bnet)
	{
		Net_get();
	}

	if(bhdd)
	{
		Hdd_get();
		DiskRate_get();
	}

	if (btemp)
	{
		pdhTemperature = TempMoni_get(indexSelectedThermalZone);
	}

	if (b_DebugLog) writeDebugLog_Win10("[tclock.c] UpdateSysRes finished. ", 999);


}

void OntimerCheckNetStat_Win10(HWND hwnd)
{
	UNREFERENCED_PARAMETER(hwnd);

	//if (b_DebugLog) writeDebugLog_Win10("[tclock.c] OntimerCheckNetStat_Win10 called. ", 999);

	if (bTimerAdjust_NetStat)
	{
		bTimerAdjust_NetStat = FALSE;
		SetTimer(hwndClockMain, IDTIMERDLL_CHECKNETSTAT, TimerCountForSec, NULL);
		//if (b_DebugLog) writeDebugLog_Win10("[OntimerCheckNetStat_Win10] IDTIMERDLL_CHECKNETSTAT was Adjusted with offset(ms) :", OFFSETMS_TIMER_NETSTAT);
	}


	if (!b_CompactMode)
	{
		net_poll_connection(TRUE);
	}

}

//added by TTTT 20200914
void GetTimeZoneBias_Win10(void)
{
	TIME_ZONE_INFORMATION tzi;
	DWORD dw;

	memset(&tzi, 0, sizeof(tzi));
	dw = GetTimeZoneInformation(&tzi);
	if (dw == TIME_ZONE_ID_STANDARD)
	{
		currentTimeZoneBiasMin = (int)tzi.StandardBias;
	}
	if (dw == TIME_ZONE_ID_DAYLIGHT)
	{
		currentTimeZoneBiasMin = (int)tzi.DaylightBias;
	}
	else {
		currentTimeZoneBiasMin = (int)tzi.Bias;
	}


//	currentTimeZoneBiasMin = (int)tzi.Bias;
	if (b_DebugLog) writeDebugLog_Win10("[tclock.c][GetTimeZoneBias_Win10] currentTimeZoneBiasMin = ", currentTimeZoneBiasMin);

}

// Added by TTTT for Win10AU (WIN10RS1) compatibility
// Imported from TClockLight-tclocklight-kt160911, dll/Wndproc.c
/*------------------------------------------------
subclass procedure of the tray
--------------------------------------------------*/
LRESULT CALLBACK SubclassTrayProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
	UNREFERENCED_PARAMETER(hwnd);
	UNREFERENCED_PARAMETER(uIdSubclass);
	UNREFERENCED_PARAMETER(dwRefData);
	//このコード内ではhwndがhwndTrayMainであり、他の多くの場合(hwnd=hwndClockMain)と異なるなので注意すること！
	//タスクトレイはメインのタスクバーにしか存在しないので、それ以外には使えないコールバック関数になっている。

//	if (b_DebugLog)writeDebugLog_Win10("[tclock.c][SubclassTrayProc] Window Message was recevied, message = ", message);

	switch (message)
	{
		case (WM_USER + 100):	//1124
		{
			if (b_DebugLog)writeDebugLog_Win10("[tclock.c][SubclassTrayProc] WM_USER + 100 (1124) recevied.", 999);

			// 再配置前に親ウィンドウから送られ、サイズを返すメッセージ。
			// DefSubClassTrayProc()を呼ぶとLRESULT形式で、Windows標準時計が入った場合のサイズが帰ってくるので、
			// 改造した場合のサイズに差し替えて戻す。
			// 正しい値を返さないとタスクトレイのサイズがおかしくなる。

			LRESULT ret;

			ret = DefSubclassProc(hwnd, message, wParam, lParam);




			if (g_bVertTaskbar)
			{
				SIZE frame;ext_get_frame(hwndClockMain,widthMainClockFrame,heightMainClockFrame,&frame);
				ret = MAKELONG(LOWORD(ret),
					HIWORD(ret) + frame.cy - prevHeightMainClock);
			}
			else
			{
				SIZE frame;ext_get_frame(hwndClockMain,widthMainClockFrame,heightMainClockFrame,&frame);
				ret = MAKELONG(LOWORD(ret) + frame.cx - prevWidthMainClock,
					HIWORD(ret));
			}

			if (b_DebugLog)
			{
				writeDebugLog_Win10("[tclock.c][SubclassTrayProc] Returned Width =", LOWORD(ret));
				writeDebugLog_Win10("[tclock.c][SubclassTrayProc] Returned Height =", HIWORD(ret));
			}

			return ret;
		}
		//		case (WM_NCCALCSIZE):	//サブウィンドウクロックやWin11のSubClassTrayProc_Win11には届くが、Win10のトレイにはこのメッセージは来ない
		case WM_NOTIFY:
		{
			// 再配置が発生したら親ウィンドウから送られる。
			// DefSubClassTrayProc()を呼ぶとLRESULT形式で返答すべきコード帰ってくるので、そのまま戻せばOKのようだ。
			// この時点で時計は強制的に標準Windows時計のサイズに変更されて、タスクトレイ左上基準にアイテムが並んだ状態(トレイのサイズ自体はWM_USER+100に正しく返していれば確保されている)。
			// hwndClockMainのサイズを改造後サイズに修正して、通知領域などの場所を修正する必要あり(SetMainClockOnTasktrayを呼ぶ。

			LRESULT ret;
			NMHDR *nmh = (NMHDR*)lParam;

			//if (b_DebugLog)
			//{
			//	writeDebugLog_Win10("[tclock.c][SubclassTrayProc] WM_NOTIFY(78) received, with code =", nmh->code);
			//}

			if (nmh->code != PGN_CALCSIZE) break;

			ret = DefSubclassProc(hwnd, message, wParam, lParam);	//hwndを明示したが、機能は同じ。

			if (b_DebugLog)writeDebugLog_Win10("[tclock.c][SubclassTrayProc] SetMainClockOnTasktray called, initiated by WM_NOTIFY(78) + PGN_CALCSIZE.", 999);

			SetMainClockOnTasktray();

			return ret;
		}
		case WM_NCDESTROY:
		{
			RemoveWindowSubclass(hwnd, SubclassTrayProc, SUBCLASSTRAY_ID);
			if (hwndTraySubclassMain == hwnd) {
				hwndTraySubclassMain = NULL;
			}
			return DefSubclassProc(hwnd, message, wParam, lParam);
		}
	}

	return DefSubclassProc(hwnd, message, wParam, lParam);
}

void GetPrevMainClockSize(void)
{
	RECT tempRect;

	GetWindowRect(hwndClockMain, &tempRect);
	prevWidthMainClock = tempRect.right - tempRect.left;
	prevHeightMainClock = tempRect.bottom - tempRect.top;

	if (b_DebugLog)
	{
		writeDebugLog_Win10("[tclock.c][GetPrevMainClockSize] prevWidthMainClock =", prevWidthMainClock);
		writeDebugLog_Win10("[tclock.c][GetPrevMainClockSize] prevHeightMainClock =", prevHeightMainClock);
	}

}

void SetTClockFont()
{
	if (hdcClock) {
		if (hFon) SelectObject(hdcClock, hFon);
	}

	if (hdcClock_work) {
		if (hFonWork) SelectObject(hdcClock_work, hFonWork);
		else if (hFon) SelectObject(hdcClock_work, hFon);
	}
}

// Added by TTTT for Win10AU (WIN10RS1) compatibility
// Imported from TClockLight-tclocklight-kt160911, dll/Wndproc.c
/*------------------------------------------------
Rearrange the notify area
--------------------------------------------------*/
void SetMainClockOnTasktray(void)
{
	RECT tempRect;
	//この関数はSubClassTrayProcのWM_NOTIFYからしか呼ばれない(状態を維持すること！)。





	//Win10におけるタスクトレイ内再配置の方法
	//タスクトレイ内では左上を(0,0)としてアイテムが並べられていて、この時点で時計(hwndClockMain)の左上の座標は正しい
	//(ただしSubClassTrayProcのWM_USER + 100に対する返答で正しく答えていれば)ので,時計を移動する必要はない。
	//しかしサイズはWindows標準の時計サイズに強制的に狭められている(=origClockWidth,origClockHeight)。
	//タスクバー高さ等で微妙に変わるので注意が必要だが、この関数コールの直前にSubClassTrayProc内で取得できているはず)。
	//トレイ全体幅と最新のorigClockHeigt, origClockWidthを加味した値を正しく戻していればぴったり収まるはず。
	//TClockのサイズを修正すると、それより左(or下)にあるトレイ内の構造を再配置してやる必要がある。
	//この操作で正しく収まらなければ、SubClassTrayProcのWM_USER + 100に対する戻ち値(要求するタスクトレイサイズ)が間違っている。


	//初回起動時以外は、g_OriginalClockWidth, g_OriginalClockHeightが正しい値が保持されていると期待される。


	if (b_DebugLog) writeDebugLog_Win10("[tclock.c] SetMainClockOnTasktray called. ", 999);
	POINT pos, shift;
	HWND tempHwnd;


	//確保すべき時計のサイズを取得
	GetPrevMainClockSize();
	CalcMainClockSize();
	SIZE frame;ext_get_frame(hwndClockMain,widthMainClockFrame,heightMainClockFrame,&frame);

	//通知ボタン、デスクトップ表示ボタンの移動すべき距離を計算
	shift.x = frame.cx - prevWidthMainClock;
	shift.y = frame.cy - prevHeightMainClock;


	//サイズとしてClockFrameを使うと実際見えているサイズのビットマップを作ることになる。
	SetWindowPos(hwndClockMain, NULL, 0, 0, frame.cx, frame.cy,
		SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOZORDER | SWP_NOSENDCHANGING);

	//各種処理のためメインクロック位置を更新
	GetWindowRect(hwndClockMain, &tempRect);
	posXMainClock = tempRect.left;


	//通知ボタン、デスクトップ表示ボタンを移動
	tempHwnd = FindWindowEx(hwndTrayMain, NULL, "TrayButton", NULL);
	if (tempHwnd)
	{
		pos.x = 0;
		pos.y = 0;
		MapWindowPoints(tempHwnd, hwndTrayMain, &pos, 1);
		if (g_bVertTaskbar) {
			pos.y += shift.y;
		}
		else {
			pos.x += shift.x;
		}
		SetWindowPos(tempHwnd, NULL, pos.x, pos.y, 0, 0,
			SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOSENDCHANGING);
	}


	tempHwnd = FindWindowEx(hwndTrayMain, NULL, "TrayShowDesktopButtonWClass", NULL);
	if (tempHwnd)
	{
		pos.x = 0;
		pos.y = 0;
		MapWindowPoints(tempHwnd, hwndTrayMain, &pos, 1);
		if (g_bVertTaskbar) {
			pos.y += shift.y;
		}
		else {
			pos.x += shift.x;
		}
		SetWindowPos(tempHwnd, NULL, pos.x, pos.y, 0, 0,
			SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOSENDCHANGING);
	}


	//サイズ更新したら、hdcClockを作り直すようにする。
	CreateClockDC();

	//	SetAllSubClocks();	//メインクロックの状態が変わったら、毎回サブクロックも反映させる必要あり。
	//->すぐに実行するとうまく行かない＆処理が繰り返されるのでディレイで実行
	if (bEnableSubClks) {
		SetTimer(hwndClockMain, IDTIMERDLL_DELEYED_RESPONSE, 500, NULL);
	}
}

void CheckPixel_Win10(int posX, int posY)
{
	RECT tempRect;
	HWND tempHwnd = NULL;
	HDC tempDC = NULL;
	COLORREF tempCol;

	tempHwnd = GetDesktopWindow();	//GetDesktopWindow()がデスクトップ
	GetWindowRect(tempHwnd, &tempRect);
	tempDC = GetDC(tempHwnd);
	if (tempDC) {
		tempCol = GetPixel(tempDC, posX, posY);

		if (b_DebugLog) {
			writeDebugLog_Win10("[tclock.c][GetPixelForCheck_Win10] posX =", posX);
			writeDebugLog_Win10("[tclock.c][GetPixelForCheck_Win10] posY =", posY);
			writeDebugLog_Win10("[tclock.c][GetPixelForCheck_Win10] red =", GetRValue(tempCol));
			writeDebugLog_Win10("[tclock.c][GetPixelForCheck_Win10] green =", GetGValue(tempCol));
			writeDebugLog_Win10("[tclock.c][GetPixelForCheck_Win10] blue =", GetBValue(tempCol));
		}

		ReleaseDC(tempHwnd, tempDC);
	}
}



void GetTaskbarColor_Win11Type2(BOOL bBoundary)	//bBoundary == TRUEだとTClockの境界付近、FALSEだど左端
{
	RECT tempRect;
	//extern BOOL b_ShowingTClockBarWin11;
	//if (b_ShowingTClockBarWin11)return;

	if (bSuppressGetTaskbarColor_Win11Type2) {
		bSuppressGetTaskbarColor_Win11Type2 = FALSE;
		return;
	}


	HWND tempHwnd = NULL;
	HDC tempDC = NULL;
	int posX, posY;

	GetWindowRect(hwndTaskBarMain, &tempRect);
	if (bBoundary) {
		posX = (posXMainClock < 10 ? 0 : (posXMainClock - 10));
	}
	else {
		posX = 0;
	}
	posY = tempRect.top;


	tempHwnd = GetDesktopWindow();	//GetDesktopWindow()がデスクトップ
	GetWindowRect(tempHwnd, &tempRect);
	tempDC = GetDC(tempHwnd);
	if (tempDC) {
//		originalColorTaskbar = GetPixel(tempDC, tempRect.left, tempRect.bottom - 1);	// bottom, rightは 1 引かないとはみ出てCLR_INVALIDになる。
//		originalColorTaskbarEdge = GetPixel(tempDC, tempRect.left, tempRect.bottom - originalHeightTaskbar);	// Taskbar上端1ドットだけ色が違う・・・

		originalColorTaskbar = GetPixel(tempDC, posX, tempRect.bottom - 1);	// bottom, rightは 1 引かないとはみ出てCLR_INVALIDになる。
		originalColorTaskbarEdge = GetPixel(tempDC, posX, posY);	// Taskbar上端1ドットだけ色が違う。

		ReleaseDC(tempHwnd, tempDC);

		if (b_DebugLog)writeDebugLog_Win10("[tclock.c][GetTaskbarColor_Win11Type2] originalColorTaskbar =", (int)originalColorTaskbar);
		if (b_DebugLog)writeDebugLog_Win10("[tclock.c][GetTaskbarColor_Win11Type2] originalColorTaskbarEdge =", (int)originalColorTaskbarEdge);

		if (originalColorTaskbar == CLR_INVALID) {
			if (b_DebugLog)writeDebugLog_Win10("[tclock.c][GetTaskbarColor_Win11Type2] Failed to get originalColorTaskbar", 999);
			originalColorTaskbar = RGB(0, 0, 0);
		}

		if (originalColorTaskbarEdge == CLR_INVALID) {
			if (b_DebugLog)writeDebugLog_Win10("[tclock.c][GetTaskbarColor_Win11Type2] Failed to get originalColorTaskbarEdge", 999);
			originalColorTaskbarEdge = RGB(0, 0, 0);
		}
	}
	else {
//		if (b_DebugLog)writeDebugLog_Win10("[tclock.c][GetTaskbarColor_Win11Type2] Failed to get HDC for Taskbar", 999);
	}
}

void GetTaskbarSize(void)
{
	RECT tempRect;

	GetWindowRect(hwndTaskBarMain, &tempRect);

	posXTaskbar = tempRect.left;
	posYTaskbar = tempRect.top;

	widthTaskbar = tempRect.right - tempRect.left;
	heightTaskbar = tempRect.bottom - tempRect.top;

	if (b_DebugLog){
		writeDebugLog_Win10("[tclock.c][GetTaskbarSize] widthTaskbar =", widthTaskbar);
		writeDebugLog_Win10("[tclock.c][GetTaskbarSize] heightTaskbar =", heightTaskbar);
	}

	if (heightTaskbar == 0) {
		if (b_DebugLog) writeDebugLog_Win10("[tclock.c][GetTaskbarSize] Failed to Get heightTaskbar. TClock will not work correctly....", 999);
		heightTaskbar = 48;	//万が一0だった場合に100%の場合の値を入れる。そうしないと処理がループする。とはいえこうなると正常動作しない。
	}


}

// Added by TTTT for Win10AU (WIN10RS1) compatibility
// Imported from TClockLight-tclocklight-kt160911, dll/Wndproc.c
/*------------------------------------------------
vertical taskbar ?
--------------------------------------------------*/
BOOL IsVertTaskbar(HWND temphwndTaskBarMain)
{
	RECT tempRect;

	GetWindowRect(temphwndTaskBarMain, &tempRect);
	return (tempRect.bottom - tempRect.top) > (tempRect.right - tempRect.left);

}

/*------------------------------------------------
　SafeMode判定と起動時刻(Tick)保存
 --------------------------------------------------*/
void ResolveRecoveryStartupState(void)
{
	BOOL pendingOnce;
	BOOL safeModePersisted;
	BOOL lastExitUser;

	lastExitUser = GetMyRegLong("Status_DoNotEdit", "LastExitUser", 0) ? TRUE : FALSE;
	pendingOnce = GetMyRegLong("Status_DoNotEdit", "SafeModePendingOnce", FALSE) ? TRUE : FALSE;
	safeModePersisted = GetMyRegLong("Status_DoNotEdit", "SafeMode", FALSE) ? TRUE : FALSE;

	if (lastExitUser) {
		SetMyRegLong("Status_DoNotEdit", "LastExitUser", 0);
		SetMyRegLong("Status_DoNotEdit", "CountAutoRestart", 0);
		SetMyRegLong("Status_DoNotEdit", "LastLaunchTimeStamp", 0);
		SetMyRegLong("Status_DoNotEdit", "SafeModePendingOnce", 0);
		SetMyRegLong("Status_DoNotEdit", "ExcessNetProfiles", FALSE);
		pendingOnce = FALSE;
		if (b_DebugLog) writeDebugLog_Win10("[tclock.c] Recovery startup skipped due to user exit", 999);
	}

	b_SafeMode = pendingOnce || safeModePersisted;
	SetMyRegLong("Status_DoNotEdit", "SafeModePendingOnce", FALSE);
	if (b_SafeMode) {
		SetMyRegLong("Status_DoNotEdit", "CountAutoRestart", 0);
		SetMyRegLong("Status_DoNotEdit", "LastLaunchTimeStamp", 0);
	}

	b_ExcessNetProfiles = FALSE;
	SetMyRegLong("Status_DoNotEdit", "ExcessNetProfiles", FALSE);
	b_DebugLog = GetMyRegLong(NULL, "DebugLog", FALSE);

	if (b_DebugLog) writeDebugLog_Win10("[tclock.c] Recovery startup active = ", b_SafeMode);


}


COLORREF MyColorTT_Core(int iCPU)
{
	COLORREF returnvalue = ColorBarMeterCore_Low;
	if (iCPU > 66)
	{
		returnvalue = ColorBarMeterCore_High;
	}
	else if (iCPU > 33)
	{
		returnvalue = ColorBarMeterCore_Mid;
	}
	else if (iCPU > 0)
	{
		returnvalue = ColorBarMeterCore_Low;
	}
	return returnvalue;
}

COLORREF MyColorTT_GU(void)
{
	return ColorBarMeterGPU;
}

COLORREF MyColorTT_CU(void)
{
	COLORREF returnvalue = ColorBarMeterCU_Low;
	if (totalCPUUsage >= BarMeterCU_Threshold_High)
	{
		returnvalue = ColorBarMeterCU_High;
	}
	else if (totalCPUUsage >= BarMeterCU_Threshold_Mid)
	{
		returnvalue = ColorBarMeterCU_Mid;
	}
	else
	{
		returnvalue = ColorBarMeterCU_Low;
	}
	return returnvalue;
}

COLORREF MyColorTT_VL(void)
{
	COLORREF returnvalue = ColorBarMeterVL;
		if (muteStatus)
		{
			returnvalue = ColorBarMeterVL_Mute;
		}
		else
		{
			returnvalue = ColorBarMeterVL;
		}
		return returnvalue;
}

COLORREF MyColorTT_BL(void)
{
	COLORREF returnvalue = ColorBarMeterBL_Low;

	if (b_Charging)
	{
		returnvalue = ColorBarMeterBL_Charge;
	}
	else if (iBatteryLife >= BarMeterBL_Threshold_High)
	{
		returnvalue = ColorBarMeterBL_High;
	}
	else if (iBatteryLife >= BarMeterBL_Threshold_Mid)
	{
			returnvalue = ColorBarMeterBL_Mid;
	}
	else if (iBatteryLife > 0)
	{
		returnvalue = ColorBarMeterBL_Low;
	}


	return returnvalue;
}

//Ver4.0.4現在利用していない
void checkDisplayStatus_Win10(void)
{
	DWORD dwFlags = 1;
	int iDevNum = 0;
	int activeDevNum = 0;
	int lastActiveDevNum = 0;
	BOOL primaryDevFlag[32];
	DISPLAY_DEVICE myDisplayDevice;
	myDisplayDevice.cb = sizeof(DISPLAY_DEVICE);

	if (b_DebugLog) writeDebugLog_Win10("checkDisplayStatus_Win10 called", 999);


	while (EnumDisplayDevices(NULL, iDevNum, &myDisplayDevice, dwFlags))
	{
		iDevNum++;

		if (myDisplayDevice.StateFlags & DISPLAY_DEVICE_ACTIVE)
		{
			activeDevNum++;
			lastActiveDevNum = iDevNum;
		}

		if (myDisplayDevice.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE)
		{
			primaryDevFlag[iDevNum] = TRUE;
		}
		else
		{
			primaryDevFlag[iDevNum] = FALSE;
		}


	}

}

static void NormalizeUtf8InPlaceNoWriteback(char* value, int valueBytes)
{
	WCHAR wbuf[MAX_PATH];
	char utf8[MAX_PATH];
	if (!value || valueBytes <= 0 || value[0] == '\0') return;
	if (tc_utf8_to_utf16(value, wbuf, (int)(sizeof(wbuf) / sizeof(wbuf[0]))) <= 0) return;
	if (tc_utf16_to_utf8(wbuf, utf8, (int)sizeof(utf8)) <= 0) return;
	lstrcpyn(value, utf8, valueBytes);
}

void RestartTClockFromDLL(void)
{
	HWND hwndExeMain;
	if (g_clkEnding) return;

	if (b_DebugLog) writeDebugLog_Win10("TClock will be restarted ...", 999);

	SetMyRegLong("Status_DoNotEdit", "LastLaunchTimeStamp", 0);
	/* Prevent WM_DESTROY auto-restart from launching a second child process. */
	bAutoRestart = FALSE;
	hwndExeMain = hwndTClockExeMain;
	EndClock();
	/* Hand restart ownership to the EXE only after DLL teardown completes. */
	if (IsWindow(hwndExeMain)) {
		PostMessage(hwndExeMain, WM_USER + 2, 1, 0);
	}
}

BOOL IsHoliday_Win10(SYSTEMTIME* pt)
{
	/* Japanese holidays only; closure days do not count as holidays here. */
	if (b_English || !pt) return FALSE;
	return TcHolidayFind((int)pt->wYear, (int)pt->wMonth, (int)pt->wDay, NULL) == TC_HOLIDAY_PUBLIC;
}


void SetWindowVisible_Win10(HWND targetHWND, BOOL bVisibility)
{
	if (b_DebugLog) writeDebugLog_Win10("[tclock.c]SetWindowVisible_Win10 called. bVisibility = ", bVisibility);

	DWORD dwStyle = (DWORD)GetWindowLong(targetHWND, GWL_STYLE);

	if (!bVisibility)
	{
		SetWindowLongPtr(targetHWND, GWL_STYLE, dwStyle & ~WS_VISIBLE);
	}
	else
	{
		SetWindowLongPtr(targetHWND, GWL_STYLE, dwStyle | WS_VISIBLE);
	}
}



//以下のコードは現在使っていない。
//void Check_Light_Theme_Win10(void)
//{
//	if (b_DebugLog)
//	{
//		writeDebugLog_Win10("[tclock.c][Check_Light_Theme_Win10] Check_Light_Theme_Win10 called.", 999);
//	}
//
//
//	HKEY hkey;
//	DWORD reg_data;
//	DWORD regtype, size;
//	size = sizeof(DWORD);
//
//	b_System_Light_Theme = FALSE;
//	b_Apps_Light_Theme = FALSE;
//	b_Transparency_Theme = FALSE;
//
//	if (RegOpenKeyEx(HKEY_CURRENT_USER, "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_QUERY_VALUE, &hkey) == ERROR_SUCCESS) {
//		if (RegQueryValueEx(hkey, "AppsUseLightTheme", 0, &regtype, (LPBYTE)&reg_data, &size) == ERROR_SUCCESS)
//		{
//			if (reg_data == 1) b_Apps_Light_Theme = TRUE;
//			if (b_DebugLog)
//			{
//				writeDebugLog_Win10("[tclock.c][Check_Light_Theme_Win10] b_Apps_Light_Theme = ", b_Apps_Light_Theme);
//			}
//		}
//		if (RegQueryValueEx(hkey, "SystemUsesLightTheme", 0, &regtype, (LPBYTE)&reg_data, &size) == ERROR_SUCCESS)
//		{
//			if (reg_data == 1) b_System_Light_Theme = TRUE;
//			if (b_DebugLog)
//			{
//				writeDebugLog_Win10("[tclock.c][Check_Light_Theme_Win10] b_System_Light_Theme = ", b_System_Light_Theme);
//			}
//		}
//		if (RegQueryValueEx(hkey, "EnableTransparency", 0, &regtype, (LPBYTE)&reg_data, &size) == ERROR_SUCCESS)
//		{
//			if (reg_data == 1) b_Transparency_Theme = TRUE;
//			if (b_DebugLog)
//			{
//				writeDebugLog_Win10("[tclock.c][Check_Light_Theme_Win10] b_Transparency_Theme = ", b_Transparency_Theme);
//			}
//		}
//
//		RegCloseKey(hkey);
//	}
//}


// Image-clock state is owned by the explicit clock lifecycle, never DllMain.
static void ext_draw_frame(void)
{
    SYSTEMTIME time;
    int beat100 = 0;
    HDC dc = GetDC(hwndClockMain);
    if (!dc) return;
    GetDisplayTime(&time, nDispBeat ? &beat100 : NULL);
    // The independent LED surface owns animation while the main UI refreshes the clock normally.
    if (hdcClock) wui_draw_main(dc, &time, beat100);
    ReleaseDC(hwndClockMain, dc);
}

static void ext_stop_timer(void)
{
    if (g_extTimer && hwndClockMain) KillTimer(hwndClockMain, IDTIMERDLL_FLIP);
    g_extTimer = FALSE;
}

static void ext_load_settings(void)
{
    ACS_OPTIONS next = {0};
    char value[64];
    ACS_CONTEXT* analog = NULL;
    FLP_CONTEXT* flip = NULL;
    LED_CONTEXT* led = NULL;
    LED_OPTIONS ledOptions = {0};
    next.enabled = GetMyRegLong("ExtendedDisplay", "Enabled", 0) != 0;
    g_extDetachWanted = GetMyRegLong("ExtendedDisplay", "DetachEnabled", 0) != 0;
    if (!next.enabled) {
        if (g_extDetachActive) ext_publish_hosts(NULL);
        ext_stop_surfaces();
        ext_stop_timer();
        acs_destroy(g_extContext); flp_destroy(g_flipContext);
        g_extContext = NULL; g_flipContext = NULL;
        led_destroy(g_ledContext); g_ledContext = NULL;
        ZeroMemory(&g_extOptions, sizeof(g_extOptions));
        return;
    }
    GetMyRegStr("ExtendedDisplay", "Kind", value, sizeof(value), "ImageClock");
    if (strcmp(value, "ImageClock")) { OutputDebugStringW(L"TClock: unsupported ExtendedDisplay Kind\n"); return; }
    GetMyRegStr("ExtendedDisplay", "Mode", value, sizeof(value), "Normal");
    if (!strcmp(value, "Classic")) next.mode = EXT_MODE_CLASSIC;
    else if (!strcmp(value, "Flip")) next.mode = EXT_MODE_FLIP;
    else if (!strcmp(value, "Legacy")) next.mode = EXT_MODE_LEGACY;
    else if (!strcmp(value, "Nixie")) next.mode = EXT_MODE_NIXIE;
    else if (!strcmp(value, "LED")) next.mode = EXT_MODE_LED;
    else if (strcmp(value, "Normal")) { OutputDebugStringW(L"TClock: unsupported image-clock mode\n"); return; }
    if (next.mode == EXT_MODE_FLIP) {
        GetMyRegStr("ExtendedDisplay", "FlipTheme", value, sizeof(value), "White");
        if (!strcmp(value, "Black")) next.face = 1;
        else if (strcmp(value, "White")) { OutputDebugStringW(L"TClock: unsupported flip-clock theme\n"); return; }
    } else if (next.mode == EXT_MODE_LED) {
        led_load(&ledOptions, GetMyRegLong, GetMyRegStr);
        g_ledLayoutColumns=0;
    } else if (next.mode == EXT_MODE_NIXIE) {
        next.face = 0;
    } else if (next.mode == EXT_MODE_LEGACY) {
        GetMyRegStr("ExtendedDisplay", "LegacySkinId", value, sizeof(value), "legacy-default");
        if (strcmp(value, "legacy-default")) { OutputDebugStringW(L"TClock: unsupported legacy-clock skin\n"); return; }
    } else {
        GetMyRegStr("ExtendedDisplay", "SkinId", value, sizeof(value), "metal-arabic");
        // Compatibility: retired Roman skin IDs render the replacement Arabic face.
        if (!strcmp(value, "metal-ticks")) next.face = 1;
        else if (strcmp(value, "metal-arabic") && strcmp(value, "metal-roman")) { OutputDebugStringW(L"TClock: unsupported image-clock skin\n"); return; }
    }
    next.diameter = (int)GetMyRegLong("ExtendedDisplay",
        next.mode == EXT_MODE_LED ? "LedHeightDip" :
        next.mode == EXT_MODE_NIXIE ? "NixieHeightDip" :
        next.mode == EXT_MODE_FLIP ? "FlipHeightDip" :
        (next.mode == EXT_MODE_LEGACY ? "LegacyDiameterDip" : "DiameterDip"), 0);
    if (next.diameter && (next.diameter < 16 || next.diameter > 256)) next.diameter = 0;
    next.offsetX = ClampInt((int)GetMyRegLong("ExtendedDisplay", "OffsetXDip", 0), -1000, 1000);
    next.offsetY = ClampInt((int)GetMyRegLong("ExtendedDisplay", "OffsetYDip", 0), -1000, 1000);
    next.nixieBase = GetMyRegLong("ExtendedDisplay", "NixieShowBase", 1) != 0;
    next.seconds = GetMyRegLong("ExtendedDisplay", "ShowSeconds", 1) != 0;
    next.colon = GetMyRegLong("ExtendedDisplay", next.mode == EXT_MODE_NIXIE ? "NixieShowColon" : "FlipShowColon", 1) != 0;
    next.flipStacked = GetMyRegLong("ExtendedDisplay", next.mode == EXT_MODE_NIXIE ? "NixieSideStacked" : "FlipSideStacked", 1) != 0;
    next.flipDuration = (int)GetMyRegLong("ExtendedDisplay", next.mode == EXT_MODE_NIXIE ? "NixieDurationMs" : "FlipDurationMs", next.mode == EXT_MODE_NIXIE ? 150 : 300);
    if (next.flipDuration < 100 || next.flipDuration > 900) next.flipDuration = next.mode == EXT_MODE_NIXIE ? 150 : 300;
    GetMyRegStr("ExtendedDisplay", "Placement", value, sizeof(value), "Left");
    next.trailing = !strcmp(value, "Right");
    if (ext_is_active() && g_extOptions.mode == next.mode && g_extOptions.face == next.face) {
        ext_stop_timer(); flp_reset(g_flipContext);
        if (next.mode == EXT_MODE_LED) { led_configure(g_ledContext, &ledOptions); g_ledOptions = ledOptions; }
        g_extOptions = next; return;
    }
    if (next.mode == EXT_MODE_LED) { led = led_create(); led_configure(led, &ledOptions); }
    else if (next.mode == EXT_MODE_NIXIE) flip = flp_create_nixie(hmod);
    else if (next.mode == EXT_MODE_FLIP) flip = flp_create(hmod, next.face);
    else analog = acs_create(hmod, next.mode, next.face);
    if (!analog && !flip && !led) {
        OutputDebugStringW(L"TClock: cannot load selected clock skin; retaining last successful image-clock state\n");
        return;
    }
    ext_stop_surfaces();
    ext_stop_timer();
    acs_destroy(g_extContext); flp_destroy(g_flipContext);
    led_destroy(g_ledContext); g_ledContext = led; g_ledOptions = ledOptions;
    g_extContext = analog; g_flipContext = flip;
    g_extOptions = next;
}

static int ext_get_slot(void)
{
    int cross, margin;
    UINT dpi;
    if (!ext_is_active()) { g_extDiameter = 0; ZeroMemory(&g_extSize, sizeof(g_extSize)); return 0; }
    dpi = acs_get_dpi(hwndClockMain);
    cross = g_bVertTaskbar ? widthMainClockFrame : heightMainClockFrame;
    margin = max(1, MulDiv(1, dpi, 96));
    if (g_extOptions.mode == EXT_MODE_LED) {
        SYSTEMTIME time;GetDisplayTime(&time,NULL);
        if (!led_get_size(g_extOptions.diameter, cross, dpi, g_bVertTaskbar, led_get_columns(g_ledContext,&time), &g_extSize)) return 0;
        g_extDiameter = g_extSize.cy;
    } else if ((g_extOptions.mode == EXT_MODE_FLIP || g_extOptions.mode == EXT_MODE_NIXIE)) {
        g_extDiameter = flp_get_mode_height(g_extOptions.mode, g_extOptions.diameter, cross, dpi,
            g_bVertTaskbar, g_extOptions.flipStacked, g_extOptions.seconds, g_extOptions.colon);
        if (!g_extDiameter || !flp_get_mode_size(g_extOptions.mode, g_extDiameter, g_bVertTaskbar && g_extOptions.flipStacked,
            g_extOptions.seconds, g_extOptions.colon, &g_extSize)) return 0;
    } else {
        g_extDiameter = acs_get_diameter(g_extOptions.diameter, cross, dpi);
        g_extSize.cx = g_extSize.cy = g_extDiameter;
    }
    if (!g_extDiameter) return 0;
    return (g_bVertTaskbar ? g_extSize.cy : g_extSize.cx)+margin*2;
}

void led_stop_subsurface(int index)
{
    if(index<0||index>=MAX_SUBSCREEN)return;
    led_stop_surface(g_ledSubSurfaces[index]);g_ledSubSurfaces[index]=NULL;
}

static void ext_stop_surfaces(void)
{
    if(g_extPackedFrame)HeapFree(GetProcessHeap(),0,g_extPackedFrame);
    g_extPackedFrame=NULL;g_extPackedCapacity=0;
    for(int i=0;i<MAX_SUBSCREEN;++i)led_stop_subsurface(i);
    led_stop_surface(g_ledSurface);g_ledSurface=NULL;
}

static BOOL led_update_surface(LED_SURFACE** surface,const LED_SURFACE_STATE* state)
{
    if(*surface&&led_publish_surface(*surface,state))return TRUE;
    led_stop_surface(*surface);*surface=led_start_surface(hmod,state);
    return *surface!=NULL;
}

static BOOL ext_update_surface(const SYSTEMTIME* time,const RECT* slot)
{
    LED_SURFACE_STATE state={0};UINT dpi=acs_get_dpi(hwndClockMain);
    int x=slot->left+(slot->right-slot->left-g_extSize.cx)/2+MulDiv(g_extOptions.offsetX,dpi,96);
    int y=slot->top+(slot->bottom-slot->top-g_extSize.cy)/2+MulDiv(g_extOptions.offsetY,dpi,96);
    state.target=hwndClockMain;state.taskbar=hwndTaskBarMain;
    while((state.host=FindWindowExW(NULL,state.host,L"TClockWinUIDllWindow",NULL))!=NULL)
        if(GetWindow(state.host,GW_OWNER)==state.target||
            GetWindow(state.host,GW_OWNER)==GetAncestor(state.target,GA_ROOT))break;
    state.size=g_extSize;state.clip=*slot;state.visible=!b_Sleeping;
    SetRect(&state.bounds,x,y,x+g_extSize.cx,y+g_extSize.cy);
    if(!led_take_snapshot(g_ledContext,time,&state.text))return FALSE;
    if(!led_update_surface(&g_ledSurface,&state)){
        ext_stop_surfaces();return FALSE;
    }
    // Secondary clocks scale the main bitmap; scale the separate LED slot identically.
    for(int i=0;i<MAX_SUBSCREEN;++i){
        LED_SURFACE_STATE sub=state;
        if(!bEnableSpecificSubClk[i]||bSuppressUpdateSubClk[i]||
            !IsWindow(hwndClockSubClk[i])||!IsWindow(hwndTaskBarSubClk[i])||
            widthMainClockFrame<=0||heightMainClockFrame<=0||widthSubClock[i]<=0||heightSubClock[i]<=0){
            led_stop_subsurface(i);continue;
        }
        sub.target=hwndClockSubClk[i];sub.taskbar=hwndTaskBarSubClk[i];
        sub.host=(HWND)GetPropW(sub.target,WUI_SECONDARY_PROP);
        SetRect(&sub.bounds,
            MulDiv(state.bounds.left,widthSubClock[i],widthMainClockFrame),
            MulDiv(state.bounds.top,heightSubClock[i],heightMainClockFrame),
            MulDiv(state.bounds.right,widthSubClock[i],widthMainClockFrame),
            MulDiv(state.bounds.bottom,heightSubClock[i],heightMainClockFrame));
        SetRect(&sub.clip,
            MulDiv(slot->left,widthSubClock[i],widthMainClockFrame),
            MulDiv(slot->top,heightSubClock[i],heightMainClockFrame),
            MulDiv(slot->right,widthSubClock[i],widthMainClockFrame),
            MulDiv(slot->bottom,heightSubClock[i],heightMainClockFrame));
        sub.size.cx=sub.bounds.right-sub.bounds.left;sub.size.cy=sub.bounds.bottom-sub.bounds.top;
        led_update_surface(&g_ledSubSurfaces[i],&sub);
    }
    return TRUE;
}

static void ext_get_content(RECT* content, RECT* slot)
{
    int extent = ext_get_slot();
    *slot = *content;
    if (!extent) { SetRectEmpty(slot); return; }
    if (g_bVertTaskbar) {
        extent = min(extent, max(0, content->bottom-content->top-1));
        if (g_extOptions.trailing) { slot->top = content->bottom-extent; content->bottom -= extent; }
        else { slot->bottom = content->top+extent; content->top += extent; }
    } else {
        extent = min(extent, max(0, content->right-content->left-1));
        if (g_extOptions.trailing) { slot->left = content->right-extent; content->right -= extent; }
        else { slot->right = content->left+extent; content->left += extent; }
    }
}



static BOOL ext_is_detached(HWND target)
{
    if (!g_extDetachActive || !g_extDetachWanted) return FALSE;
    for (UINT i=0;i<g_extHomeCount;++i) if(g_extHomes[i]==target) return (g_extFloatingMask&(1u<<i))!=0;
    return FALSE;
}

void ext_get_source(HWND target, RECT* source)
{
    SetRect(source,0,0,widthMainClockFrame,heightMainClockFrame);
    if(ext_is_detached(target)){RECT slot;ext_get_content(source,&slot);}
}

void ext_get_frame(HWND target, int width, int height, SIZE* frame)
{
    RECT source;
    frame->cx=width;frame->cy=height;
    if(!ext_is_detached(target) || widthMainClockFrame<=0 || heightMainClockFrame<=0)return;
    ext_get_source(target,&source);
    frame->cx=max(1,MulDiv(width,source.right-source.left,widthMainClockFrame));
    frame->cy=max(1,MulDiv(height,source.bottom-source.top,heightMainClockFrame));
}

void ext_refresh_layout(void)
{
    RECT content={0,0,widthMainClockFrame,heightMainClockFrame},slot;
    ext_get_content(&content,&slot);
    if(g_extDetachWanted)ext_publish_hosts(&slot);
    if(bWin11Main)SetMainClockOnTasktray_Win11();else SetMainClockOnTasktray();
    if(bEnableSubClks)SetAllSubClocks();
    RedrawTClock();
}

static const BYTE* ext_pack_frame(const RECT* source)
{
    SIZE_T width=source->right-source->left,height=source->bottom-source->top,bytes;
    LONG bitmapHeight=bmi_MainClock.bmiHeader.biHeight;
    if(!width || !height || width>SIZE_MAX/4 || height>SIZE_MAX/(width*4))return NULL;
    bytes=width*height*4;
    if(bytes>g_extPackedCapacity){
        BYTE* pixels=(BYTE*)HeapAlloc(GetProcessHeap(),0,bytes);
        if(!pixels)return NULL;
        if(g_extPackedFrame)HeapFree(GetProcessHeap(),0,g_extPackedFrame);
        g_extPackedFrame=pixels;g_extPackedCapacity=bytes;
    }
    GdiFlush();
    for(SIZE_T y=0;y<height;++y){
        SIZE_T row=bitmapHeight>0?(SIZE_T)bitmapHeight-source->bottom+y:(SIZE_T)source->top+y;
        CopyMemory(g_extPackedFrame+y*width*4,(const BYTE*)m_color_start+(row*widthMainClockFrame+source->left)*4,width*4);
    }
    return g_extPackedFrame;
}

/* The host refuses a slot left or above the window. A window smaller than the frame (the shell button
   while the extended display floats) would give one, and the re-dock would never be reported back. */
static void ext_keep_slot(RECT* bounds, RECT* slot)
{
    int dx = slot->left<0 ? -slot->left : 0, dy = slot->top<0 ? -slot->top : 0;
    if (dx || dy) { OffsetRect(bounds,dx,dy); OffsetRect(slot,dx,dy); }
}

static BOOL ext_publish_hosts(const RECT* slot)
{
    EXT_DETACH_PACKET packet = {0};
    COPYDATASTRUCT data;
    DWORD_PTR result = 0;
    BOOL enabled = slot && g_extOptions.enabled && g_extDetachWanted;
    packet.version = EXT_DETACH_VERSION; packet.bytes = sizeof(packet); packet.enabled = enabled;
    if (enabled) {
        EXT_DETACH_HOME* home = &packet.homes[packet.count++];
        UINT dpi = acs_get_dpi(hwndClockMain);
        int x = slot->left + (slot->right-slot->left-g_extSize.cx)/2 + MulDiv(g_extOptions.offsetX,dpi,96);
        int y = slot->top + (slot->bottom-slot->top-g_extSize.cy)/2 + MulDiv(g_extOptions.offsetY,dpi,96);
        HWND anchor = NULL, root = GetAncestor(hwndClockMain,GA_ROOT), cursor = NULL;
        packet.options = g_extOptions; packet.offsetMS = offsetClockMS;
        packet.stacked = g_bVertTaskbar && g_extOptions.flipStacked;
        packet.animate = !b_Sleeping; packet.baseSize = g_extSize;
        if(g_extOptions.mode==EXT_MODE_LED){
            SYSTEMTIME time;GetDisplayTime(&time,NULL);
            if(!led_take_snapshot(g_ledContext,&time,&packet.text))return FALSE;
        }
        while ((cursor=FindWindowExW(NULL,cursor,L"TClockWinUIDllWindow",NULL))!=NULL) {
            HWND owner=GetWindow(cursor,GW_OWNER);
            if(owner==hwndClockMain || owner==root){anchor=cursor;break;}
        }
        home->target=(uint64_t)(UINT_PTR)hwndClockMain; home->taskbar=(uint64_t)(UINT_PTR)hwndTaskBarMain;
        home->anchor=(uint64_t)(UINT_PTR)anchor;
        SetRect(&home->bounds,x,y,x+g_extSize.cx,y+g_extSize.cy); home->slot=*slot;
        /* The native clock mode window covers the shell button and the frame image is centred in it. */
        if (bWin11NativeClockMod) {
            RECT client;
            if (GetClientRect(hwndClockMain,&client)) {
                int dx=(client.right-widthMainClockFrame)/2, dy=(client.bottom-heightMainClockFrame)/2;
                OffsetRect(&home->bounds,dx,dy); OffsetRect(&home->slot,dx,dy);
                ext_keep_slot(&home->bounds,&home->slot);
            }
        }
        for(int i=0;i<MAX_SUBSCREEN && packet.count<EXT_DETACH_MAX;++i){
            RECT client; int cx,cy,left,top,width,height;
            if(!bEnableSpecificSubClk[i] || bSuppressUpdateSubClk[i] || !IsWindow(hwndClockSubClk[i]) ||
                !GetClientRect(hwndClockSubClk[i],&client) || client.right<=0 || client.bottom<=0)continue;
            cx=widthSubClock[i];cy=heightSubClock[i];
            if(widthMainClockFrame<=0 || heightMainClockFrame<=0)continue;
            EXT_DETACH_HOME* sub=&packet.homes[packet.count++];
            sub->target=(uint64_t)(UINT_PTR)hwndClockSubClk[i];sub->taskbar=(uint64_t)(UINT_PTR)hwndTaskBarSubClk[i];
            sub->anchor=(uint64_t)(UINT_PTR)GetPropW(hwndClockSubClk[i],WUI_SECONDARY_PROP);
            left=MulDiv(x,cx,widthMainClockFrame);top=MulDiv(y,cy,heightMainClockFrame);
            width=MulDiv(g_extSize.cx,cx,widthMainClockFrame);
            height=MulDiv(g_extSize.cy,cy,heightMainClockFrame);
            if(g_extOptions.mode!=EXT_MODE_LED && g_extOptions.mode!=EXT_MODE_FLIP && g_extOptions.mode!=EXT_MODE_NIXIE)
                width=height=min(width,height);
            SetRect(&sub->bounds,left,top,left+width,top+height);
            SetRect(&sub->slot,MulDiv(slot->left,cx,widthMainClockFrame),MulDiv(slot->top,cy,heightMainClockFrame),
                MulDiv(slot->right,cx,widthMainClockFrame),MulDiv(slot->bottom,cy,heightMainClockFrame));
            /* A native secondary clock window covers the shell button; its frame is centred in it. */
            if(bWin11Sub && bWin11NativeClockMod){
                UINT_PTR native=(UINT_PTR)GetPropW(hwndClockSubClk[i],WUI_TASKBAR_NATIVE_SIZE_PROPERTY);
                int dx=(client.right-(int)(native&0xFFFF))/2,dy=(client.bottom-(int)((native>>16)&0xFFFF))/2;
                if(native){OffsetRect(&sub->bounds,dx,dy);OffsetRect(&sub->slot,dx,dy);ext_keep_slot(&sub->bounds,&sub->slot);}
            }
        }
    }
    data.dwData=EXT_DETACH_DATA;data.cbData=sizeof(packet);data.lpData=&packet;
    if(SendMessageTimeoutW(hwndTClockExeMain,WM_COPYDATA,(WPARAM)hwndClockMain,(LPARAM)&data,
        SMTO_ABORTIFHUNG|SMTO_BLOCK,250,&result) && (result&EXT_DETACH_ACK)){
        UINT mask=enabled?((UINT)result&((1u<<packet.count)-1)):0;
        BOOL changed=mask!=g_extFloatingMask;
        if(mask || g_extFloatingMask){
            if(packet.count!=g_extHomeCount)changed=TRUE;
            else for(UINT i=0;i<packet.count;++i)if(g_extHomes[i]!=(HWND)(UINT_PTR)packet.homes[i].target)changed=TRUE;
        }
        g_extHomeCount=packet.count;g_extFloatingMask=mask;
        for(UINT i=0;i<packet.count;++i)g_extHomes[i]=(HWND)(UINT_PTR)packet.homes[i].target;
        g_extDetachActive=enabled;
        if(changed)PostMessageW(hwndClockMain,EXT_DETACH_LAYOUT,0,0);
        if(enabled)PostMessageW(hwndTClockExeMain,EXT_DETACH_COMMIT,0,0);
    } else if(!IsWindow(hwndTClockExeMain))g_extDetachActive=FALSE;
    return enabled && g_extDetachActive;
}


static void ext_draw_clock(const SYSTEMTIME* time)
{
    RECT content = {0,0,widthMainClockFrame,heightMainClockFrame}, slot;
    UINT dpi;
    int x, y;
    ext_get_content(&content, &slot);
    if (IsRectEmpty(&slot)) { ext_stop_surfaces();ext_stop_timer();return; }
    if (g_extDetachWanted) {
        if (ext_publish_hosts(&slot)) { ext_stop_surfaces(); ext_stop_timer(); return; }
    } else if (g_extDetachActive) ext_publish_hosts(NULL);
    if (g_extOptions.mode == EXT_MODE_LED) {
        if(ext_update_surface(time,&slot)){ext_stop_timer();return;}
        if (!led_render(g_ledContext, g_extSize, time, GetTickCount64(), !b_Sleeping)) { ext_stop_timer(); return; }
        if (!b_Sleeping && led_is_active(g_ledContext)) {
            if (!g_extTimer) g_extTimer = SetTimer(hwndClockMain, IDTIMERDLL_FLIP, LED_FRAME_MS, NULL) != 0;
        } else ext_stop_timer();
    } else if ((g_extOptions.mode == EXT_MODE_FLIP || g_extOptions.mode == EXT_MODE_NIXIE)) {
        flp_set_base(g_flipContext, g_extOptions.nixieBase);
        if (!flp_render(g_flipContext, g_extDiameter, g_bVertTaskbar && g_extOptions.flipStacked,
            g_extOptions.seconds, g_extOptions.colon, time, GetTickCount64(), !b_Sleeping, g_extOptions.flipDuration)) {
            ext_stop_timer(); return;
        }
        if (flp_is_active(g_flipContext)) {
            if (!g_extTimer) g_extTimer = SetTimer(hwndClockMain, IDTIMERDLL_FLIP, 33, NULL) != 0;
            if (!g_extTimer)
                flp_render(g_flipContext, g_extDiameter, g_bVertTaskbar && g_extOptions.flipStacked,
                    g_extOptions.seconds, g_extOptions.colon, time, GetTickCount64(), FALSE, g_extOptions.flipDuration);
        } else ext_stop_timer();
    } else if (!acs_render(g_extContext, g_extDiameter, time, g_extOptions.seconds)) return;
    dpi = acs_get_dpi(hwndClockMain);
    x = slot.left+(slot.right-slot.left-g_extSize.cx)/2+MulDiv(g_extOptions.offsetX, dpi, 96);
    y = slot.top+(slot.bottom-slot.top-g_extSize.cy)/2+MulDiv(g_extOptions.offsetY, dpi, 96);
    GdiFlush();
    if (g_extOptions.mode == EXT_MODE_LED)
        led_blend(g_ledContext, m_color_start, widthMainClockFrame, heightMainClockFrame, x, y, &slot);
    else if ((g_extOptions.mode == EXT_MODE_FLIP || g_extOptions.mode == EXT_MODE_NIXIE))
        flp_blend(g_flipContext, m_color_start, widthMainClockFrame, heightMainClockFrame, x, y, &slot);
    else acs_blend(g_extContext, m_color_start, widthMainClockFrame, heightMainClockFrame, x, y, &slot);
}
