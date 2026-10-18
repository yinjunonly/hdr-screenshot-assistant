#pragma once
#include <windows.h>
#include <string>
#include <cstdlib>
// HKCU is redirected before production settings/startup code can run. Only this
// process's disposable fixture key is ever created or removed in the real hive.
class IsolatedRegistry {
    HKEY root=nullptr;
    std::wstring path;
public:
    IsolatedRegistry() {
        path=L"Software\\InjunaId\\HdrScreenshotAssistant-Test-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
        if(RegCreateKeyExW(HKEY_CURRENT_USER,path.c_str(),0,nullptr,0,KEY_ALL_ACCESS,nullptr,&root,nullptr)!=ERROR_SUCCESS ||
           RegOverridePredefKey(HKEY_CURRENT_USER,root)!=ERROR_SUCCESS) std::abort();
    }
    ~IsolatedRegistry() {
        RegOverridePredefKey(HKEY_CURRENT_USER,nullptr);
        if(root) RegCloseKey(root);
        RegDeleteTreeW(HKEY_CURRENT_USER,path.c_str());
    }
};
