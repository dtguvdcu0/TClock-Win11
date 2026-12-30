#include "tcdll.h"
#include "resource.h"
#include "../common/taskbar_edge.h"
#include "../common/taskbar_surface.h"
#include "../winuidll/wui_taskbar.h"





#define TIMEOUT_MS_TCLOCKBARWIN11	100



//非Win11専用
extern BOOL b_DebugLog;
extern HANDLE hmod;
extern HWND hwndClockMain;
extern HWND hwndTrayMain;
extern HWND hwndTClockExeMain;
extern HWND hwndTaskBarMain;
extern HWND hwndTClockBarWin11;
extern HWND hwndDesktop;

extern BOOL bEnableSubClks;
extern BOOL b_BatteryLifeAvailable;
extern int widthTaskbar;
extern int widthMainClockFrame;
extern int heightMainClockFrame;
extern int widthMainClockFrame;
extern int heightTaskbar;

extern int posXTaskbar;
extern int posYTaskbar;

extern int originalWidthTaskbar;
extern int originalHeightTaskbar;
extern int originalPosYTaskbar;

//Win11対応関連
//Win11対応自作ウィンドウモードフラグ
extern BOOL bWin11Main;
extern BOOL bWin11Sub;
extern BOOL bWin11LayoutDegraded;

//extern int Win11Type;

//Win11用関連ウィンドウハンドル
extern HWND hwndWin11ReBarWin;
extern HWND hwndWin11ContentBridge;
extern HWND hwndWin11InnerTrayContentBridge;
extern HWND hwndWin11Notify;

//通知ウィンドウ用
//利用設定・フラグ
extern BOOL bEnabledWin11Notify;	//利用するかどうか(通知ウィンドウ自体は常に作る)
extern BOOL bEnableWin11NotifyIcon;	//上記がTRUEの際、アイコンを表示するかどうか

									//通知ウィンドウ描画用
extern HDC hdcYesWin11Notify;
extern HDC hdcNoWin11Notify;
extern HDC hdcFocusWin11Notify;
extern HDC hdcWin11Notify;

extern HBITMAP hbm_DIBSection_YesWin11Notify;
extern HBITMAP hbm_DIBSection_NoWin11Notify;
extern HBITMAP hbm_DIBSection_FocusWin11Notify;
extern HBITMAP hbm_DIBSection_Win11Notify;
extern HBITMAP hbmpIconYesWin11Notify;
extern HBITMAP hbmpIconNoWin11Notify;
extern HBITMAP hbmpIconFocusWin11Notify;

extern RGBQUAD* m_color_Win11Notify_start;
extern RGBQUAD* m_color_Win11Notify_end;
extern RGBQUAD* m_color_YesWin11Notify_start;
extern RGBQUAD* m_color_YesWin11Notify_end;
extern RGBQUAD* m_color_NoWin11Notify_start;
extern RGBQUAD* m_color_NoWin11Notify_end;
extern RGBQUAD* m_color_FocusWin11Notify_start;
extern RGBQUAD* m_color_FocusWin11Notify_end;
extern COLORREF colWin11Notify;

extern BOOL fillbackcolor;

//現時点で通知が出ているかどうか
extern BOOL bExistWin11Notify;
//通知ウィンドウのサイズ
extern int widthWin11Notify;
extern int heightWin11Notify;
//通知ウィンドウ内のアイコン左上位置とサイズ
extern POINT posNotifyIcon;
extern int widthNotifyIcon;
extern int heightNotifyIcon;
extern int posXShowDesktopArea;
extern POINT posNotifyText;

//メイン時計(自作)処理用変数
extern int widthWin11Clock;
extern int heightWin11Clock;
//部品サイズ(元のWin11通知領域の解析用)
extern int widthWin11Icon;
extern int widthWin11Button;
extern int origWidthWin11Tray;
extern int origHeightWin11Tray;
extern int defaultWin11ClockWidth;
extern int defaultWin11NotificationWidth;
extern int adjustWin11TrayYpos;

//調整用
extern int adjustWin11TrayCutPosition;
extern int adjustWin11DetectNotify;
extern int adjustWin11ClockWidth;
//配置・カット処理の結果得られる値
extern int cutOffWidthWin11Tray;
extern int modifiedWidthWin11Tray;
extern int posXMainClock;

//『小さいタスクバー』かどうか
extern int typeWin11Taskbar;
//『小さいタスクバー』でトレイ位置調整するかどうか
extern BOOL bAdjustTrayWin11SmallTaskbar;
// Native clock mode: TClock's clock frame is shown in the shell clock (requires HideClock off).
extern BOOL bWin11NativeClockMod;

//通知領域用オブジェクト
extern HBRUSH hBrushWin11Notify;
extern HPEN hPenWin11Notify;


//Type2

extern WNDPROC oldProcTaskbarContentBridge_Win11;

BOOL fillbackWin11NotifyIconInvert = FALSE;

int  modifiedWidthTaskbar_Win11Type2 = 0;

BOOL b_ShowingTClockBarWin11 = FALSE;


int cursorPosX, cursorPosY;

//extern BOOL bTokenMoveContentBridge;

//Focus Assist状態
//https://stackoverflow.com/questions/53407374/is-there-a-way-to-detect-changes-in-focus-assist-formerly-quiet-hours-in-windo
//	not_supported = -2,
//	failed = -1,
//	off = 0,
//	priority_only = 1,
//	alarms_only = 2
extern int intWin11FocusAssist;
extern int intWin11FocusAssistPrev;

extern int intWin11NotificationNumber;
extern int intWin11NotificationNumberPrev;


extern HFONT hFontNotify;
void GetTaskbarSize(void);
void CalcMainClockSize(void);
void CreateClockDC(void);


//BOOL bEnableContentBridgeResize = TRUE;


void CreateTClockBarWin11Type2(void)
{
	//最初に残骸が残ってたら消す。
	HWND tempHwnd;
	if ((tempHwnd = FindWindow(TEXT("TClockBarWin11"), NULL)) != NULL) {
		DestroyWindow(tempHwnd);
	}


	//Win11Type2用のTClockBarのウィンドウを自作する。
	WNDCLASS classTClockBarWin11;
	TCHAR szClassName[] = TEXT("TClockBarWin11");

	// register a window class
	classTClockBarWin11.style = CS_HREDRAW | CS_VREDRAW;		// | CS_OWNDC;
	classTClockBarWin11.lpfnWndProc = DefWindowProc;
	classTClockBarWin11.cbClsExtra = 0;
	classTClockBarWin11.cbWndExtra = 0;
	classTClockBarWin11.hInstance = hmod;
	classTClockBarWin11.hIcon = LoadIcon(NULL, IDI_APPLICATION);
	classTClockBarWin11.hCursor = LoadCursor(NULL, IDC_ARROW);
	classTClockBarWin11.hbrBackground = NULL;
	classTClockBarWin11.lpszMenuName = NULL;
	classTClockBarWin11.lpszClassName = szClassName;

	RegisterClass(&classTClockBarWin11);

	hwndTClockBarWin11 = CreateWindowEx(WS_EX_TOOLWINDOW, szClassName, TEXT("TClockBarWin11"),
		WS_POPUP | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
		NULL, NULL, hmod, NULL);

	if (hwndTClockBarWin11) {
//		SubclassWindow(hwndTClockBarWin11, WndProcTClockBar_Win11);
		ShowWindow(hwndTClockBarWin11, SW_SHOW);
	}
}




void CreateWin11MainClock(void)
{

	//Win11Type2の場合は全体を収容するTClockBarWin11を作る
	//if (Win11Type == 2) {
	//	CreateTClockBarWin11Type2();
	//}


	//最初に残骸が残ってたら消す。
	HWND tempHwnd;
//	if (Win11Type < 2){
		while ((tempHwnd = FindWindowEx(hwndTaskBarMain, NULL, TEXT("TClockMain"), NULL)) != NULL) {
			DestroyWindow(tempHwnd);
		}
//	}


	//Win11用のTClockのウィンドウを自作する。
	WNDCLASS classTClockWin11;
	TCHAR szClassName[] = TEXT("TClockMain");

	// register a window class
	classTClockWin11.style = CS_HREDRAW | CS_VREDRAW;		// | CS_OWNDC;
	classTClockWin11.lpfnWndProc = DefWindowProc;
	classTClockWin11.cbClsExtra = 0;
	classTClockWin11.cbWndExtra = 0;
	classTClockWin11.hInstance = hmod;
	classTClockWin11.hIcon = LoadIcon(NULL, IDI_APPLICATION);
	classTClockWin11.hCursor = LoadCursor(NULL, IDC_ARROW);
	classTClockWin11.hbrBackground = NULL;
	classTClockWin11.lpszMenuName = NULL;
	classTClockWin11.lpszClassName = szClassName;

	RegisterClass(&classTClockWin11);

	//if (Win11Type == 2) {
	//	//hwndClockMain = CreateWindowEx(WS_EX_TOOLWINDOW, szClassName, "TClockMain",
	//	//	WS_VISIBLE | WS_CHILD, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
	//	//	hwndTClockBarWin11, NULL, hmod, NULL);
	//	hwndClockMain = CreateWindowEx(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, szClassName, "TClockMain",
	//		WS_POPUP | WS_VISIBLE , CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
	//		NULL, NULL, hmod, NULL);
	//}
	//else 
	{
		hwndClockMain = CreateWindowEx(WS_EX_TOPMOST, szClassName, TEXT("TClockMain"),
			WS_VISIBLE | WS_CHILD, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
			hwndTaskBarMain, NULL, hmod, NULL);
	}


	if (hwndClockMain) {
		ShowWindow(hwndClockMain, SW_SHOW);
		CreateWin11Notify();		//使わない場合も作っておく。
	}
}

HWND CreateWin11SubClock(HWND tempHwndTaskbar)
{


	//最初に残骸が残ってたら消す。
	HWND tempHwnd;
	if ((tempHwnd = FindWindowEx(tempHwndTaskbar, NULL, TEXT("TClockSub"), NULL)) != NULL) {
		DestroyWindow(tempHwnd);
	}

	WNDCLASS classTClockWin11Sub;
	TCHAR szClassName[] = TEXT("TClockSub");

	//Win11用のTClockSubのクラスを自作する。
	if (!bWin11Sub)
	{
		// register a window class
		classTClockWin11Sub.style = CS_HREDRAW | CS_VREDRAW;		// | CS_OWNDC;
		classTClockWin11Sub.lpfnWndProc = DefWindowProc;
		classTClockWin11Sub.cbClsExtra = 0;
		classTClockWin11Sub.cbWndExtra = 0;
		classTClockWin11Sub.hInstance = hmod;
		classTClockWin11Sub.hIcon = LoadIcon(NULL, IDI_APPLICATION);
		classTClockWin11Sub.hCursor = LoadCursor(NULL, IDC_ARROW);
		classTClockWin11Sub.hbrBackground = NULL;
		classTClockWin11Sub.lpszMenuName = NULL;
		classTClockWin11Sub.lpszClassName = szClassName;

		RegisterClass(&classTClockWin11Sub);

		bWin11Sub = TRUE;
	}

	tempHwnd = NULL;

	tempHwnd = CreateWindowEx(WS_EX_TOPMOST, TEXT("TClockSub"), TEXT("TClockSub"),
		WS_VISIBLE | WS_CHILD, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
		tempHwndTaskbar, NULL, hmod, NULL);

	if (tempHwnd) {
		ShowWindow(tempHwnd, SW_SHOW);
	}

	return tempHwnd;
}

void CreateWin11Notify(void)
{

	//最初に残骸が残ってたら消す。
	HWND tempHwnd;
//	if (Win11Type < 2) {
		while ((tempHwnd = FindWindowEx(hwndTaskBarMain, NULL, TEXT("TClockNotify"), NULL)) != NULL) {
			DestroyWindow(tempHwnd);
		}
//	}

	//Win11用のTClockのウィンドウを自作する。
	WNDCLASS classTClockWin11Notify;
	TCHAR szClassName[] = TEXT("TClockNotify");

	// register a window class
	classTClockWin11Notify.style = CS_HREDRAW | CS_VREDRAW;		// | CS_OWNDC;
	classTClockWin11Notify.lpfnWndProc = DefWindowProc;
	classTClockWin11Notify.cbClsExtra = 0;
	classTClockWin11Notify.cbWndExtra = 0;
	classTClockWin11Notify.hInstance = hmod;
	classTClockWin11Notify.hIcon = LoadIcon(NULL, IDI_APPLICATION);
	classTClockWin11Notify.hCursor = LoadCursor(NULL, IDC_ARROW);
	classTClockWin11Notify.hbrBackground = NULL;
	classTClockWin11Notify.lpszMenuName = NULL;
	classTClockWin11Notify.lpszClassName = szClassName;

	RegisterClass(&classTClockWin11Notify);

	//if (Win11Type == 2) {
	//	//hwndWin11Notify = CreateWindowEx(WS_EX_TOOLWINDOW, "TClockNotify", "TClockNotify",
	//	//	WS_VISIBLE | WS_CHILD, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
	//	//	hwndTClockBarWin11, NULL, hmod, NULL);
	//	hwndWin11Notify = CreateWindowEx(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, "TClockNotify", "TClockNotify",
	//		WS_POPUP | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
	//		NULL, NULL, hmod, NULL);
	//}
	//else 
	{
		hwndWin11Notify = CreateWindowEx(WS_EX_TOPMOST, TEXT("TClockNotify"), TEXT("TClockNotify"),
			WS_VISIBLE | WS_CHILD, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
			hwndTaskBarMain, NULL, hmod, NULL);
	}

	if (hwndWin11Notify) {
		ShowWindow(hwndWin11Notify, SW_SHOW);
	}
}

