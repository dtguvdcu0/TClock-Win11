/*-------------------------------------------
  tclock.h
      KAZUBON  1997-1999
---------------------------------------------*/


//#define _WIN32_IE 0x0500
//#define WINVER    0x0500

#ifndef _WIN32_IE
#define _WIN32_IE 0x0500
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#ifndef WINVER
#define WINVER    0x0600
#endif

#define _CRT_SECURE_NO_DEPRECATE

#define LANGUAGE_OFFSET_JAPANESE 0	//Added by TTTT
#define LANGUAGE_OFFSET_ENGLISH 1000	//Added by TTTT

#pragma warning(push, 0)
# include <windows.h>
# include <windowsx.h>
# include <tchar.h>
# include <mmsystem.h>
# include <shlobj.h>
# include <shlwapi.h>	//Added by TTTT for  PathFileExists
#pragma warning(pop)


#pragma warning(push)
#pragma warning(disable:4005)
#include "resource.h"
#include "../language/resource.h"
#pragma warning(pop)

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "version.lib")
#pragma comment(lib, "wsock32.lib")
//#pragma comment(lib, "imm32.lib")	//Added by TTTT use standard ImmDisableIME() in exemain.c, not same function defined in exemain.c
//#pragma comment(lib, "shell32.lib") //Added by TTTT for shellexecute

#ifdef _WIN64
//# if defined(_DEBUG)
//#  pragma comment(lib, "../../x64/debug/tcdll.lib")
//# else
#  pragma comment(lib, "../../x64/release/tcdll-win11.lib")
//# endif // _DEBUG
#else
//# if defined(_DEBUG)
//#  pragma comment(lib, "../../debug/tcdll.lib")
//# else
#  pragma comment(lib, "../../release/tcdll.lib")
//# endif // _DEBUG
#endif  // _WIN64


// replacement of standard library's functions
#define malloc(s) HeapAlloc(GetProcessHeap(), 0, s)
#define free(p)   HeapFree(GetProcessHeap(), 0, p);





#if defined(_MSC_VER)
# pragma function(memcpy)
# pragma function(memset)
#endif

# undef memcpy
# define memcpy(d,s,l) r_memcpy(d,s,l)
# undef memset
# define memset(d,c,l) r_memset(d,c,l)
# undef strlen
# define strlen(s) lstrlen(s)
# undef strcpy
# define strcpy(d, s) lstrcpy(d, s)
# undef strcat
# define strcat(d, s) lstrcat(d, s)
void r_memcpy(void *d, const void *s, size_t l);
void r_memset(void *d, int c, size_t l);



#undef atoi
#define atoi(p) r_atoi(p)
#undef _strnicmp
#define _strnicmp(d,s,n) r_strnicmp(d,s,n)
#undef _stricmp
#define _stricmp(d,s) r_stricmp(d,s)
#undef strcmp
#define strcmp(d,s) r_strcmp(d,s)
int r_atoi(const char *p);
int r_strnicmp(const char* d, const char* s, size_t n);
int r_stricmp(const char* d, const char* s);
int r_strcmp(const char* d, const char* s);

// IDs for timer
#define IDTIMER_START       2
#define IDTIMER_MAIN        3
#define IDTIMER_MOUSE       4


#define IDTIMER_ZOMBIECHECK	5

#define IDTIMER_UPDATE_TEMP	6

// messages to send the clock
#define CLOCKM_REFRESHCLOCK   (WM_USER+1)
#define CLOCKM_REFRESHTASKBAR (WM_USER+2)


#define CLOCKM_VISTACALENDAR  (WM_USER+102)

#define CLOCKM_SHOWAVAILABLENETWORKS  (WM_USER+103)


