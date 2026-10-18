#include <windows.h>
#include <cstdio>
#include "isolated-registry.h"
static int failWrite=0,writes=0;
static LONG WINAPI WriteBoundary(HKEY key,LPCWSTR name,DWORD reserved,DWORD type,const BYTE* bytes,DWORD size){
    ++writes;if(writes==failWrite)return ERROR_ACCESS_DENIED;
    return RegSetValueExW(key,name,reserved,type,bytes,size);
}
#define RegSetValueExW WriteBoundary
#include "../src/screenshot_settings.cpp"
#undef RegSetValueExW
int main(){
    IsolatedRegistry registry;
    screenshot_app::ScreenshotSettings before;
    if(!screenshot_app::SaveScreenshotSettings(before))return 2;
    auto next=before;next.copyToClipboard=false;next.openEditor=false;
    writes=0;failWrite=2;
    if(screenshot_app::SaveScreenshotSettings(next))return 3;
    screenshot_app::ScreenshotSettings actual;
    if(!screenshot_app::LoadScreenshotSettings(&actual)||actual.copyToClipboard!=before.copyToClipboard||actual.openEditor!=before.openEditor){
        std::puts("FAIL: partial settings write is rolled back to the prior readable settings");return 1;
    }
    std::puts("PASS: partial settings write is rolled back to the prior readable settings");return 0;
}