void ReCreateWin11Notify(void)
{
	if (b_DebugLog)writeDebugLog_Win10("[for_win11.c] ReCreateWin11Notify called.", 999);

	//最初に残骸が残ってたら消す。
	HWND tempHwnd;
	while ((tempHwnd = FindWindowEx(hwndTaskBarMain, NULL, TEXT("TClockNotify"), NULL)) != NULL) {
		DestroyWindow(tempHwnd);
	}

	hwndWin11Notify = NULL;

	hwndWin11Notify = CreateWindowEx(WS_EX_TOPMOST, TEXT("TClockNotify"), TEXT("TClockNotify"),
		WS_VISIBLE | WS_CHILD, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
		hwndTaskBarMain, NULL, hmod, NULL);

	if (hwndWin11Notify) {
		ShowWindow(hwndWin11Notify, SW_SHOW);
		SubclassWindow(hwndWin11Notify, WndProcWin11Notify);
		SetMainClockOnTasktray_Win11();
	}
}



void CreateMyNotificationFont(int fontheight, int fontwidth)
{
	UNREFERENCED_PARAMETER(fontwidth);

	//char fontname[80];
	//GetMyRegStr("Color_Font", "Font", fontname, 80, "");
//	hFontNotify = CreateMyFont(fontname, 9, FW_BOLD, FALSE);

	LOGFONT lf;

	lf.lfHeight = fontheight;
	lf.lfWidth = 0;
	lf.lfEscapement = lf.lfOrientation = 0;
	lf.lfWeight = FW_BOLD;
	lf.lfItalic = 0;
	lf.lfUnderline = 0;
	lf.lfStrikeOut = 0;
	lf.lfCharSet = ANSI_CHARSET;
	lf.lfOutPrecision = OUT_DEFAULT_PRECIS;
	lf.lfClipPrecision = CLIP_DEFAULT_PRECIS;
	lf.lfQuality = DEFAULT_QUALITY;
	lf.lfPitchAndFamily = DEFAULT_PITCH | FF_DONTCARE;
	lstrcpy(lf.lfFaceName, TEXT("Segoe UI"));

	hFontNotify = CreateFontIndirect(&lf);
}



void LoadBitMapWin11Notify(void)
{
	if (b_DebugLog)writeDebugLog_Win10("[for_win11.c] LoadBitMapWin11Notify called.", 999);


	//ビットマップの条件
	//黒->背景
	//白(諧調あり)->アイコン色
	//サイズ:120 x 160が基本だが、違ってもOK

//	HBITMAP hbmpIconYesWin11Notify = NULL;
	//HBITMAP hbmpIconNoWin11Notify = NULL;
	//HBITMAP hbmpIconFocusWin11Notify = NULL;

	HDC hdc, tempDC;
	BYTE tempR, tempG, tempB;
	unsigned tempUnsigned;
	RGBQUAD* color;
	BITMAP tempBitmap;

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

	if (hdcWin11Notify) {
		DeleteDC(hdcWin11Notify);
		DeleteObject(hbm_DIBSection_Win11Notify);
	}

	hbmpIconNoWin11Notify = LoadBitmap(hmod, MAKEINTRESOURCE(IDB_BITMAP1));		//ブランク
	hbmpIconFocusWin11Notify = LoadBitmap(hmod, MAKEINTRESOURCE(IDB_BITMAP3));	//三日月マーク


	hbmpIconYesWin11Notify = LoadBitmap(hmod, MAKEINTRESOURCE(IDB_BITMAP4));		//塗りつぶし(文字入れ用)


	tempR = GetRValue(colWin11Notify);
	tempG = GetGValue(colWin11Notify);
	tempB = GetBValue(colWin11Notify);


//	if ((fillbackcolor || (Win11Type == 2)) && (tempR + tempG + tempB < 255))
	if ((fillbackcolor) && (tempR + tempG + tempB < 255))
	{
		fillbackWin11NotifyIconInvert = TRUE;
	}
	else {
		fillbackWin11NotifyIconInvert = FALSE;
	}

	if (hwndWin11Notify) {
		if (b_DebugLog)writeDebugLog_Win10("[for_win11.c][LoadBitMapWin11Notify] No hwndWin11Notify, canceled.", 999);
	}

	hdc = GetDC(hwndWin11Notify);

//	CreateMyNotificationFont(heightWin11Notify / 2, widthNotifyIcon / 5);
	

	//以下の処理はnotification表示に関わらず実行する必要があるので、GetWin11ElementSizeに移動

	////Notificationクリア・描画用オブジェクト指定
	//if (!hBrushWin11Notify)DeleteObject(hBrushWin11Notify);
	//hBrushWin11Notify = CreateSolidBrush(RGB(0, 0, 0));
	//SelectObject(hdc, hBrushWin11Notify);

	//if (!hPenWin11Notify)DeleteObject(hPenWin11Notify);
	//hPenWin11Notify = CreatePen(PS_SOLID, 1, colWin11Notify);
	//SelectObject(hdc, hPenWin11Notify);


	//DIB section作成用bitmap構造体
	static BITMAPINFO bmi = { { sizeof(BITMAPINFO),0,0,1,32,BI_RGB }, };

	
	bmi.bmiHeader.biWidth = widthWin11Notify;
	bmi.bmiHeader.biHeight = heightWin11Notify;

	hbm_DIBSection_Win11Notify = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, (void**)&m_color_Win11Notify_start, NULL, 0);
	m_color_Win11Notify_end = m_color_Win11Notify_start + (widthWin11Notify * heightWin11Notify);
	hdcWin11Notify = CreateCompatibleDC(hdc);
	SelectObject(hdcWin11Notify, hbm_DIBSection_Win11Notify);
	SetStretchBltMode(hdcWin11Notify, HALFTONE);

	bmi.bmiHeader.biWidth = widthNotifyIcon;
	bmi.bmiHeader.biHeight = heightNotifyIcon;


	//通知ありアイコンDC作成
	//DIB section 作成, 最初と最後のアドレス取得
	hbm_DIBSection_YesWin11Notify = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, (void**)&m_color_YesWin11Notify_start, NULL, 0);
	m_color_YesWin11Notify_end = m_color_YesWin11Notify_start + (widthNotifyIcon * heightNotifyIcon);

	//リソースビットマップ(白/透明)を枠にあわせてコピー。枠はGetWin11ElementSizeで決める)
	hdcYesWin11Notify = CreateCompatibleDC(hdc);
	SelectObject(hdcYesWin11Notify, hbm_DIBSection_YesWin11Notify);
	SetStretchBltMode(hdcYesWin11Notify, HALFTONE);

	tempDC = CreateCompatibleDC(hdc);
	SelectObject(tempDC, hbmpIconYesWin11Notify);

	GetObject(hbmpIconYesWin11Notify, sizeof(BITMAP), &tempBitmap);

	StretchBlt(hdcYesWin11Notify, 0, 0, widthNotifyIcon, heightNotifyIcon, tempDC, 0, 0, tempBitmap.bmWidth, tempBitmap.bmHeight, SRCCOPY);

	//ロードしたビットマップはもういらないので破棄->最後まで利用に変更
//	DeleteObject(hbmpIconYesWin11Notify);

	for (color = m_color_YesWin11Notify_start; color < m_color_YesWin11Notify_end; ++color)
	{



		//色が存在するポイントはAlphaを輝度値にする(元を白/黒ビットマップにしておけばどの色からでも取れる)。こうしないと黒が表示されない
		color->rgbReserved = color->rgbRed;

		tempUnsigned = color->rgbRed * tempR / 255;
		color->rgbRed = (tempUnsigned>255 ? 255 : (BYTE)tempUnsigned);

		tempUnsigned = color->rgbGreen * tempG / 255;
		color->rgbGreen = (tempUnsigned>255 ? 255 : (BYTE)tempUnsigned);

		tempUnsigned = color->rgbBlue * tempB / 255;
		color->rgbBlue = (tempUnsigned>255 ? 255 : (BYTE)tempUnsigned);

		if (fillbackWin11NotifyIconInvert)	//fillbackcolorで色が暗いときのみ、背景を白に反転する。
		{
			if (color->rgbReserved == 0)
			{
				color->rgbRed = 255;
				color->rgbGreen = 255;
				color->rgbBlue = 255;
			}
		}

	}

	//通知なしアイコンDC作成
	//DIB section 作成, 最初と最後のアドレス取得
	hbm_DIBSection_NoWin11Notify = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, (void**)&m_color_NoWin11Notify_start, NULL, 0);
	m_color_NoWin11Notify_end = m_color_NoWin11Notify_start + (widthNotifyIcon * heightNotifyIcon);

	//リソースビットマップ(白/透明)を枠にあわせてコピー。枠はGetWin11ElementSizeで決める)
	hdcNoWin11Notify = CreateCompatibleDC(hdc);
	SelectObject(hdcNoWin11Notify, hbm_DIBSection_NoWin11Notify);
	SetStretchBltMode(hdcNoWin11Notify, HALFTONE);

	DeleteDC(tempDC);
	tempDC = CreateCompatibleDC(hdc);
	SelectObject(tempDC, hbmpIconNoWin11Notify);

	GetObject(hbmpIconNoWin11Notify, sizeof(BITMAP), &tempBitmap);

	StretchBlt(hdcNoWin11Notify, 0, 0, widthNotifyIcon, heightNotifyIcon, tempDC, 0, 0, tempBitmap.bmWidth, tempBitmap.bmHeight, SRCCOPY);

	//ロードしたビットマップはもういらないので破棄->最後まで利用に変更
//	DeleteObject(hbmpIconNoWin11Notify);

	for (color = m_color_NoWin11Notify_start; color < m_color_NoWin11Notify_end; ++color)
	{
		//色が存在するポイントはAlphaを輝度値にする(元を白/黒ビットマップにしておけばどの色からでも取れる)。こうしないと黒が表示されない
		color->rgbReserved = color->rgbRed;

		tempUnsigned = color->rgbRed * tempR / 255;
		color->rgbRed = (tempUnsigned>255 ? 255 : (BYTE)tempUnsigned);

		tempUnsigned = color->rgbGreen * tempG / 255;
		color->rgbGreen = (tempUnsigned>255 ? 255 : (BYTE)tempUnsigned);

		tempUnsigned = color->rgbBlue * tempB / 255;
		color->rgbBlue = (tempUnsigned>255 ? 255 : (BYTE)tempUnsigned);

		if (fillbackWin11NotifyIconInvert)	//fillbackcolorで色が暗いときのみ、背景を白に反転する。
		{
			if (color->rgbReserved == 0)
			{
				color->rgbRed = 255;
				color->rgbGreen = 255;
				color->rgbBlue = 255;
			}
		}
	}

	//集中モードアイコンDC作成
	//DIB section 作成, 最初と最後のアドレス取得
	hbm_DIBSection_FocusWin11Notify = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, (void**)&m_color_FocusWin11Notify_start, NULL, 0);
	m_color_FocusWin11Notify_end = m_color_FocusWin11Notify_start + (widthNotifyIcon * heightNotifyIcon);

	//リソースビットマップ(白/透明)を枠にあわせてコピー。枠はGetWin11ElementSizeで決める)
	hdcFocusWin11Notify = CreateCompatibleDC(hdc);
	SelectObject(hdcFocusWin11Notify, hbm_DIBSection_FocusWin11Notify);
	SetStretchBltMode(hdcFocusWin11Notify, HALFTONE);

	tempDC = CreateCompatibleDC(hdc);
	SelectObject(tempDC, hbmpIconFocusWin11Notify);

	GetObject(hbmpIconFocusWin11Notify, sizeof(BITMAP), &tempBitmap);

	StretchBlt(hdcFocusWin11Notify, 0, 0, widthNotifyIcon, heightNotifyIcon, tempDC, 0, 0, tempBitmap.bmWidth, tempBitmap.bmHeight, SRCCOPY);

	//ロードしたビットマップはもういらないので破棄->最後まで利用に変更