#define CLOCKM_TOGGLE_AUTOPAUSE_CLOUDAPP	(WM_USER+201)	//Added by TTTT
#define CLOCKM_TOGGLE_DATAPLANFUNC	(WM_USER+202)	//Added by TTTT
#define CLOCKM_TOGGLE_BARMETER_VOLUME	(WM_USER+203)	//Added by TTTT
#define CLOCKM_TOGGLE_BARMETER_CPU		(WM_USER+204)	//Added by TTTT
#define CLOCKM_TOGGLE_BARMETER_BATTERY	(WM_USER+205)	//Added by TTTT
#define CLOCKM_DISPLAYSTATUS_CHECK	(WM_USER+206)	//Added by TTTT
#define CLOCKM_BGCOLOR_UPDATE	(WM_USER+207)	//Added by TTTT
#define CLOCKM_ZOMBIECHECK_CALL	(WM_USER+208)	//Added by TTTT



#define CLOCKM_SHOWPROFILELIST	(WM_USER+210)	//Added by TTTT
#define CLOCKM_DLLALIVE  (WM_USER+211)	//Added by TTTT
#define CLOCKM_SNAPSHOT_AUTOBACK_SAVE (WM_USER+212)
#define CLOCKM_QUERY_HEALTH (WM_USER+213)
#include "../common/clock_relayout.h"

#define CLKH_WIN11_MAIN          0x0001
#define CLKH_LAYOUT_DEGRADED     0x0002
#define CLKH_CLOCK_HWND_VALID    0x0004
#define CLKH_TASKBAR_HWND_VALID  0x0008
#define CLKH_TRAY_HWND_VALID     0x0010
#define CLKH_OUTER_CB_VALID      0x0020
#define CLKH_FRAME_VALID         0x0040
#define CLKH_VISIBLE_PROBE_READY 0x0080

#define CLOCKM_SLEEP_IN  (WM_USER+220)	//Added by TTTT
#define CLOCKM_SLEEP_AWAKE  (WM_USER+221)	//Added by TTTT

#define CLOCKM_REQUEST_TEMPCOUNTERINFO	(WM_USER + 230)

#define CLOCKM_TRAYICONMSG	(WM_USER + 240)
#define ID_TRAYICON		100

// for mouse.c and pagemouce.c
#define MOUSEFUNC_CONTROLDATE 215
#define MOUSEFUNC_TIMESYNC 216
#define MOUSEFUNC_TCYCLE_OPEN 217
#define IDC_TCYC_OPEN 45992
#define MOUSEFUNC_SHOW_DESKTOP 218
#define MOUSEFUNC_RESTART_EXPLORER 219
#define IDC_SHOW_DESKTOP 45985
#define IDC_RESTART_EXPLORER 45986
/* New actions belong in both mouse and builtin lists; plugin eligibility is shared. */
BOOL act_is_installed(int function);
BOOL act_is_available(HWND dialog, int function);
#define MOUSEFUNC_NONE       -1
#define MOUSEFUNC_DATETIME    0
#define MOUSEFUNC_TCLOCKMENU    1

#define MOUSEFUNC_PROPERTY    10
#define MOUSEFUNC_VISTACALENDAR    11
#define MOUSEFUNC_SHOWAVAILABLENETWORKS    12

#define MOUSEFUNC_FILELIST    26
#define MOUSEFUNC_OPENFILE    100
#define MOUSEFUNC_TASKMGR	  200		//Added by TTTT
#define MOUSEFUNC_POWERPNL	  201		//Added by TTTT
#define MOUSEFUNC_DATAUSAGE	  202		//Added by TTTT

#define MOUSEFUNC_NETWORKSTG	  204		//Added by TTTT
#define MOUSEFUNC_NETWORKPNL	  205		//Added by TTTT
#define MOUSEFUNC_CONTROLPNL	206		//Added by TTTT
#define MOUSEFUNC_SETTING		207		//Added by TTTT
#define MOUSEFUNC_CMD			208		//added by TTTT

#define MOUSEFUNC_ALARM_CLOCK			209		//added by TTTT
#define MOUSEFUNC_PULLBACK			210		//Introduced from TClock Light in 2022
#define MOUSEFUNC_TCARD_OPEN		214		//Open TCard on demand when enabled
#define MOUSEFUNC_TCALENDAR_OPEN		211		//Open TCalendar when enabled
#define MOUSEFUNC_TCAPTURE_SETTINGS	212		//Open TCapture settings when enabled
#define MOUSEFUNC_CUSTOMPROGRAM	213		//Layout-first custom program placeholder



