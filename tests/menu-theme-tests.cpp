#include <windows.h>
#include <cstdio>
#include "ui_theme.h"
static DWORD build=17763;
static bool versionKnown=true;
static int legacyCalls=0,modernCalls=0,lastMode=-1;
static bool lastLegacy=false;
static LONG WINAPI Version(OSVERSIONINFOW* info){info->dwMajorVersion=10;info->dwBuildNumber=build;return 0;}
static bool WINAPI Legacy(bool dark){++legacyCalls;lastLegacy=dark;return true;}
static int WINAPI Modern(int mode){++modernCalls;lastMode=mode;return 0;}
static void WINAPI Flush(){}
static HMODULE WINAPI Library(LPCWSTR){return reinterpret_cast<HMODULE>(1);}
static BOOL WINAPI Free(HMODULE){return TRUE;}
static HMODULE WINAPI Module(LPCWSTR){return reinterpret_cast<HMODULE>(2);}
static FARPROC WINAPI Proc(HMODULE,LPCSTR name){
    if(reinterpret_cast<UINT_PTR>(name)==135)return build<18362?reinterpret_cast<FARPROC>(Legacy):reinterpret_cast<FARPROC>(Modern);
    if(reinterpret_cast<UINT_PTR>(name)==136)return reinterpret_cast<FARPROC>(Flush);
    return versionKnown?reinterpret_cast<FARPROC>(Version):nullptr;
}
#define LoadLibraryW Library
#define FreeLibrary Free
#define GetModuleHandleW Module
#define GetProcAddress Proc
#include "../src/ui_theme.cpp"
int main(){
    ui_theme::ApplySystemMenuTheme(true,false);
    if(legacyCalls!=1||modernCalls||!lastLegacy)return 1;
    ui_theme::ApplySystemMenuTheme(true,true);
    if(legacyCalls!=2||lastLegacy)return 2;
    build=18362;ui_theme::ApplySystemMenuTheme(true,false);if(modernCalls!=1||lastMode!=2)return 3;
    ui_theme::ApplySystemMenuTheme(false,false);if(lastMode!=3)return 4;
    ui_theme::ApplySystemMenuTheme(true,true);if(lastMode!=0)return 5;
    versionKnown=false;ui_theme::ApplySystemMenuTheme(true,false);if(modernCalls!=3)return 6;
    versionKnown=true;build=17134;ui_theme::ApplySystemMenuTheme(true,false);if(legacyCalls!=2||modernCalls!=3)return 7;
    std::puts("PASS: 17763 bool ABI, 18362+ app-mode ABI, dark/light/HC and conservative unknown/old OS fallback");return 0;
}