//	DeleteObject(hbmpIconFocusWin11Notify);

	for (color = m_color_FocusWin11Notify_start; color < m_color_FocusWin11Notify_end; ++color)
	{
		//色が存在するポイントはAlphaを輝度値にする(元を白/黒ビットマップにしておけばどの色からでも取れる)。こうしないと黒が表示されない
		color->rgbReserved = color->rgbRed;

		tempUnsigned = color->rgbRed * tempR / 255;
		color->rgbRed = (tempUnsigned>255 ? 255 : (BYTE)tempUnsigned);

		tempUnsigned = color->rgbGreen * tempG / 255;
		color->rgbGreen = (tempUnsigned>255 ? 255 : (BYTE)tempUnsigned);

		tempUnsigned = color->rgbBlue * tempB / 255;
		color->rgbBlue = (tempUnsigned>255 ? 255 : (BYTE)tempUnsigned);

		if (fillbackWin11NotifyIconInvert)	//fillbackcolorで色が暗いときのみ、背景を白に反転する。
		{
			if (color->rgbReserved == 0)
			{
				color->rgbRed = 255;
				color->rgbGreen = 255;
				color->rgbBlue = 255;
			}
		}

	}


	//一時DCの削除と通知ウィンドウDCのリリース
	DeleteDC(tempDC);
	ReleaseDC(hwndWin11Notify, hdc);

}


void GetWin11ElementSize(void)
{
	if (b_DebugLog)writeDebugLog_Win10("[for_win11.c] GetWin11ElementSize called.", 999);
	//RECT tempRect;

	GetTaskbarSize();
	GetWin11TaskbarType(); //レジストリで小さいタスクバー設定をしているかどうか確認

						   //元はアプリアイコン展開用ボタン幅を基準にしていたので、widthWin11Buttonが基準になっている。
						   //展開ボタンがない場合があることが判明したので、同じ値のheightTaskbar / 2に移行した。

						   //Win11(2021/11月時点)のタスクトレイアイコンサイズ(標準タスクバー)
						   //※拡大率100%の場合の値。倍率にあわせて値が変わる(例:200%なら倍の値)
						   //※WinExplorerで調べた場合には、実際の倍率によらず下記の100%換算の値が得られる。
						   //タスクバー高さ: 48
						   //アプリアイコン展開ボタン(アプリアイコン1個と同じ)幅	: 24
						   //IME、タッチキーボード、位置情報等のOSアイコン: 32
						   //時計幅: 88 = 24 * 11 / 3
						   //時計に通知が出た場合の広がり幅: 28
						   //※アイコン幅32と通知幅28の差で、通知判定を行う必要がある、ということ。
						   //WiFi等アイコンが3つある場合: 80 (アイコン1個16 x 3 + 隙間や端:8 x 4)
						   //WiFi等アイコンが3つある場合: 56 (アイコン1個16 x 2 + 隙間や端:8 x 3)

						   //Win11(2021/11月時点)のタスクトレイアイコンサイズ(レジストリ操作による『小さいタスクバー』)
						   //※拡大率100%の場合の値。倍率にあわせて値が変わる(例:200%なら倍の値)
						   //タスクバー高さ: 32
						   //アプリアイコン展開ボタン(アプリアイコン1個と同じ)幅	: 24
						   //IME、タッチキーボード、位置情報等のOSアイコン: 32
						   //時計幅: 88
						   //時計に通知が出た場合の広がり幅: 28
						   //WiFi等アイコンが3つある場合:  80 (アイコン1個16 x 3 + 隙間や端:8 x 4)
						   //WiFi等アイコンが3つある場合:  56 (アイコン1個16 x 2 + 隙間や端:8 x 3)

						   //->[結論] 小さいタスクバーの場合はタスクバー高さが変わるだけ、

	adjustWin11TrayYpos = 0;

//	if ((typeWin11Taskbar == 0) && (Win11Type < 2))	//レジストリのTaskbarSiの設定はビルド22579未満(Win11Type == 1)でないと無効
	if (typeWin11Taskbar == 0)	//レジストリのTaskbarSiの設定はビルド22579未満(Win11Type == 1)でないと無効
	{
		widthWin11Button = heightTaskbar * 3 / 4;
		if (bAdjustTrayWin11SmallTaskbar) adjustWin11TrayYpos = heightTaskbar / 4;
	}
	else
	{
		widthWin11Button = heightTaskbar / 2;		//標準の高さのタスクバーの場合
	}

	widthWin11Icon = widthWin11Button * 4 / 3;

//	defaultWin11ClockWidth = widthWin11Button * 11 / 3 - (widthWin11Button / 15) + adjustWin11ClockWidth;		//(widthWin11Button / 15)は計算上の誤差の吸収用。ここで手動調整値を適用する。

	//Ver4.2.1以降
	defaultWin11ClockWidth = widthWin11Button * 11 / 3 + adjustWin11TrayCutPosition;
	defaultWin11NotificationWidth = widthWin11Button * 7 / 6;

	if (b_DebugLog) {
		writeDebugLog_Win10("[for_win11.c][GetWin11ElementSize] (From [Taskbar Height]) widthWin11Button = ", widthWin11Button);
		writeDebugLog_Win10("[for_win11.c][GetWin11ElementSize] (From [Taskbar Height]) widthWin11Icon = ", widthWin11Icon);
		writeDebugLog_Win10("[for_win11.c][GetWin11ElementSize] (From [Taskbar Height]) defaultWin11ClockWidth = ", defaultWin11ClockWidth);
	}





	if (bEnabledWin11Notify)
	{
		if (bEnableWin11NotifyIcon) {	//TClock-Win10のWin11用通知アイコンを表示する場合
			widthWin11Notify = widthWin11Icon;		//これは自分で決めてよい値, 32, widthWin11Button * 4 / 3;
			heightWin11Notify = heightTaskbar;

			//posNotifyIcon.x = widthWin11Notify * 1 / 10;
			//widthNotifyIcon = widthWin11Notify * 8 / 10;

			posNotifyIcon.x = widthWin11Button * 0 / 3;		//0
			widthNotifyIcon = widthWin11Button * 3 / 3;		//24
			posXShowDesktopArea = widthWin11Button * 9 / 8;	//27

			if (typeWin11Taskbar == 0)
			{
				posNotifyIcon.y = heightWin11Notify * 0 / 10;
				heightNotifyIcon = heightWin11Notify * 10 / 10;
			}
			else
			{
				posNotifyIcon.y = heightWin11Notify * 1 / 10;
				heightNotifyIcon = heightWin11Notify * 8 / 10;
			}

			LoadBitMapWin11Notify();		//通知アイコンサイズが決まらないとロードできない。


											//通知数表示用のフォント作成・位置決定
			posNotifyText.x = widthNotifyIcon / 2;
			if (typeWin11Taskbar == 0)	//小さいタスクバーの場合
			{
				posNotifyText.y = heightWin11Notify * 3 / 4;
				CreateMyNotificationFont(heightWin11Notify / 2, widthNotifyIcon / 5);
			}
			else	//小さいタスクバーでない場合
			{
				posNotifyText.y = heightWin11Notify * 7 / 10;
				CreateMyNotificationFont(heightWin11Notify * 2 / 5, widthNotifyIcon / 5);
			}
		}
		else {	//TClock-Win10のWin11用通知アイコンを表示せず、デスクトップ表示領域のみ使う場合
			widthWin11Notify = widthWin11Button * 5 / 24;
			heightWin11Notify = heightTaskbar;
			posXShowDesktopArea = 0;	//27
		}
	}
	else {		//使わない場合は単にサイズをゼロにしてウィンドウは残しておく。
		widthWin11Notify = 0;
		heightWin11Notify = 0;
	}

	//Notificationクリア・描画用オブジェクト指定
	if (!hBrushWin11Notify)DeleteObject(hBrushWin11Notify);
	hBrushWin11Notify = CreateSolidBrush(RGB(0, 0, 0));
//	SelectObject(hdc, hBrushWin11Notify);

	if (!hPenWin11Notify)DeleteObject(hPenWin11Notify);
	hPenWin11Notify = CreatePen(PS_SOLID, 1, colWin11Notify);
//	SelectObject(hdc, hPenWin11Notify);

}


void GetWin11TrayWidth(void)
{
	RECT tempRect;
	GetWindowRect(hwndTrayMain, &tempRect);
	origWidthWin11Tray = tempRect.right - tempRect.left;

	HWND tempHwnd;
	POINT pos = { 0,0 };
	tempHwnd = FindWindowEx(hwndTrayMain, NULL, TEXT("TrayInputIndicatorWClass"), NULL);
	MapWindowPoints(tempHwnd, hwndTrayMain, &pos, 1);

	if (b_DebugLog)writeDebugLog_Win10("[for_win11.c][GetWin11TrayWidth] origWidthWin11Tray =", origWidthWin11Tray);
}


void SwitchToTClockBarWin11(void)
{
	return;

//	if (Win11Type < 2) return;

	if (b_DebugLog)writeDebugLog_Win10("[for_win11.c] SwitchToTClockBarWin11 called.", 999);


	HDC desktopDC = NULL;
	HDC tclockBarDC = NULL;

	DesktopDirectDraw_Win11();

	if (!b_ShowingTClockBarWin11)
	{
		b_ShowingTClockBarWin11 = TRUE;
		if ((desktopDC = GetDC(hwndDesktop)) != NULL) {
			if ((tclockBarDC = GetDC(hwndTClockBarWin11)) != NULL) {

				BitBlt(tclockBarDC, 0, 0, posXMainClock, heightMainClockFrame, desktopDC, 0, posYTaskbar, SRCCOPY);
				ReleaseDC(hwndTClockBarWin11, tclockBarDC);
			}

			ReleaseDC(hwndDesktop, desktopDC);
		}
	}
	//ShowWindow(hwndTClockBarWin11, SW_SHOW);
	ShowWindow(hwndWin11ContentBridge, SW_HIDE);

	if (b_DebugLog)writeDebugLog_Win10("[for_win11.c] SwitchToTClockBarWin11 finished.", 999);

}

void ReturnToOriginalTaskBar(void)
{
	b_ShowingTClockBarWin11 = FALSE;

	if (b_DebugLog)writeDebugLog_Win10("[for_win11.c] ReturnToOriginalTaskBar called.", 999);

	ShowWindow(hwndWin11ContentBridge, SW_SHOW);
	SetWindowPos(hwndTaskBarMain, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_NOSENDCHANGING);
	//ShowWindow(hwndTClockBarWin11, SW_HIDE);

	MoveWin11ContentBridge(2);

}



void DesktopDirectDraw_Win11(void)
{
	HWND tempDeskotopHwnd = NULL;
	HDC desktopDC = NULL;
	HDC tclockDC = NULL;
	extern HDC hdcClock;

	if (b_DebugLog) {
		writeDebugLog_Win10("[for_win11.c] DesktopDirectDraw_Win11 called.", 999);
	}


	tempDeskotopHwnd = GetDesktopWindow();	//GetDesktopWindow()がデスクトップ
	
	if ((desktopDC = GetDC(tempDeskotopHwnd)) != NULL) {
		if ((tclockDC = GetDC(hwndClockMain)) != NULL) {
			
			BitBlt(desktopDC, posXMainClock, originalPosYTaskbar, widthMainClockFrame, heightMainClockFrame, tclockDC, 0, 0, SRCCOPY);
			ReleaseDC(hwndClockMain, tclockDC);
		}

		ReleaseDC(tempDeskotopHwnd, desktopDC);
	}
}


LRESULT CALLBACK WndProcTClockBar_Win11(HWND tempHwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	if (b_DebugLog) {
		writeDebugLog_Win10("[for_win11.c][WndProcTClockBar_Win11] Window Message was recevied, message =", message);
	}

	switch (message)
	{
	case WM_MOUSEMOVE:
	case WM_MOUSEHOVER:
	case WM_MOUSELEAVE:
	case WM_LBUTTONDOWN:
	case WM_RBUTTONDOWN:
	case WM_MBUTTONDOWN:
	case WM_LBUTTONUP:
	case WM_RBUTTONUP:
	case WM_MBUTTONUP:

		if (b_DebugLog) {
			writeDebugLog_Win10("[for_win11.c][WndProcTClockBar_Win11] xPos =", GET_X_LPARAM(lParam));
			writeDebugLog_Win10("[for_win11.c][WndProcTClockBar_Win11] yPos =", GET_Y_LPARAM(lParam));
		}

		
		//		return SendMessage(hwndTaskBarMain, message, wParam, lParam);
		break;
	}

	return DefWindowProc(tempHwnd, message, wParam, lParam);
}