#define MAX_AUTORESTART			2


typedef struct{
	BYTE	key;
	DWORD	flag;
} KEYEVENT,*LPKEYEVENT;

typedef struct{
	signed short mousefunc;
	signed short idstring;
} MOUSE_FUNC_INFO;

typedef struct {
	const char* section;
	const char* key;
	const char* defaultValue;
	BYTE flags;
} SEED_ENTRY;

#define SEED_FLAG_STRING 0x01
#define SEED_FLAG_EMIT   0x02
#define SEED_FLAG_DROP   0x04
#define SEED_FLAG_NO_MIN 0x08

// exemain.c
extern HINSTANCE g_hInst;           // instance handle
extern HINSTANCE g_hInstResource;   // instance handle of language module
extern HWND      g_hwndMain;        // main window
extern HWND      g_hwndClock;       // clock window
extern HWND      g_hwndPropDlg;     // property sheet window
//extern HWND      g_hDlgTimer;       // timer dialog

//extern HICON     g_hIconTClock, g_hIconPlay, g_hIconStop, g_hIconDel;
                                    // icons to use frequently
extern HICON     g_hIconTClock;
extern char      g_mydir[];         // path to tclock.exe
extern char      g_langdllname[];   // language dll name
extern BOOL      g_bIniSetting;
extern char      g_inifile[];
void tc_card_seed(void);
void tc_card_launch(void);
MOUSE_FUNC_INFO *GetMouseFuncList(void);
int GetMouseFuncCount(void);
HINSTANCE LoadLanguageDLL(char *fname); // load language dll (compat: writable output buffer)
HINSTANCE GetLangModule(void);      // instance handle of language dll

//void CreateTClockTrayIcon(HWND hWnd, PNOTIFYICONDATA lp_notifyicon);	//20220323 Ver4.12, by MMM
void CreateTClockTrayIcon(BOOL bCreate);	//20220323 Ver4.12, by MMM


// alarm.c -> exemain.c
void GetFileAndOption(const char* command, char* fname, int fnameBytes, char* opt, int optBytes);
BOOL ExecFile(HWND hwnd, const char* command);
BOOL ExecFileW(HWND hwnd, const WCHAR* command);


// pagebarmeter.c
void CreateBarMeterColorDialog(int index);


// propsheet.c
extern BOOL g_bApplyClock;
extern BOOL g_bApplyTaskbar;
extern BOOL g_bApplyLangDLL;
void MyPropertyDialog(void);
BOOL SelectMyFileUTF8(HWND hDlg, const char *filterUtf8, DWORD nFilterIndex,
	const char *deffileUtf8, char *retfileUtf8, int retfileUtf8Bytes);
BOOL IsDialogCanceledHr(HRESULT hr);
HRESULT SelectPathUTF8Modern(HWND hDlg, BOOL pickFolder, const wchar_t* initdir, const wchar_t* wfilter, DWORD nFilterIndex, char* outUtf8, int outUtf8Bytes);

// pageformat.c
void InitFormat(void);
void CreateFormat(char* s, int* checks);

// page_inirecovery.c
void inir_show(HWND hwndOwner);
int seed_count(void);
BOOL seed_get(int index, const char** section, const char** key, const char** defaultValue, BOOL* emitOnCreate, BOOL* dropEligible);
BOOL setting_get(const char* section, const char* key, BOOL* knownCurrentSetting, BOOL* missingKeySafe, BOOL* rematerializesOnNormalApply);
void CreateDefaultIniFile_Win10(const wchar_t* fnameW);

// menu.c
void InitializeMenuItems(void);
void MenuCustomMigrateLegacyModeKeys(void);
void MenuCustomRemapAlarms(const int* sourceRows, int count);
#define RM_COMMIT (WM_APP + 0x3B1)
#define MOUSE_COMMIT (WM_APP + 0x3B3)
#define MOUSE_DISPATCH (WM_APP + 0x3B4)
void OnContextMenu(HWND hwnd, HWND hwndClicked, int xPos, int yPos);
void OnTClockCommand(HWND hwnd, WORD wID, WORD wCode);
void MenuOnTimerTick(HWND hwnd);
void MenuCloseTimeSync(void);
void MenuOnMenuRButtonUp(HWND hwnd, WPARAM wParam, LPARAM lParam);

