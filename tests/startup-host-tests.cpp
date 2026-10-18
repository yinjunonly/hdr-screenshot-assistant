#include <windows.h>
#include <shellapi.h>
#include <string>
#include <cstdio>
#include <vector>
#include "startup_registration.h"
#include "ui_theme.h"
static bool second=false,registerOk=true,saveOk=true,changeOk=true,rollbackOk=true;
static bool actualStartup=false;
static int shown=0,warnings=0,notices=0,posts=0,themeCalls=0;
static std::wstring commandLine;
static UINT startupMenuFlags=0;
static HMENU SafeMenu(){return reinterpret_cast<HMENU>(1);}
static BOOL SafeAppend(HMENU,UINT flags,UINT_PTR id,LPCWSTR){if(id==1006)startupMenuFlags=flags;return TRUE;}
static BOOL SafeDestroyMenu(HMENU){return TRUE;}
static BOOL SafeTrack(HMENU,UINT,int,int,int,HWND,const RECT*){return TRUE;}
static BOOL SafeForeground(HWND){return TRUE;}
static BOOL SafeCursor(POINT* p){*p={};return TRUE;}
static HANDLE SafeMutex(LPSECURITY_ATTRIBUTES,BOOL,LPCWSTR){SetLastError(second?ERROR_ALREADY_EXISTS:0);return reinterpret_cast<HANDLE>(1);}
static BOOL SafeClose(HANDLE){return TRUE;}
static HWND SafeFind(LPCWSTR,LPCWSTR){return reinterpret_cast<HWND>(1);}
static BOOL SafePost(HWND,UINT,WPARAM,LPARAM){++posts;return TRUE;}
static ATOM SafeClass(const WNDCLASSW*){return 1;}
static HWND SafeCreate(DWORD,LPCWSTR,LPCWSTR,DWORD,int,int,int,int,HWND,HMENU,HINSTANCE,LPVOID){return reinterpret_cast<HWND>(1);}
static BOOL SafeMessageLoop(LPMSG,HWND,UINT,UINT){return FALSE;}
static UINT_PTR SafeTimer(HWND,UINT_PTR,UINT,TIMERPROC){return 1;}
static int SafeWarning(HWND,LPCWSTR,LPCWSTR,UINT){++warnings;return IDOK;}
static LPWSTR SafeCommandLine(){return const_cast<LPWSTR>(commandLine.c_str());}
#define CreateMutexW SafeMutex
#define CloseHandle SafeClose
#define FindWindowW SafeFind
#define PostMessageW SafePost
#define RegisterClassW SafeClass
#define CreateWindowExW SafeCreate
#define GetMessageW SafeMessageLoop
#define SetTimer SafeTimer
#define MessageBoxW SafeWarning
#define GetCommandLineW SafeCommandLine
#define WinMain FixtureMain
#define CreatePopupMenu SafeMenu
#define AppendMenuW SafeAppend
#define DestroyMenu SafeDestroyMenu
#define TrackPopupMenu SafeTrack
#define SetForegroundWindow SafeForeground
#define GetCursorPos SafeCursor
#include "../src/screenshot_app.cpp"
#undef WinMain
#undef CloseHandle
#undef PostMessageW
#undef MessageBoxW
namespace startup_registration {
State Query(){return {actualStartup?Status::Enabled:Status::Disabled,0};}
State SetEnabled(bool value){if(!changeOk || (!value&&!rollbackOk))return {Status::Error,ERROR_ACCESS_DENIED};actualStartup=value;return Query();}
bool IsBackgroundInvocation(const wchar_t* line){int n=0;auto argv=CommandLineToArgvW(line,&n);bool bg=false;for(int i=1;i<n;++i)bg|=wcscmp(argv[i],L"--background")==0;LocalFree(argv);return bg;}
}
namespace screenshot_app {
bool LoadScreenshotSettings(ScreenshotSettings* s){*s={};return true;}
bool SaveScreenshotSettings(const ScreenshotSettings&){return saveOk;}
bool ScreenshotSettingsRollbackFailed(){return false;}
void ShowSettingsWindow(HWND,const ScreenshotSettings&,const WindowActions&){++shown;}
void HideSettingsWindow(){} void CloseSettingsWindow(){} HWND GetSettingsWindow(){return nullptr;}
void RefreshSettingsStartupState(bool){}
bool HandleSettingsMessage(MSG*){return false;} int ResolveUiLanguage(int x){return x?x:1;}
}
namespace app_hotkeys { bool Register(HWND,int,Binding,int,Binding){return registerOk;} void Unregister(HWND,int,int){} }
namespace ui_dpi { bool EnablePerMonitorV2(){return true;} }
namespace ui_theme { Theme BuildTheme(){return {}; } void ApplySystemMenuTheme(bool,bool){++themeCalls;} }
namespace tray_icon {
TrayIcon::TrayIcon():data_{},trayIcon_(nullptr),notificationIcon_(nullptr),added_(false){} TrayIcon::~TrayIcon(){}
void TrayIcon::Add(HINSTANCE,HWND,UINT,int,const std::wstring&){} void TrayIcon::Remove(){}
void TrayIcon::ShowNotification(const std::wstring&,const std::wstring&){++notices;}
}
static int failures=0;
static void Check(bool ok,const char* message){std::printf("%s: %s\n",ok?"PASS":"FAIL",message);if(!ok)++failures;}
int main(){
    commandLine=L"fixture.exe --background"; FixtureMain(nullptr,nullptr,nullptr,0);
    Check(shown==0,"first background invocation does not create/show settings");
    second=true;FixtureMain(nullptr,nullptr,nullptr,0);
    Check(posts==0,"second background invocation never surfaces existing settings");
    commandLine=L"fixture.exe --unknown";FixtureMain(nullptr,nullptr,nullptr,0);
    Check(posts==1,"normal second invocation requests settings");
    second=false;FixtureMain(nullptr,nullptr,nullptr,0);
    Check(shown==1,"normal first invocation shows settings");
    registerOk=false;commandLine=L"fixture.exe --background";FixtureMain(nullptr,nullptr,nullptr,0);
    Check(warnings==0&&notices==1,"background shortcut failure is a non-blocking tray notice");
    registerOk=true;g_settings={};auto next=g_settings;next.startupEnabled=true;
    std::wstring error;saveOk=false;
    Check(!ApplySettings(next,&error)&&!actualStartup&&!g_settings.startupEnabled&&!error.empty(),"failed settings save rolls back startup and retains committed state");
    saveOk=true;changeOk=false;error.clear();
    Check(!ApplySettings(next,&error)&&!actualStartup&&!g_settings.startupEnabled&&!error.empty(),"startup denial cannot silently commit proposed settings");
    changeOk=true;error.clear();
    Check(ApplySettings(next,&error)&&actualStartup&&g_settings.startupEnabled,"successful Apply commits actual startup state");
    g_settings={};actualStartup=false;saveOk=false;rollbackOk=false;error.clear();
    Check(!ApplySettings(next,&error)&&actualStartup&&g_settings.startupEnabled&&error==T(TxtStartupRollbackError),"failed startup rollback reports actual state without committing the proposed draft");
    actualStartup=false;saveOk=true;rollbackOk=true;
    WindowProc(nullptr,WM_SETTINGCHANGE,0,0);WindowProc(nullptr,WM_THEMECHANGED,0,0);
    Check(themeCalls==2,"theme notifications refresh menu policy without creating settings");
    actualStartup=true;ShowMenu(nullptr);
    Check((startupMenuFlags&MF_CHECKED)!=0&&themeCalls==3,"tray startup entry reflects actual enabled state and obtains fresh theme for every menu");
    actualStartup=false;ShowMenu(nullptr);
    Check(!(startupMenuFlags&MF_CHECKED)&&themeCalls==4,"tray startup entry reflects actual disabled state without enabling it");
    WindowProc(nullptr,WM_COMMAND,kStartupCommand,0);
    Check(actualStartup&&g_settings.startupEnabled,"tray command changes startup immediately rather than persisting a requested bit");
    return failures?1:0;
}