LRESULT CALLBACK WndProcTaskbarContentBridge_Win11(HWND tempHwnd, UINT message, WPARAM wParam, LPARAM lParam)
{


//	DesktopDirectDraw_Win11();		//とりあえずTClockを強制的にデスクトップに表示する。

/*
0を返し続けると15(WM_PAINT)が延々続いてループする。すくなくとも15はoldProcTaskbarContentBridge_Win11に渡さなければいけない。

メッセージ(標準戻り値例)

ウインドウサイズ情報を含むもの
70		WM_WINDOWPOSCHANGING
131		WM_NCCALCSIZE
71		WM_WINDOWPOSCHANGED
5		WM_SIZE


ウィンドウサイズ情報を含まないもの
133	 	WM_NCPAINT
15		WM_PAINT (通すか, BeginPaint&EndPaintしないと呼ばれ続ける)
20 		WM_ERASEBKGND
26		WM_WININICHANGE
24		WM_SHOWWINDOW	システムによりタスクバーサイズが戻されたときに1回届く。SetMainClockOnTaskTray_Win11によるタスクバー短縮では出ないためループしない。
528		WM_PARENTNOTIFY

ウィンドウサイズ情報を含むか不明なもの
738		独自メッセージ？画面スケーリングを変更すると届くが普段は届かない
739		独自メッセージ？画面スケーリングを変更すると届くが普段は届かない

*/

	//いろいろブロックを試みたが…
	//71を止めるとうまくサイズ調整ができなくなる。
	//15を止めると無限ループでNG
	//それ以外は止めても、現状のアルゴリズムでは特に効果ない。
	//デスクトップ直接描画でちらつき改善がみられるが完全ではない。

	//サイズ調節の最後は、
	//WM_WINDOWPOSCHANGED(71)が届く
	//oldProcTaskbarContentBridge_Win11の動作からWM_SIZE(5)が発生する
	//WM_SIZEに対するoldProcTaskbarContentBridge_Win11の動作が完了したら戻ってきてWM_WINDOWPOSCHANGEDが終了する。
	//この時点でサイズ調整が完了しているので、TClock用の移動を行う。ただし直接呼んでは早すぎるので、
	//PostMessage(hwndClockMain, CLOCKM_MOVEWIN11CONTENTBRIDGE, 0, 0);で呼ぶ

	//if (b_DebugLog){
	//	writeDebugLog_Win10("[for_win11.c][WndProcTaskbarContentBridge_Win11] Window Message was recevied, message =", message);
	//	writeDebugLog_Win10("[for_win11.c][WndProcTaskbarContentBridge_Win11] wParam =", (int)wParam);
	//	writeDebugLog_Win10("[for_win11.c][WndProcTaskbarContentBridge_Win11] lParam =", (int)lParam);
	//	CheckPixel_Win10(2081, posYTaskbar + 10);
	//	writeDebugLog_Win10("[for_win11.c][WndProcTaskbarContentBridge_Win11] b_ShowingTClockBarWin11 =", b_ShowingTClockBarWin11);

	//	if (message == 528)	//WM_PARENTNOTIFY
	//	{
	//		writeDebugLog_Win10("[for_win11.c] WM_PARENTNOTIFY(528)", 999);
	//		writeDebugLog_Win10("[for_win11.c] posX =", GET_X_LPARAM(lParam));
	//		writeDebugLog_Win10("[for_win11.c] posY =", GET_Y_LPARAM(lParam));
	//	}

	//		if (message == 131)	//WM_NCCALCSIZE
	//		{
	//			writeDebugLog_Win10("[for_win11.c] WM_NCCALCSIZE(131)", 999);
	//			NCCALCSIZE_PARAMS* pncsp = (NCCALCSIZE_PARAMS*)lParam;
	//			int newWidth = (int)(*pncsp).rgrc[0].right - (int)(*pncsp).rgrc[0].left;
	//			int newHeight = (int)(*pncsp).rgrc[0].bottom - (int)(*pncsp).rgrc[0].top;
	//			writeDebugLog_Win10("[for_win11.c] newWidth =", newWidth);
	//			writeDebugLog_Win10("[for_win11.c] newHeight =", newHeight);
	//		}

	//		if (message == 5)	//WM_SIZE
	//		{
	//			writeDebugLog_Win10("[for_win11.c] WM_SIZE(5)", 999);
	//			writeDebugLog_Win10("[for_win11.c] Width =", (int)(lParam & 0xFFFF));
	//			writeDebugLog_Win10("[for_win11.c] Height =", (int)((lParam >> 16) & 0xFFFF));
	//		}

	//		if ((message == 70))	//WM_WINDOWPOSCHANGING
	//		{
	//			writeDebugLog_Win10("[for_win11.c] WM_WINDOWPOSCHANGING(70)", 999);
	//			WINDOWPOS* pwinpos = (WINDOWPOS*)lParam;
	//			writeDebugLog_Win10("[for_win11.c] x =", (int)(*pwinpos).x);
	//			writeDebugLog_Win10("[for_win11.c] y =", (int)(*pwinpos).y);
	//			writeDebugLog_Win10("[for_win11.c] cx =", (int)(*pwinpos).cx);
	//			writeDebugLog_Win10("[for_win11.c] cy =", (int)(*pwinpos).cy);
	//		}

	//		if ((message == 71))	//WM_WINDOWPOSCHANGED, これをブロックするとうまく動かない
	//		{
	//			writeDebugLog_Win10("[for_win11.c] WM_WINDOWPOSCHANGED(71)", 999);
	//			WINDOWPOS* pwinpos = (WINDOWPOS*)lParam;
	//			writeDebugLog_Win10("[for_win11.c] x =", (int)(*pwinpos).x);
	//			writeDebugLog_Win10("[for_win11.c] y =", (int)(*pwinpos).y);
	//			writeDebugLog_Win10("[for_win11.c] cx =", (int)(*pwinpos).cx);
	//			writeDebugLog_Win10("[for_win11.c] cy =", (int)(*pwinpos).cy);

	//		}

	//		if (message == WM_NCPAINT)
	//		{
	//			HDC tempHDC;
	//			tempHDC = GetDCEx(tempHwnd, (HRGN)wParam, DCX_WINDOW | DCX_INTERSECTRGN);
	//			writeDebugLog_Win10("[for_win11.c] WM_NCPAINT(133), Target HDC =", (int)tempHDC);
	//			ReleaseDC(tempHwnd, tempHDC);
	//		}

	//		if (message == WM_PAINT)
	//		{
	//			writeDebugLog_Win10("[for_win11.c] WM_PAINT(15).", 999);
	//		}

	//		if (message == WM_ERASEBKGND)
	//		{
	//			writeDebugLog_Win10("[for_win11.c] WM_ERASEBKGND(20), Target HDC =", (int)wParam);
	//		}
	//		
	//		extern HDC HDC_Stored_Desktop;
	//		extern HDC HDC_Stored_TaskbarMain;
	//		extern HDC HDC_Stored_ContentBridge_Win11;
	//		extern HWND hwndDesktop;

	//		writeDebugLog_Win10("[for_win11.c] hwndDesktop =", (int)hwndDesktop);
	//		writeDebugLog_Win10("[for_win11.c] HDC_Stored_Desktop =", (int)HDC_Stored_Desktop);
	//		writeDebugLog_Win10("[for_win11.c] hwndTaskBarMain =", (int)hwndTaskBarMain);
	//		writeDebugLog_Win10("[for_win11.c] HDC_Stored_TaskbarMain =", (int)HDC_Stored_TaskbarMain);
	//		writeDebugLog_Win10("[for_win11.c] hwndWin11ContentBridge =", (int)hwndWin11ContentBridge);
	//		writeDebugLog_Win10("[for_win11.c] HDC_Stored_ContentBridge_Win11 =", (int)HDC_Stored_ContentBridge_Win11);
	//}



	LRESULT ret = 0;

	//if (message == 15) {		//WM_PAINTはBeginPaint/EndPaintしないと呼ばれ続けるのでこれでスキップする。
	//	//https://docs.microsoft.com/ja-jp/windows/win32/gdi/wm-paint
	//	PAINTSTRUCT ps;
	//	HDC hdc = BeginPaint(tempHwnd, &ps);
	//	if (b_DebugLog) {
	//		writeDebugLog_Win10("[for_win11.c] WM_PAINT(15).", 999);
	//		writeDebugLog_Win10("[for_win11.c] Target HDC =", (int)hdc);
	//		writeDebugLog_Win10("[for_win11.c] rcPaint.left =", ps.rcPaint.left);
	//		writeDebugLog_Win10("[for_win11.c] rcPaint.top =", ps.rcPaint.top);
	//		writeDebugLog_Win10("[for_win11.c] rcPaint.right =", ps.rcPaint.right);
	//		writeDebugLog_Win10("[for_win11.c] rcPaint.bottom =", ps.rcPaint.bottom);
	//	}

	//		ReleaseDC(tempHwnd, hdc);	
	//}


	if (b_DebugLog) {
		writeDebugLog_Win10("[for_win11.c][WndProcTaskbarContentBridge_Win11] Window Message was recevied, message =", message);
	}



	if (message == 528)	//WM_PARENTNOTIFY
	{

		cursorPosX = GET_X_LPARAM(lParam);
//		cursorPosY = GET_Y_LPARAM(lParam);			//タスクバー内座標
		cursorPosY = posYTaskbar + GET_Y_LPARAM(lParam);		//絶対座標


		
		//if (b_DebugLog) {
		//	writeDebugLog_Win10("[for_win11.c] WM_PARENTNOTIFY(528)", 999);
		//	writeDebugLog_Win10("[for_win11.c] posX =", GET_X_LPARAM(lParam));
		//	writeDebugLog_Win10("[for_win11.c] posY =", GET_Y_LPARAM(lParam));
		//}
	}


		ret = CallWindowProc(oldProcTaskbarContentBridge_Win11, tempHwnd, message, wParam, lParam);

		if (b_DebugLog) {
			writeDebugLog_Win10("[for_win11.c][WndProcTaskbarContentBridge_Win11] Ret =", (int)ret);
		}

	if (message == 71)		//WM_WINDOWPOSCHANGED
	{
		WINDOWPOS* pwinpos = (WINDOWPOS*)lParam;
		int tempWidth = (int)(*pwinpos).cx;
		if (b_DebugLog) {
			writeDebugLog_Win10("[for_win11.c] cx after oldProcTaskbarContentBridge_Win11 =", tempWidth);
			writeDebugLog_Win10("[for_win11.c] posXMainClock =", posXMainClock);
		}


		if (tempWidth == posXMainClock) 
		{
			if (b_DebugLog)writeDebugLog_Win10("[for_win11.c][WndProcTaskbarContentBridge_Win11] Replacement of ContentBridege completed.", 999);
		}
		else if (tempWidth == modifiedWidthTaskbar_Win11Type2)
		{
			if (b_DebugLog)writeDebugLog_Win10("[for_win11.c][WndProcTaskbarContentBridge_Win11] SetMainClockOnTaskTray_Win11(operation = 1) called due to ContentBridge resize, Size =", (int)(*pwinpos).cx);
			PostMessage(hwndClockMain, CLOCKM_MOVEWIN11CONTENTBRIDGE, 1, 0);	//Postmessage経由でSetMainClockOnTaskTray_Win11を実行する。
		}
		else if ( tempWidth == originalWidthTaskbar)	//配置が戻されたら一連のプロセスの最後に成立する。実際にはoriginalWidthTaskbarに戻るが、それ以外のケースにも対応できる
		{
			if (b_DebugLog)writeDebugLog_Win10("[for_win11.c][WndProcTaskbarContentBridge_Win11] SetMainClockOnTaskTray_Win11(operation = 0) called due to ContentBridge resize, Size =", (int)(*pwinpos).cx);
			SwitchToTClockBarWin11();
			PostMessage(hwndClockMain, CLOCKM_MOVEWIN11CONTENTBRIDGE, 0, 0);	//Postmessage経由でSetMainClockOnTaskTray_Win11を実行する。
//			SetMainClockOnTasktray_Win11();			//こんな風に直接呼ぶと早すぎてちらつき->失敗、になる。
		}

	}
	else if (message == 70)	//通知数が変わるとなぜかこれが届くようなので、通知数が変化していないかチェックする。
	{
		if (SetModifiedWidthWin11Tray())	//この関数は通知アイコンの有無が変化したらTRUEになる。
		{
			if (b_DebugLog)writeDebugLog_Win10("[for_win11.c][WndProcTaskbarContentBridge_Win11] SetMainClockOnTaskTray_Win11 called due to Notification change.", 999);
			PostMessage(hwndClockMain, CLOCKM_MOVEWIN11CONTENTBRIDGE, 0, 0);	//Postmessage経由でSetMainClockOnTaskTray_Win11を実行する。
			//			SetMainClockOnTasktray_Win11(); こんな風に直接呼ぶとタイミングがずれてうまくいかない
		}
	}
	else if (message == 131)	//WM_NCCALCSIZE
	{
		NCCALCSIZE_PARAMS* pncsp = (NCCALCSIZE_PARAMS*)lParam;
		int newWidth = (int)(*pncsp).rgrc[0].right - (int)(*pncsp).rgrc[0].left;
		if (newWidth == originalWidthTaskbar) {
			SwitchToTClockBarWin11();
		}
	}
	else if (message == 528)	//WM_NCCALCSIZE
	{
		SwitchToTClockBarWin11();
	}

//	DesktopDirectDraw_Win11();		//念のためTClockを強制的にデスクトップに表示する。

	



	SetTimer(hwndClockMain, IDTIMERDLL_WIN11TYPE2_SHOW_TASKBAR, TIMEOUT_MS_TCLOCKBARWIN11, NULL);

	return ret;
}