// mouse.c
void InitMouseFunction(HWND hwnd);
void EndMouseFunction(HWND hwnd);
void ResetHotkey(HWND hwnd);
void OnHotkey(HWND hwnd, int id);
void mouse_note_setting(const char* section,const char* key);
void mouse_reset_context(HWND owner);
BOOL mouse_handle_message(HWND owner,UINT message,WPARAM wParam,LPARAM lParam);
void ExecuteMouseFunction(HWND hwnd, LONG fnc, int btn, int clk);
void OnDropFiles(HWND hwnd, HDROP hdrop);
void OnMouseMsg(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
void OnTimerMouse(HWND hwnd);
void OnTimerMouseEvent(HWND hwnd);
void GetMouseFileEntry(int btn, int clk, char* entry, int cch);
void PushKeybd(LPKEYEVENT lpkey);

// utl.c
int atox(const char *p);
void add_title(char *path, const char* titile);
void del_title(char *path);
void get_title(char* dst, const char *path);
int ext_cmp(const char *fname, const char *ext);
void parse(char *dst, const char *src, int n);
void parsechar(char *dst, const char *src, char ch, int n);
void str0cat(char* dst, const char* src);
const wchar_t* MyStringW(UINT id);
char* MyStringUTF8(UINT id);
int MyMessageBoxW(HWND hwnd, const wchar_t* msg, const wchar_t* title, UINT uType, UINT uBeep);
HINSTANCE ShellExecuteUtf8Strict(HWND hwnd, const char* op, const char* file, const char* params, const char* dir, int showCmd);
DWORD GetModuleFileNameUTF8(HMODULE hmod, char* outUtf8, DWORD outBytes);
BOOL PathFileExistsUtf8Strict(const char* path);
BOOL SetWindowTextUTF8Strict(HWND hwnd, const char* text);
int GetWindowTextUTF8(HWND hwnd, char* text, int textBytes);
BOOL SetDlgItemTextUTF8Strict(HWND hDlg, int id, const char* text);
int GetDlgItemTextUTF8(HWND hDlg, int id, char* text, int textBytes);
void EnsureUnicodeEditControlShared(HWND hDlg, int id);
int CBAddStringUTF8Compat(HWND hDlg, int idCombo, const char* utf8);
void NormalizeUtf8ForAcpCombo(const char* src, char* dst, int dstBytes);
int GetClassNameUTF8(HWND hwnd, char* text, int textBytes);
int GetLocaleInfoCompat(int ilang, LCTYPE LCType, char* dst, int n);
int GetLocaleInfoUTF8Compat(int ilang, LCTYPE LCType, char* dst, int n);
DWORDLONG M32x32to64(DWORD a, DWORD b);
void SetForegroundWindow98(HWND hwnd);
//void WriteDebug(const char* s);	 //WriteDebug_New2()に移行 by TTTT
//void WriteDebug_New(const char* s);		//Added by TTTT
void WriteDebug_New2(const char* s);		//Added by TTTT
void WriteNormalLog(const char* s);		//Added by TTTT
void CheckNormalLog(void);		//Added by TTTT
int GetMyRegStr(const char* section, const char* entry, char* val, int cbData,
	const char* defval);
LONG GetMyRegLong(const char* section, const char* entry, LONG defval);
LONG GetMyRegColor(const char* section, const char* entry, LONG defval);
BOOL SetMyRegStr(const char* subkey, const char* entry, const char* val);
BOOL SetMyRegLong(const char* subkey, const char* entry, DWORD val);
BOOL SetMyRegStrDef(const char* subkey, const char* entry, const char* val);
BOOL SetMyRegLongDef(const char* subkey, const char* entry, DWORD val);
BOOL DelMyReg(const char* subkey, const char* entry);
BOOL DelMyRegKey(const char* subkey);
int DelRegAll(void);
HWND FindVistaCalenderWindow(void);	//originally in calendar.c
void AdjustConboBoxDropDown(HWND hComboBox, int nDropDownCount);
BOOL GetScreenRect(HWND hwnd, RECT *prc);
BOOL CALLBACK PullBackOBWindow(HWND hwnd, LPARAM lParam);
int CheckWindowStatus_TClockExe(HWND hwnd);
BOOL IsTClockWindow(HWND hwnd);


// tcdll.dllのAPI
void WINAPI HookStart(HWND hwnd);
void WINAPI HookEnd(void);
int WINAPI CheckWinVersion_Win10(void);
BOOL WINAPI CheckModernStandbyCapability_Win10(void);

// Macros

#define EnableDlgItem(hDlg,id,b) EnableWindow(GetDlgItem((hDlg),(id)),(b))
#define ShowDlgItem(hDlg,id,b) ShowWindow(GetDlgItem((hDlg),(id)),(b)?SW_SHOW:SW_HIDE)
#define AdjustDlgConboBoxDropDown(hDlg,id,b) AdjustConboBoxDropDown(GetDlgItem((hDlg),(id)),(b))

#define SDlgItemMsg(hDlg,id,msg,w,l) SendDlgItemMessage((hDlg),(id),(msg),(WPARAM)(w),(LPARAM)(l))
#define CBAddString(hDlg,id,lParam) ((int)SDlgItemMsg((hDlg),(id),CB_ADDSTRING,0,(lParam)))
#define CBDeleteString(hDlg,id, i) ((int)SDlgItemMsg((hDlg),(id),CB_DELETESTRING,(i),0))
#define CBFindString(hDlg,id,s) ((int)SDlgItemMsg((hDlg),(id),CB_FINDSTRING,0,(s)))
#define CBFindStringExact(hDlg,id,s) ((int)SDlgItemMsg((hDlg),(id),CB_FINDSTRINGEXACT,0,(s)))
#define CBGetCount(hDlg,id) ((int)SDlgItemMsg((hDlg),(id),CB_GETCOUNT,0,0))
#define CBGetCurSel(hDlg,id) ((int)SDlgItemMsg((hDlg),(id),CB_GETCURSEL,0,0))
#define CBGetItemData(hDlg,id,i) ((DWORD_PTR)SDlgItemMsg((hDlg),(id),CB_GETITEMDATA,(i),0))
#define CBGetLBText(hDlg,id,i,s) ((int)SDlgItemMsg((hDlg),(id),CB_GETLBTEXT,(i),(s)))
#define CBInsertString(hDlg,id,i,s) ((int)SDlgItemMsg((hDlg),(id),CB_INSERTSTRING,(i),(s)))
#define CBResetContent(hDlg,id) SDlgItemMsg((hDlg),(id),CB_RESETCONTENT,0,0)
#define CBSetCurSel(hDlg,id,i) ((int)SDlgItemMsg((hDlg),(id),CB_SETCURSEL,(i),0))
#define CBSetItemData(hDlg,id,i,lParam) ((int)SDlgItemMsg((hDlg),(id),CB_SETITEMDATA,(i),(lParam)))

// page.c
typedef struct {
	WORD id;
	char *colname;
	COLORREF defcol;
} COMBOCOLOR;

void ClearComboColor(HWND hDlg, WORD id);
void InitComboColor(HWND hDlg, int numcol, COMBOCOLOR *pCombocolor, int maxcol, BOOL ex_flg);
void OnMeasureItemColorCombo(LPARAM lParam);
void OnDrawItemColorCombo(LPARAM lParam, int maxcol);
void OnChooseColor(HWND hDlg, WORD id, int maxcol);

// filelist.c
void OnMeasureItem(HWND hwnd, WPARAM wParam, LPARAM lParam);
void OnDrawItem(HWND hwnd, WPARAM wParam, LPARAM lParam);
void OnInitMenuPopup(HWND hwnd, WPARAM wParam, LPARAM lParam);
void OnMenuRButtonUp(HWND hwnd, WPARAM wParam, LPARAM lParam);
void showUserMenu(HWND hwnd, HWND hwndClicked, int xPos, int yPos, int btn, int clk);