static int s_win11TrayMsgTraceCount = 0;
static int s_missingWin11HandlesCount = 0;
static BOOL s_win11RelayoutInProgress = FALSE;

static void TryRelayoutWin11Tasktray(const char* reason)
{
	char strLog[256];

	if (s_win11RelayoutInProgress) return;
	if (!IsWindow(hwndClockMain)) return;

	s_win11RelayoutInProgress = TRUE;
	if (b_DebugLog) {
		wsprintf(strLog, "[for_win11.c] TryRelayoutWin11Tasktray reason=%s", reason);
		WriteDebugDLL_New(strLog);
	}
	SetMainClockOnTasktray_Win11();
	s_win11RelayoutInProgress = FALSE;
}

static void TraceWin11TrayMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
	char strLog[256];
	NMHDR* nmh;

	if (!b_DebugLog) return;
	if (s_win11TrayMsgTraceCount >= 400) return;

	if (message == WM_NOTIFY && lParam) {
		nmh = (NMHDR*)lParam;
		wsprintf(strLog, "[for_win11.c][SubclassTrayProc_Win11] msg=%u WM_NOTIFY code=%d", message, (int)nmh->code);
	}
	else {
		wsprintf(strLog, "[for_win11.c][SubclassTrayProc_Win11] msg=%u wParam=%u", message, (UINT)wParam);
	}
	WriteDebugDLL_New(strLog);
	s_win11TrayMsgTraceCount++;
}
// Added by TTTT for Win10AU (WIN10RS1) compatibility
// Imported from TClockLight-tclocklight-kt160911, dll/Wndproc.c
/*------------------------------------------------
subclass procedure of the tray
--------------------------------------------------*/
LRESULT CALLBACK SubclassTrayProc_Win11(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
	//このコード内ではhwndがhwndTrayMainであり、他の多くの場合(hwnd=hwndClockMain)と異なるなので注意すること！
	//タスクトレイはメインのタスクバーにしか存在しないので、それ以外には使えないコールバック関数になっている。

	UNREFERENCED_PARAMETER(dwRefData);

	TraceWin11TrayMessage(message, wParam, lParam);

	//Win11では、TClockはタスクトレイの外にある。
	//このプロシージャでは、タスクトレイの本来の長さを取得し、そのうち右の時計を切り落とすための操作を行っている。

	switch (message)
	{
		case (WM_USER + 100):	//1124
		{
			LRESULT ret;
			ret = DefSubclassProc(hwnd, message, wParam, lParam);
			return ret;
		}
		case (WM_NCCALCSIZE):	//131
		{
			int newWidth;
			NCCALCSIZE_PARAMS* pncsp = (NCCALCSIZE_PARAMS*)lParam;

			newWidth = (int)(*pncsp).rgrc[0].right - (int)(*pncsp).rgrc[0].left;

				if (b_DebugLog) {
					writeDebugLog_Win10("[for_win11.c][SubclassTrayProc_Win11] WM_NCCALCSIZE received, wParam = ", (int)wParam);
					writeDebugLog_Win10("[for_win11.c][SubclassTrayProc_Win11] newWidth = ", newWidth);
				}

			if (newWidth != modifiedWidthWin11Tray) {
				origWidthWin11Tray = newWidth;
				SetModifiedWidthWin11Tray();
				TryRelayoutWin11Tasktray("WM_NCCALCSIZE");
			}
			if (b_DebugLog) {
				writeDebugLog_Win10("[for_win11.c][SubclassTrayProc_Win11] origWidthWin11Tray =", origWidthWin11Tray);
			}
			break;
		}
		case WM_SIZE:		//5
		{
			TryRelayoutWin11Tasktray("WM_SIZE");
			break;
		}
		case WM_WINDOWPOSCHANGED:	//71
		{
			TryRelayoutWin11Tasktray("WM_WINDOWPOSCHANGED");
			break;
		}
		case WM_NOTIFY:		//78
		{
			LRESULT ret;
			NMHDR* nmh = (NMHDR*)lParam;
			if (!nmh) break;

			if (nmh->code != PGN_CALCSIZE) {
				break;
			}
			if (b_DebugLog)writeDebugLog_Win10("[for_win11.c][SubclassTrayProc_Win11] SetMainClockOnTasktray_Win11 called by WM_NOTIFY(78) + PGN_CALCSIZE, origWidthWin11Tray = ", origWidthWin11Tray);
			TryRelayoutWin11Tasktray("WM_NOTIFY_PGN_CALCSIZE");
			ret = DefSubclassProc(hwnd, message, wParam, lParam);
			return ret;
		}
		case WM_NCDESTROY:
		{
			RemoveWindowSubclass(hwnd, SubclassTrayProc_Win11, uIdSubclass);
			return DefSubclassProc(hwnd, message, wParam, lParam);
		}
	}

	return DefSubclassProc(hwnd, message, wParam, lParam);
}








/*------------------------------------------------
subclass procedure of the Win11 Tclock Notify Window (2021/11)
--------------------------------------------------*/
extern BOOL IsVertTaskbar(HWND hwnd);

static BOOL g_w11DesktopHot = FALSE;
static BOOL g_w11DesktopDown = FALSE;

static BOOL w11_hit_desktop(HWND window, LPARAM point)
{
 RECT client;
 POINT pos = { GET_X_LPARAM(point), GET_Y_LPARAM(point) };
 return !IsVertTaskbar(hwndTaskBarMain) && GetClientRect(window, &client) &&
  PtInRect(&client, pos) && pos.x >= posXShowDesktopArea;
}

static COLORREF w11_tint_desktop(COLORREF base, int amount)
{
 int target = GetRValue(base) + GetGValue(base) + GetBValue(base) < 384 ? 255 : 0;
 return RGB((GetRValue(base) * (100 - amount) + target * amount) / 100,
  (GetGValue(base) * (100 - amount) + target * amount) / 100,
  (GetBValue(base) * (100 - amount) + target * amount) / 100);
}

static COLORREF w11_capture_material(HDC screen, LONG x, LONG y)
{
 HDC memory = CreateCompatibleDC(screen);
 HBITMAP bitmap = NULL;
 HGDIOBJ previous = NULL;
 RGBQUAD* pixels = NULL;
 BITMAPINFO info = { 0 };
 COLORREF color = CLR_INVALID;
 if (!memory) return color;
 info.bmiHeader.biSize = sizeof(info.bmiHeader);
 info.bmiHeader.biWidth = 3;
 info.bmiHeader.biHeight = -1;
 info.bmiHeader.biPlanes = 1;
 info.bmiHeader.biBitCount = 32;
 info.bmiHeader.biCompression = BI_RGB;
 bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, (void**)&pixels, NULL, 0);
 if (bitmap && pixels) {
  previous = SelectObject(memory, bitmap);
  if (previous && previous != HGDI_ERROR && BitBlt(memory, 0, 0, 3, 1, screen, x - 2, y, SRCCOPY) && GdiFlush()) {
   color = RGB((pixels[0].rgbRed + pixels[1].rgbRed + pixels[2].rgbRed) / 3,
    (pixels[0].rgbGreen + pixels[1].rgbGreen + pixels[2].rgbGreen) / 3,
    (pixels[0].rgbBlue + pixels[1].rgbBlue + pixels[2].rgbBlue) / 3);
  }
  if (previous && previous != HGDI_ERROR) SelectObject(memory, previous);
 }
 if (bitmap) DeleteObject(bitmap);
 DeleteDC(memory);
 return color;
}

static COLORREF w11_read_material(void)
{
 static COLORREF cached = CLR_INVALID;
 static DWORD cachedLight = MAXDWORD;
 RECT task, clock, strip;
 MONITORINFO monitor = { sizeof(monitor) };
 DWORD light = 1, length = sizeof(light);
 COLORREF color = CLR_INVALID;
 LONG x, y;
 HDC screen;
 // The desktop button follows the native taskbar body, including automatic-background mode.
 RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
  L"SystemUsesLightTheme", RRF_RT_REG_DWORD, NULL, &light, &length);
 if (cachedLight != light) { cached = CLR_INVALID; cachedLight = light; }
 if (GetWindowRect(hwndTaskBarMain, &task) && GetWindowRect(hwndClockMain, &clock) &&
     GetMonitorInfoW(MonitorFromWindow(hwndTaskBarMain, MONITOR_DEFAULTTONEAREST), &monitor) &&
     tbe_get_strip(&task, &monitor.rcMonitor, &strip)) {
  // Stay outside both clock surfaces and away from the 1px border and centered icons.
  x = clock.left - 4;
  y = strip.top == task.top ? task.bottom - 2 : task.top + 1;
  if (x - 2 >= task.left && x < task.right && y >= task.top && y < task.bottom) {
   screen = GetDC(NULL);
   if (screen) {
    color = w11_capture_material(screen, x, y);
    ReleaseDC(NULL, screen);
   }
  }
 }
 if (color != CLR_INVALID) cached = color;
 // A locked input desktop can reject capture. Retain the last native color for this theme.
 if (cached != CLR_INVALID) return cached;
 return light ? RGB(243, 243, 243) : RGB(32, 32, 32);
}

static void w11_draw_desktop(HDC dc, COLORREF material)
{
 RECT area = { posXShowDesktopArea, 0, widthWin11Notify, heightWin11Notify };
 int saved;
 if (IsVertTaskbar(hwndTaskBarMain) || area.right <= area.left || area.bottom <= 0) return;
 saved = SaveDC(dc);
 if (!saved) return;
 IntersectClipRect(dc, area.left, area.top, area.right, area.bottom);
 // Keep the desktop button consistent with the native taskbar material.
 {
  HBRUSH brush = CreateSolidBrush(material);
  if (brush) { FillRect(dc, &area, brush); DeleteObject(brush); }
 }
 if (g_w11DesktopHot) {
  for (LONG y = area.top; y < area.bottom; ++y) {
   for (LONG x = area.left; x < area.right; ++x) {
    COLORREF color = GetPixel(dc, x, y);
    if (color != CLR_INVALID) SetPixelV(dc, x, y, w11_tint_desktop(color, g_w11DesktopDown ? 16 : 8));
   }
  }
 }
 // Keep the idle surface continuous; show a subtle separator only while hovered.
 if (g_w11DesktopHot) {
  for (LONG y = area.top; y < area.bottom; ++y) {
   COLORREF color = GetPixel(dc, area.left, y);
   if (color != CLR_INVALID) SetPixelV(dc, area.left, y, w11_tint_desktop(color, 8));
  }
 }
 RestoreDC(dc, saved);
 tbe_draw_strip(dc, hwndWin11Notify, hwndTaskBarMain);
}

// The native taskbar composes its child GDI surfaces; keep the desktop material opaque.
// The layered popup forwards pointer actions to the existing desktop button.
static HWND g_w11DesktopSurface;
static BOOL g_w11DesktopReady;
static TBE_FRAME g_w11DesktopFrame = {0};

void w11_close_desktop(void)
{
 g_w11DesktopHot = FALSE;
 g_w11DesktopDown = FALSE;
 if (hwndWin11Notify && GetCapture() == hwndWin11Notify) ReleaseCapture();
 if (g_w11DesktopSurface) DestroyWindow(g_w11DesktopSurface);
 tbe_release_frame(&g_w11DesktopFrame);
 tbe_reset_color();
 g_w11DesktopSurface = NULL;
 g_w11DesktopReady = FALSE;
}

// The visual popup must follow taskbar visibility and fullscreen transitions.
static BOOL w11_can_present(void)
{
 RECT client;
 return !IsVertTaskbar(hwndTaskBarMain) && tbs_can_present(hwndWin11Notify, hwndTaskBarMain) &&
  GetClientRect(hwndWin11Notify, &client) && client.right > posXShowDesktopArea;
}

static void w11_sync_desktop(void)
{
 if (!g_w11DesktopSurface) return;
 if (!g_w11DesktopReady || !w11_can_present()) {
  g_w11DesktopHot = FALSE;
  g_w11DesktopDown = FALSE;
  if (GetCapture() == hwndWin11Notify) ReleaseCapture();
  ShowWindow(g_w11DesktopSurface, SW_HIDE);
  return;
 }
 tbs_sync_order(g_w11DesktopSurface, hwndTaskBarMain);
}

static LRESULT CALLBACK w11_surface_proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
 switch (message) {
 case WM_TIMER:
  if (wParam == 1) { w11_sync_desktop(); return 0; }
  break;
 case WM_MOUSEACTIVATE:
  return MA_NOACTIVATE;
 case WM_MOUSEMOVE:
 case WM_MOUSELEAVE:
 case WM_LBUTTONDOWN:
 case WM_LBUTTONUP:
 case WM_RBUTTONDOWN:
  if (IsWindow(hwndWin11Notify)) return SendMessageW(hwndWin11Notify, message, wParam, lParam);
  return 0;
 case WM_THEMECHANGED:
 case WM_DWMCOLORIZATIONCOLORCHANGED:
 case WM_SETTINGCHANGE:
 case WM_DISPLAYCHANGE:
#ifdef WM_DPICHANGED
 case WM_DPICHANGED:
#endif
  tbe_reset_color();
  if (IsWindow(hwndWin11Notify)) InvalidateRect(hwndWin11Notify, NULL, FALSE);
  break;
 case WM_NCDESTROY:
  if (g_w11DesktopSurface == hwnd) {
   tbe_release_frame(&g_w11DesktopFrame);
   tbe_reset_color();
   g_w11DesktopSurface = NULL;
   g_w11DesktopReady = FALSE;
  }
  SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)DefWindowProcW);
  break;
 }
 return DefWindowProcW(hwnd, message, wParam, lParam);
}

static void w11_present_desktop(HDC dc)
{
 RECT window, client;
 COLORREF material;
 HDC screen = NULL, memory = NULL;
 RGBQUAD* pixels = NULL;
 POINT destination, source = { 0, 0 };
 SIZE size;
 BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
 if (!w11_can_present()) {
  w11_sync_desktop();
  return;
 }
 if (!GetWindowRect(hwndWin11Notify, &window) || !GetClientRect(hwndWin11Notify, &client) ||
     client.right <= posXShowDesktopArea || client.bottom <= 0) {
  if (g_w11DesktopSurface) ShowWindow(g_w11DesktopSurface, SW_HIDE);
  return;
 }
 // Reconcile hover with the actual pointer; child/popup leave notifications can overlap.
 {
  POINT pointer;
  if (GetCursorPos(&pointer))
   g_w11DesktopHot = PtInRect(&window, pointer) && pointer.x >= window.left + posXShowDesktopArea;
 }
 // Construct one complete image for both destinations before either is presented.
 material = w11_read_material();
 if (!g_w11DesktopSurface) {
  g_w11DesktopSurface = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE |
   WS_EX_TOOLWINDOW, L"STATIC", L"TClockDesktopSurface", WS_POPUP,
   window.left, window.top, client.right, client.bottom, hwndWin11Notify, NULL, hmod, NULL);
  if (!g_w11DesktopSurface) return;
  SetWindowLongPtrW(g_w11DesktopSurface, GWLP_WNDPROC, (LONG_PTR)w11_surface_proc);
  SetTimer(g_w11DesktopSurface, 1, 100, NULL);
 }
 screen = GetDC(NULL);
 if (!screen) return;
 if (!tbe_ensure_frame(&g_w11DesktopFrame, client.right, client.bottom)) {
  ReleaseDC(NULL, screen);
  return;
 }
 memory = g_w11DesktopFrame.dc;
 pixels = g_w11DesktopFrame.pixels;
 ZeroMemory(pixels, (SIZE_T)client.right * client.bottom * sizeof(*pixels));
 w11_draw_desktop(memory, material);
 GdiFlush();
 // Fully transparent pixels must also have zero premultiplied RGB.
 for (LONG y = 0; y < client.bottom; ++y)
  ZeroMemory(pixels + (SIZE_T)y * client.right, (SIZE_T)max(0, posXShowDesktopArea) * sizeof(*pixels));
 for (LONG y = 0; y < client.bottom; ++y)
  for (LONG x = max(0, posXShowDesktopArea); x < client.right; ++x)
   pixels[(SIZE_T)y * client.right + x].rgbReserved = 255;
 // Leave the notification icon pixels untouched; transfer only the desktop button.
 BitBlt(dc, max(0, posXShowDesktopArea), 0, client.right - max(0, posXShowDesktopArea),
  client.bottom, memory, max(0, posXShowDesktopArea), 0, SRCCOPY);
  destination.x = window.left;
  destination.y = window.top;
  size.cx = client.right;
  size.cy = client.bottom;
  if (UpdateLayeredWindow(g_w11DesktopSurface, screen, &destination, &size, memory, &source,
      0, &blend, ULW_ALPHA)) {
   g_w11DesktopReady = TRUE;
   w11_sync_desktop();
  }
 ReleaseDC(NULL, screen);
}

LRESULT CALLBACK WndProcWin11Notify(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	HWND tempHwnd;
	tempHwnd = hwnd;

	//このコールバック関数はhwndWin11Notificationとの組み合わせででしか正しく動作しないので、原則としてhwnd = hwndWin11Notifyだがコールバック関数なのでtempHwndで処理している


//	if (b_DebugLog) writeDebugLog_Win10("[for_win11.c][WndProcWin11Notify] Window Message was recevied, message = ", message);


	switch (message) //Win11タスクトレイ通知アイコン部に操作を転送
	{
        case WM_PAINT:
        {
            PAINTSTRUCT paint;
            HDC dc = BeginPaint(hwnd, &paint);
            // Paint the horizontal desktop-only surface through the validated paint DC.
            if (!bEnableWin11NotifyIcon && !IsVertTaskbar(hwndTaskBarMain))
                w11_present_desktop(dc);
            else
                DrawWin11Notify(TRUE);
            EndPaint(hwnd, &paint);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEMOVE:
        {
            BOOL hot = w11_hit_desktop(hwnd, lParam);
            HWND tracking = g_w11DesktopSurface && IsWindowVisible(g_w11DesktopSurface) ? g_w11DesktopSurface : hwnd;
            TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, tracking, 0 };
            TrackMouseEvent(&track);
            if (hot != g_w11DesktopHot) {
                g_w11DesktopHot = hot;
                DrawWin11Notify(TRUE);
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            if (g_w11DesktopHot) {
                g_w11DesktopHot = FALSE;
                DrawWin11Notify(TRUE);
            }
            return 0;
        case WM_LBUTTONUP:
            if (g_w11DesktopDown) {
                BOOL activate = w11_hit_desktop(hwnd, lParam);
                g_w11DesktopDown = FALSE;
                if (GetCapture() == hwnd) ReleaseCapture();
                DrawWin11Notify(TRUE);
                if (activate) ShellExecuteW(NULL, L"open", L"explorer.exe", L"shell:::{3080F90D-D7AD-11D9-BD98-0000947B0257}", NULL, SW_SHOWNORMAL);
                return 0;
            }
            break;
        case WM_CAPTURECHANGED:
            if (g_w11DesktopDown) {
                g_w11DesktopDown = FALSE;
                DrawWin11Notify(TRUE);
            }
            break;
        case WM_LBUTTONDOWN:
            if (w11_hit_desktop(hwnd, lParam)) {
                g_w11DesktopHot = TRUE;
                g_w11DesktopDown = TRUE;
                SetCapture(hwnd);
                DrawWin11Notify(TRUE);
                return 0;
            }
			//ここに、押された場所がposXShowDesktopAreaより右ならデスクトップを表示する、というのを実装する*****
			if (GET_X_LPARAM(lParam) > posXShowDesktopArea) {
				//https://www.ka-net.org/blog/?p=8432
				//http://katsura-kotonoha.sakura.ne.jp/prog/win/tip00024.shtml
				//https://andromemo.blog.jp/archives/35317591.html
				if (b_DebugLog)("[for_win11.c][WndProcWin11Notify] ToggleDesktop caled.", 999);
				ShellExecuteW(NULL, L"open", L"explorer.exe", L"shell:::{3080F90D-D7AD-11D9-BD98-0000947B0257}", NULL, SW_SHOWNORMAL);
			}
			else {
				ShellExecuteW(NULL, L"open", L"ms-actioncenter:", NULL, NULL, SW_SHOWNORMAL);
			}
			break;
		case WM_RBUTTONDOWN:
		{
			POINT pos = { 0,0 };
			MapWindowPoints(hwnd, GetDesktopWindow(), &pos, 1);
			PostMessage(hwndTClockExeMain, WM_CONTEXTMENU, wParam, (LPARAM)MAKELONG(pos.x, pos.y));		//正しい場所にメニューを出すために位置情報を画面上の絶対座標に変えて送る必要がある。
			return 0;
		}
		case WM_NCDESTROY:
		{
            w11_close_desktop();
            g_w11DesktopHot = FALSE;
            g_w11DesktopDown = FALSE;
			if ((WNDPROC)GetWindowLongPtr(hwnd, GWLP_WNDPROC) == WndProcWin11Notify) {
				SubclassWindow(hwnd, DefWindowProc);
			}
			if (hwndWin11Notify == hwnd) {
				hwndWin11Notify = NULL;
			}
			return DefWindowProc(hwnd, message, wParam, lParam);
		}
	}
	return DefWindowProc(hwnd, message, wParam, lParam);
}







void UpdateHdcYesWin11Notify(int num_notify)
{
	if (b_DebugLog)writeDebugLog_Win10("[for_win11.c]UpdateHdcYesWin11Notify called with num_notify =", num_notify);

	HDC tempDC;
	BYTE tempR, tempG, tempB;
	BITMAP tempBitmap;
	unsigned tempUnsigned;
	RGBQUAD* color;

	if (!hdcYesWin11Notify || !hbmpIconYesWin11Notify)return;

//	hbmpIconYesWin11Notify = LoadBitmap(hmod, IDB_BITMAP4);	

	tempR = GetRValue(colWin11Notify);
	tempG = GetGValue(colWin11Notify);
	tempB = GetBValue(colWin11Notify);

	tempDC = CreateCompatibleDC(hdcYesWin11Notify);
	SelectObject(tempDC, hbmpIconYesWin11Notify);
	GetObject(hbmpIconYesWin11Notify, sizeof(BITMAP), &tempBitmap);

	StretchBlt(hdcYesWin11Notify, 0, 0, widthNotifyIcon, heightNotifyIcon, tempDC, 0, 0, tempBitmap.bmWidth, tempBitmap.bmHeight, SRCCOPY);



	//for (color = m_color_YesWin11Notify_start; color < m_color_YesWin11Notify_end; ++color)
	//{
	//	color->rgbReserved = color->rgbRed;

	//	tempUnsigned = color->rgbRed * tempR / 255;
	//	color->rgbRed = (tempUnsigned>255 ? 255 : (BYTE)tempUnsigned);

	//	tempUnsigned = color->rgbGreen * tempG / 255;
	//	color->rgbGreen = (tempUnsigned>255 ? 255 : (BYTE)tempUnsigned);

	//	tempUnsigned = color->rgbBlue * tempB / 255;
	//	color->rgbBlue = (tempUnsigned>255 ? 255 : (BYTE)tempUnsigned);

	//	if (fillbackWin11NotifyIconInvert)	//fillbackcolorで色が暗いときのみ、背景を白に反転する。
	//	{
	//		if (color->rgbReserved == 0)
	//		{
	//			color->rgbRed = 255;
	//			color->rgbGreen = 255;
	//			color->rgbBlue = 255;
	//		}
	//	}
	//}


	DeleteDC(tempDC);


	SetTextAlign(hdcYesWin11Notify, TA_CENTER | TA_BOTTOM);
	SelectObject(hdcYesWin11Notify, hFontNotify);
	SetBkMode(hdcYesWin11Notify, TRANSPARENT);
	//if (fillbackWin11NotifyIconInvert) {
	//	SetTextColor(hdcYesWin11Notify, 0x00FFFFFF);
	//}
	//else {
		SetTextColor(hdcYesWin11Notify, 0x00000000);
	//}
	WCHAR tempString[3];

	wsprintfW(tempString, L"%d", num_notify);
	if (num_notify < 10) {
		if (!TextOutW(hdcYesWin11Notify, posNotifyText.x, posNotifyText.y - posNotifyIcon.y, tempString, 1) && b_DebugLog) {
			writeDebugLog_Win10("[for_win11.c][DrawWin11Notify] TextOutW failed(tag=1)", 999);
			writeDebugLog_Win10("[for_win11.c][DrawWin11Notify] GetLastError=", (int)GetLastError());
		}
	}
	else {
		if (!TextOutW(hdcYesWin11Notify, posNotifyText.x, posNotifyText.y - posNotifyIcon.y, tempString, 2) && b_DebugLog) {
			writeDebugLog_Win10("[for_win11.c][DrawWin11Notify] TextOutW failed(tag=2)", 999);
			writeDebugLog_Win10("[for_win11.c][DrawWin11Notify] GetLastError=", (int)GetLastError());
		}
	}


	for (color = m_color_YesWin11Notify_start; color < m_color_YesWin11Notify_end; ++color)
	{
		color->rgbReserved = color->rgbRed;

		tempUnsigned = color->rgbRed * tempR / 255;
		color->rgbRed = (tempUnsigned>255 ? 255 : (BYTE)tempUnsigned);

		tempUnsigned = color->rgbGreen * tempG / 255;
		color->rgbGreen = (tempUnsigned>255 ? 255 : (BYTE)tempUnsigned);

		tempUnsigned = color->rgbBlue * tempB / 255;
		color->rgbBlue = (tempUnsigned>255 ? 255 : (BYTE)tempUnsigned);

		if (fillbackWin11NotifyIconInvert)	//fillbackcolorで色が暗いときのみ、背景を白に反転する。
		{
			if (color->rgbReserved == 0)
			{
				color->rgbRed = 255;
				color->rgbGreen = 255;
				color->rgbBlue = 255;
			}
		}
	}



}


void DrawWin11Notify(BOOL b_forceUpdate)
{
	if (IsVertTaskbar(hwndTaskBarMain) && g_w11DesktopSurface) ShowWindow(g_w11DesktopSurface, SW_HIDE);
	if (b_DebugLog)writeDebugLog_Win10("[for_win11.c] DrawWin11Notify called with bExistWin11Notify =", bExistWin11Notify);

	HDC hdc;
	BOOL b_update = b_forceUpdate;
	extern COLORREF originalColorTaskbar_ForWin11Notify;
	extern COLORREF originalColorTaskbar;
	extern COLORREF originalColorTaskbarEdge;

	hdc = GetDC(hwndWin11Notify);

	if (!hdc)	//bWin11Mainは自明(呼ばれる前に判定済み)。
	{	//通知ウィンドウが消されていたら作り直す。
		ReCreateWin11Notify();
	}
	else if (!bEnableWin11NotifyIcon && !IsVertTaskbar(hwndTaskBarMain))
	{
		// Avoid painting the legacy white separator before the desktop-only button.
		w11_present_desktop(hdc);
		ReleaseDC(hwndWin11Notify, hdc);
	}
	else if (bEnableWin11NotifyIcon)
	{
		static COLORREF presentedEdge = CLR_INVALID;
		RECT edgeArea;
		COLORREF edgeColor = tbe_sample_strip(NULL, hwndWin11Notify, hwndTaskBarMain, &edgeArea);
		if (edgeColor != presentedEdge) b_update = TRUE;
		intWin11FocusAssist = GetFocusAssistState();
		intWin11NotificationNumber = GetNotificationNumber();
		if (b_DebugLog) {
			static DWORD s_lastSkipLogTick = 0;
			DWORD nowTick = GetTickCount();
			if ((intWin11FocusAssist <= 0) && (intWin11NotificationNumber <= 0) &&
				((s_lastSkipLogTick == 0) || (nowTick - s_lastSkipLogTick >= 5000))) {
				s_lastSkipLogTick = nowTick;
				writeDebugLog_Win10("[for_win11.c][DrawWin11Notify] Skip notify icon draw (focus/notify <= 0).", 999);
				writeDebugLog_Win10("[for_win11.c][DrawWin11Notify] focusAssist =", intWin11FocusAssist);
				writeDebugLog_Win10("[for_win11.c][DrawWin11Notify] notificationNumber =", intWin11NotificationNumber);
			}
		}

		if (intWin11FocusAssistPrev != intWin11FocusAssist)
		{
			b_update = TRUE;
			intWin11FocusAssistPrev = intWin11FocusAssist;
		}

		if (intWin11NotificationNumberPrev != intWin11NotificationNumber)
		{
			b_update = TRUE;
			UpdateHdcYesWin11Notify(intWin11NotificationNumber);
			intWin11NotificationNumberPrev = intWin11NotificationNumber;
		}

		if (b_forceUpdate) {
			UpdateHdcYesWin11Notify(intWin11NotificationNumber);
			//b_update = TRUE;	//宣言時に入れているので不要。
		}

		if (b_update)
		{
			if (fillbackcolor) 
			{
				FillBack(hdcWin11Notify, widthWin11Notify, heightWin11Notify);
			}
			else 
			{
				//if (Win11Type == 2)
				//{
				//	originalColorTaskbar_ForWin11Notify = originalColorTaskbar;
				//	FillBack(hdcWin11Notify, widthWin11Notify, heightWin11Notify);
				//}
				//else
				{
					SelectObject(hdcWin11Notify, hBrushWin11Notify);
					PatBlt(hdcWin11Notify, 0, 0, widthWin11Notify, heightWin11Notify, BLACKNESS);
				}
			}
			
			//hPenWin11Notify = CreatePen(PS_SOLID, 1, colWin11Notify);
			SelectObject(hdcWin11Notify, hPenWin11Notify);
			MoveToEx(hdcWin11Notify, posXShowDesktopArea, 0, NULL);
			LineTo(hdcWin11Notify, posXShowDesktopArea, heightWin11Notify);

			//if (Win11Type == 2) {		//Win11Type2での上端ライン再現
			//	hPenWin11Notify = CreatePen(PS_SOLID, 1, originalColorTaskbarEdge);
			//	SelectObject(hdcWin11Notify, hPenWin11Notify);
			//	MoveToEx(hdcWin11Notify, 0, 0, NULL);
			//	LineTo(hdcWin11Notify, widthWin11Notify, 0);
			//}


//			if (fillbackcolor || (Win11Type == 2)) {
			if (fillbackcolor) {

				if (intWin11FocusAssist > 0)
				{
					TransparentBlt(hdcWin11Notify, posNotifyIcon.x, posNotifyIcon.y, widthNotifyIcon, heightNotifyIcon, hdcFocusWin11Notify, 0, 0, widthNotifyIcon, heightNotifyIcon, (fillbackWin11NotifyIconInvert ? RGB(255, 255, 255) : RGB(0, 0, 0)));
				}
				else if (intWin11NotificationNumber > 0)
				{
					TransparentBlt(hdcWin11Notify, posNotifyIcon.x, posNotifyIcon.y, widthNotifyIcon, heightNotifyIcon, hdcYesWin11Notify, 0, 0, widthNotifyIcon, heightNotifyIcon, (fillbackWin11NotifyIconInvert ? RGB(255, 255, 255) : RGB(0, 0, 0)));
				}
				else
				{
					TransparentBlt(hdcWin11Notify, posNotifyIcon.x, posNotifyIcon.y, widthNotifyIcon, heightNotifyIcon, hdcNoWin11Notify, 0, 0, widthNotifyIcon, heightNotifyIcon, (fillbackWin11NotifyIconInvert ? RGB(255, 255, 255) : RGB(0, 0, 0)));

				}

				RGBQUAD* color;
				for (color = m_color_Win11Notify_start; color < m_color_Win11Notify_end; ++color) {
					color->rgbReserved = 255;
				}
			}
			else {
				if (intWin11FocusAssist > 0)
				{
					BitBlt(hdcWin11Notify, posNotifyIcon.x, posNotifyIcon.y, widthNotifyIcon, heightNotifyIcon, hdcFocusWin11Notify, 0, 0, SRCCOPY);
				}
				else if (intWin11NotificationNumber > 0)
				{
					BitBlt(hdcWin11Notify, posNotifyIcon.x, posNotifyIcon.y, widthNotifyIcon, heightNotifyIcon, hdcYesWin11Notify, 0, 0, SRCCOPY);
				}
				else
				{
					BitBlt(hdcWin11Notify, posNotifyIcon.x, posNotifyIcon.y, widthNotifyIcon, heightNotifyIcon, hdcNoWin11Notify, 0, 0, SRCCOPY);
				}
			}

			// Include the native edge before the full-width notification frame is exposed.
			tbe_draw_strip(hdcWin11Notify, hwndWin11Notify, hwndTaskBarMain);
			if (BitBlt(hdc, 0, 0, widthWin11Notify, heightWin11Notify, hdcWin11Notify, 0, 0, SRCCOPY))
				presentedEdge = edgeColor;
		}

		w11_present_desktop(hdc);
		ReleaseDC(hwndWin11Notify, hdc);
	}
	else 
	{
		if (b_DebugLog) {
			static DWORD s_lastDisabledLogTick = 0;
			DWORD nowTick = GetTickCount();
			if ((s_lastDisabledLogTick == 0) || (nowTick - s_lastDisabledLogTick >= 5000)) {
				s_lastDisabledLogTick = nowTick;
				writeDebugLog_Win10("[for_win11.c][DrawWin11Notify] Win11 notify icon disabled (bEnableWin11NotifyIcon == FALSE).", 999);
			}
		}
		if (fillbackcolor)
		{
			FillBack(hdc, widthWin11Notify, heightWin11Notify);
		}
		else
		{
			//if (Win11Type == 2)
			//{
			//	originalColorTaskbar_ForWin11Notify = originalColorTaskbar;
			//	FillBack(hdc, widthWin11Notify, heightWin11Notify);
			//}
			//else
			{
				SelectObject(hdc, hBrushWin11Notify);
				PatBlt(hdc, 0, 0, widthWin11Notify, heightWin11Notify, BLACKNESS);
			}
		}

		//hPenWin11Notify = CreatePen(PS_SOLID, 1, colWin11Notify);
		SelectObject(hdc, hPenWin11Notify);
		MoveToEx(hdc, posXShowDesktopArea, 0, NULL);
		LineTo(hdc, posXShowDesktopArea, heightWin11Notify);

		//if (Win11Type == 2) {		//Win11Type2での上端ライン再現
		//	hPenWin11Notify = CreatePen(PS_SOLID, 1, originalColorTaskbarEdge);
		//	SelectObject(hdc, hPenWin11Notify);
		//	MoveToEx(hdc, 0, 0, NULL);
		//	LineTo(hdc, widthWin11Notify, 0);
		//}

		w11_present_desktop(hdc);
		ReleaseDC(hwndWin11Notify, hdc);
	}
}


static BOOL IsHideClockPolicyEnabled(void)
{
	HKEY hkey;
	DWORD reg_data = 0;
	DWORD regtype = 0;
	DWORD size = sizeof(DWORD);

	if (RegOpenKeyEx(HKEY_CURRENT_USER, "Software\\Microsoft\\Windows\\CurrentVersion\\Policies\\Explorer", 0, KEY_QUERY_VALUE, &hkey) != ERROR_SUCCESS) {
		return FALSE;
	}

	if (RegQueryValueEx(hkey, "HideClock", NULL, &regtype, (LPBYTE)&reg_data, &size) != ERROR_SUCCESS) {
		RegCloseKey(hkey);
		return FALSE;
	}

	RegCloseKey(hkey);
	return (regtype == REG_DWORD && reg_data != 0);
}
BOOL w11_is_clock_hidden(void)
{
	return IsHideClockPolicyEnabled();
}

// Windows setting "Show time and date in the system tray". A missing value means shown.
// Independent of the HideClock policy: the shell clock exists only while both allow it.
BOOL w11_is_clock_enabled(void)
{
	DWORD value = 1, size = sizeof(value);

	if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced",
		L"ShowSystrayDateTimeValueName", RRF_RT_REG_DWORD, NULL, &value, &size) != ERROR_SUCCESS) return TRUE;
	return value != 0;
}

BOOL SetModifiedWidthWin11Tray(void) //戻り値はアイコンの有無が変化したかどうか：変化したらTRUE
{
	BOOL bPrev;
	bPrev = bExistWin11Notify;


	bExistWin11Notify = FALSE;
	cutOffWidthWin11Tray = defaultWin11ClockWidth;
	if (IsHideClockPolicyEnabled()) cutOffWidthWin11Tray = 0;

	intWin11FocusAssist = GetFocusAssistState();
	intWin11NotificationNumber = GetNotificationNumber();

	if ((intWin11NotificationNumber > 0) || (intWin11FocusAssist > 0)) {
		bExistWin11Notify = TRUE;
		cutOffWidthWin11Tray += defaultWin11NotificationWidth;
	}

	modifiedWidthWin11Tray = origWidthWin11Tray - cutOffWidthWin11Tray;

	return (bPrev != bExistWin11Notify);
}


void LogCursorPos(void) 
{
	POINT tempPoint;

	if (GetCursorPos(&tempPoint)) {
		writeDebugLog_Win10("[for_win11.c][LogCursorPos] Cursor posX =", tempPoint.x);
		writeDebugLog_Win10("[for_win11.c][LogCursorPos] Cursor posY =", tempPoint.y);
	}
	else {
		writeDebugLog_Win10("[for_win11.c] Failed to get cursor position.", 999);
	}
}

//Win11でメインクロックの配置と周辺調整

static BOOL w11_is_vert(void)
{
	RECT rect;

	if (!IsWindow(hwndTaskBarMain) || !GetWindowRect(hwndTaskBarMain, &rect)) return FALSE;
	return (rect.bottom - rect.top) > (rect.right - rect.left);
}


static void w11_place_vert(void)
{
	RECT taskbarRect;
	RECT trayRect;
	SIZE frame;ext_get_frame(hwndClockMain,widthMainClockFrame,heightMainClockFrame,&frame);
	int clockHeight = frame.cy;
	int clockY;
	int trayY;

	if (clockHeight < 1 || widthTaskbar < 1 || heightTaskbar < 1) return;
	if (!GetWindowRect(hwndTaskBarMain, &taskbarRect)) return;
	if (clockHeight > heightTaskbar) clockHeight = heightTaskbar;
	clockY = heightTaskbar - clockHeight;
	posXMainClock = 0;

	if (IsWindow(hwndTrayMain)
		&& GetWindowRect(hwndTaskBarMain, &taskbarRect)
		&& GetWindowRect(hwndTrayMain, &trayRect)) {
		trayY = trayRect.top - taskbarRect.top;
		{
			INT_PTR anchor = (INT_PTR)GetPropW(hwndClockMain, WUI_TASKBAR_ANCHOR_PROPERTY);
			// A notification reservation publishes its content anchor in taskbar pixels.
			if (anchor > 0 && anchor - 1 <= heightTaskbar) trayY = (int)(anchor - 1);
		}
		if (trayY >= clockHeight) clockY = trayY - clockHeight;
	}

	SetWindowPos(hwndClockMain, HWND_TOP, 0, clockY, widthTaskbar, clockHeight,
		SWP_NOACTIVATE | SWP_NOSENDCHANGING | SWP_SHOWWINDOW);
	if (IsWindow(hwndWin11Notify)) ShowWindow(hwndWin11Notify, SW_HIDE);
	w11_sync_desktop();
	if (b_DebugLog) writeDebugLog_Win10("[for_win11.c] Applied vertical taskbar clock layout.", clockY);
}



// Native clock mode keeps the shell tray layout. The clock window covers the shell
// clock button without drawing (empty region); the WinUI surface forwards input to it.
static void w11_place_native(void)
{
	RECT rect;
	HRGN empty;

	if (!wui_get_native_rect(hwndClockMain, &rect)) SetRect(&rect, 0, 0, 1, 1);
	SetWindowPos(hwndClockMain, HWND_TOP, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
		SWP_NOACTIVATE | SWP_NOSENDCHANGING | SWP_SHOWWINDOW);
	empty = CreateRectRgn(0, 0, 0, 0);
	if (empty && !SetWindowRgn(hwndClockMain, empty, TRUE)) DeleteObject(empty);
	if (IsWindow(hwndWin11Notify)) ShowWindow(hwndWin11Notify, SW_HIDE);
}

void SetMainClockOnTasktray_Win11(void)
{
	BOOL bCanUseWin11Layout;
	char strLog[256];

	//この関数はWin11Type < 2 (ビルド22579未満)ではSubClassTrayProc_Win11のWM_NOTIFYからしか呼ばれない(状態を維持すること！)。
	//その場合CLOCKM_MOVEWIN11CONTENTBRIDGEはこの関数から投げる。
	//一方、Win11Type == 2では、メインクロックウィンドウへ投げたCLOCKM_MOVEWIN11CONTENTBRIDGEメッセージ経由でこちらに来る。呼ばれる順番が逆なのでくれぐれも注意する。
	//Win11Type == 2でCLOCKM_MOVEWIN11CONTENTBRIDGEメッセージを投げると無限ループする！

	//Win11におけるタスクトレイ内再配置の方法
	//Win11ではTClockWin11というクラスをタスクバー直下に作って、左からワークアイコン群、トレイエリア(左に移動)、TClockの順に並べる状態を維持する。

	if (b_DebugLog) writeDebugLog_Win10("[for_win11.c] SetMainClockOnTasktray_Win11 called. ", 999);
	if (!IsWindow(hwndClockMain)) return;

	//タスクバー幅を取得(Win11はめったに変わらないが、念のため。初回は必要)
	GetTaskbarSize();

	//25H2ではContentBridge系ハンドルが遅延生成/名称差分になることがあるため、毎回再探索する。
	RefreshWin11TaskbarHandles();

	//Win11タスクトレイ切り落とし幅を決定
	//確保すべき時計のサイズを取得
	CalcMainClockSize();
	SIZE frame;ext_get_frame(hwndClockMain,widthMainClockFrame,heightMainClockFrame,&frame);
	if (bWin11NativeClockMod) {
		w11_place_native();
		CreateClockDC();
		return;
	}
	if (w11_is_vert()) {
		w11_place_vert();
		CreateClockDC();
		if (bEnableSubClks) SetTimer(hwndClockMain, IDTIMERDLL_DELEYED_RESPONSE, 500, NULL);
		return;
	}
	SetModifiedWidthWin11Tray();

	bCanUseWin11Layout = (IsWindow(hwndTrayMain)
		&& IsWindow(hwndWin11ReBarWin)
		&& IsWindow(hwndWin11ContentBridge));
	if (!bCanUseWin11Layout) {
		s_missingWin11HandlesCount++;
		if (s_missingWin11HandlesCount < 3) {
			if (b_DebugLog) writeDebugLog_Win10("[for_win11.c] Missing Win11 handles (grace).", s_missingWin11HandlesCount);
			SetTimer(hwndClockMain, IDTIMERDLL_DELEYED_RESPONSE, 500, NULL);
			return;
		}
		if (!bWin11LayoutDegraded) {
			bWin11LayoutDegraded = TRUE;
			WriteNormalLog_DLL("[Warning] Entered Win11 degraded fallback layout mode.");
			wsprintf(strLog, "[for_win11.c] Missing handles tray=%d rebar=%d outerCB=%d innerCB=%d",
				IsWindow(hwndTrayMain), IsWindow(hwndWin11ReBarWin), IsWindow(hwndWin11ContentBridge), IsWindow(hwndWin11InnerTrayContentBridge));
			WriteDebugDLL_New(strLog);
			WriteNormalLog_DLL(strLog);
		}
		posXMainClock = widthTaskbar - frame.cx - widthWin11Notify;
		if (posXMainClock < 0) posXMainClock = 0;

		SetWindowPos(hwndClockMain, HWND_TOP, posXMainClock, 0, frame.cx, frame.cy,
			SWP_NOACTIVATE | SWP_NOSENDCHANGING | SWP_SHOWWINDOW);

		if (IsWindow(hwndWin11Notify)) {
			SetWindowPos(hwndWin11Notify, HWND_TOP, posXMainClock + frame.cx, 0, widthWin11Notify, heightMainClockFrame,
				SWP_NOACTIVATE | SWP_NOSENDCHANGING | SWP_SHOWWINDOW);
		}

		CreateClockDC();
		//degraded時はWin11ハンドル再取得と再配置を継続するため遅延応答を常に起動する。
		SetTimer(hwndClockMain, IDTIMERDLL_DELEYED_RESPONSE, 500, NULL);
		if (b_DebugLog) {
			wsprintf(strLog, "[for_win11.c] Fallback layout applied. posXMainClock=%d", posXMainClock);
			WriteDebugDLL_New(strLog);
		}
		return;
	}

	s_missingWin11HandlesCount = 0;
	if (bWin11LayoutDegraded) {
		bWin11LayoutDegraded = FALSE;
		WriteNormalLog_DLL("[Info] Win11 layout handles recovered. Leaving degraded mode.");
	}

	{
		int tempX = widthTaskbar - frame.cx - modifiedWidthWin11Tray - widthWin11Notify;

		//トレイを、TClockのウィンドウ分左に移動して、右側の時計領域が見えなくなるようにリサイズする。
		SetWindowPos(hwndTrayMain, NULL, tempX, 0, modifiedWidthWin11Tray, heightMainClockFrame,
			SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSENDCHANGING);

		if (adjustWin11TrayYpos != 0 && IsWindow(hwndWin11InnerTrayContentBridge)) ShowWindow(hwndWin11InnerTrayContentBridge, SW_HIDE);

		//アプリアイコン列を、トレイの左端までにリサイズする
		SetWindowPos(hwndWin11ReBarWin, NULL, 0, 0, tempX, heightMainClockFrame,
			SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSENDCHANGING);

		//TClockの左端のX座標を求める。
		posXMainClock = widthTaskbar - frame.cx - widthWin11Notify;
		if (posXMainClock < 0) posXMainClock = 0;

		//TClockのウィンドウを所定の場所に移動する。
		SetWindowPos(hwndClockMain, HWND_TOP, posXMainClock, 0, frame.cx, frame.cy,
			SWP_NOACTIVATE | SWP_NOSENDCHANGING | SWP_SHOWWINDOW);

		//自作通知ウィンドウの場所を再設定する。
		if (IsWindow(hwndWin11Notify)) {
			SetWindowPos(hwndWin11Notify, HWND_TOP, posXMainClock + frame.cx, 0, widthWin11Notify, heightMainClockFrame,
				SWP_NOACTIVATE | SWP_NOSENDCHANGING | SWP_SHOWWINDOW);
			ShowWindow(hwndWin11Notify, SW_SHOW);
		}

		//ContentBridgeの移動は少し遅れて行う必要があるので、こちらでまとめて実行する。
		PostMessage(hwndClockMain, CLOCKM_MOVEWIN11CONTENTBRIDGE, 0, 0);
	}

	//サイズ更新したら、hdcClockを作り直すようにする。
	CreateClockDC();

	if (bEnableSubClks){
		SetTimer(hwndClockMain, IDTIMERDLL_DELEYED_RESPONSE, 500, NULL);
	}
}


void GetWin11TaskbarType(void)
{
	HKEY hkey;
	DWORD reg_data;
	DWORD regtype, size;
	size = sizeof(DWORD);
	typeWin11Taskbar = 1;

	if (RegOpenKeyEx(HKEY_CURRENT_USER, "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", 0, KEY_QUERY_VALUE, &hkey) == ERROR_SUCCESS) {
		if (RegQueryValueEx(hkey, "TaskbarSi", NULL, &regtype, (LPBYTE)&reg_data, &size) == ERROR_SUCCESS)
		{
			typeWin11Taskbar = (int)reg_data;
			if (b_DebugLog)writeDebugLog_Win10("[for_win11.c][GetWin11TaskbarType] Registry access succeeded, typeWin11Taskbar =", typeWin11Taskbar);
		}
		else
		{
			if (b_DebugLog)writeDebugLog_Win10("[for_win11.c][GetWin11TaskbarType] DWORD\"TaskbarSi\" does not exist.", 999);
		}
		RegCloseKey(hkey);
	}
	else
	{
		if (b_DebugLog)writeDebugLog_Win10("[for_win11.c][GetWin11TaskbarType] Registry access failed...", 999);
	}
}


void MoveWin11ContentBridge(int operation)	//Win11 Type2 (build 22579およびそれ以降)ではhwndWin11ContentBridgeの上にアイコンが載るようになっていて、この処理では元アイコン群が切れて見えなくなる。
{
	if (b_DebugLog)writeDebugLog_Win10("[for_win11.c] MoveWin11ContentBridge called. operation =", operation);

	if (w11_is_vert()) {
		if (b_DebugLog) WriteDebugDLL_New("[for_win11.c] MoveWin11ContentBridge skipped for vertical taskbar.");
		return;
	}
	if (bWin11NativeClockMod) return;
	if (bWin11LayoutDegraded) {
		if (b_DebugLog) WriteDebugDLL_New("[for_win11.c] MoveWin11ContentBridge skipped in degraded mode.");
		return;
	}
	if (!IsWindow(hwndWin11ContentBridge)) {
		bWin11LayoutDegraded = TRUE;
		WriteNormalLog_DLL("[Warning] MoveWin11ContentBridge canceled because required handles are missing.");
		return;
	}

	SetWindowPos(hwndWin11ContentBridge, NULL, 0, 0, posXMainClock, heightMainClockFrame,
		SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSENDCHANGING);

	// Restore horizontal geometry even when no vertical offset is configured.
	if (IsWindow(hwndWin11InnerTrayContentBridge))
	{
		//改めて移動して、表示する。
		SetWindowPos(hwndWin11InnerTrayContentBridge, NULL, 0, -adjustWin11TrayYpos, modifiedWidthWin11Tray, heightMainClockFrame + adjustWin11TrayYpos,
			SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSENDCHANGING);
	}

	if (IsWindow(hwndWin11InnerTrayContentBridge)) ShowWindow(hwndWin11InnerTrayContentBridge, SW_SHOW);
}
