#include "screenshot_settings.h"
#include "product_identity.h"
#include <vector>
namespace screenshot_app {
namespace {
bool rollbackFailed=false;
bool Read(HKEY key, const wchar_t* name, DWORD* value) {
    DWORD raw = 0, type = 0, size = sizeof(raw);
    LONG result = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&raw), &size);
    if (result == ERROR_FILE_NOT_FOUND) return true;
    if (result != ERROR_SUCCESS || type != REG_DWORD || size != sizeof(raw)) return false;
    *value = raw;
    return true;
}
bool Write(HKEY key, const wchar_t* name, DWORD value) {
    return RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value)) == ERROR_SUCCESS;
}
bool ValidBinding(UINT mod, UINT vk) {
    return (mod & ~(MOD_ALT | MOD_CONTROL | MOD_SHIFT | MOD_WIN)) == 0 &&
        ((vk == 0 && mod == 0) || (vk > 0 && vk <= 255 && mod != 0 &&
        vk != VK_SHIFT && vk != VK_CONTROL && vk != VK_MENU && vk != VK_LWIN && vk != VK_RWIN));
}
}
bool LoadScreenshotSettings(ScreenshotSettings* settings) {
    if (!settings) return false;
    *settings = ScreenshotSettings{};
    HKEY key = nullptr;
    LONG result = RegOpenKeyExW(HKEY_CURRENT_USER, kSettingsSubkey, 0, KEY_QUERY_VALUE, &key);
    if (result == ERROR_FILE_NOT_FOUND) return true;
    if (result != ERROR_SUCCESS) return false;
    DWORD copy = 1, editor = 1, lang = 0;
    DWORD sm = settings->screenshotHotkeyMod, sk = settings->screenshotHotkeyVk;
    DWORD fm = settings->fullscreenHotkeyMod, fk = settings->fullscreenHotkeyVk;
    bool ok = true;
    ok = Read(key, L"CopyToClipboard", &copy) && ok;
    ok = Read(key, L"OpenEditor", &editor) && ok;
    ok = Read(key, L"Language", &lang) && ok;
    ok = Read(key, L"ScreenshotHotkeyMod", &sm) && ok;
    ok = Read(key, L"ScreenshotHotkeyVk", &sk) && ok;
    ok = Read(key, L"FullscreenHotkeyMod", &fm) && ok;
    ok = Read(key, L"FullscreenHotkeyVk", &fk) && ok;
    RegCloseKey(key);
    if (copy <= 1) settings->copyToClipboard = copy != 0; else ok = false;
    if (editor <= 1) settings->openEditor = editor != 0; else ok = false;
    if (lang <= 7) settings->language = static_cast<int>(lang); else ok = false;
    if (ValidBinding(sm, sk)) { settings->screenshotHotkeyMod = sm; settings->screenshotHotkeyVk = sk; } else ok = false;
    if (ValidBinding(fm, fk)) { settings->fullscreenHotkeyMod = fm; settings->fullscreenHotkeyVk = fk; } else ok = false;
    return ok;
}
bool SaveScreenshotSettings(const ScreenshotSettings& settings) {
    rollbackFailed=false;
    if (settings.language < 0 || settings.language > 7 || !ValidBinding(settings.screenshotHotkeyMod, settings.screenshotHotkeyVk) ||
        !ValidBinding(settings.fullscreenHotkeyMod, settings.fullscreenHotkeyVk)) return false;
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kSettingsSubkey, 0, nullptr, 0, KEY_QUERY_VALUE|KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) return false;
    struct Original { const wchar_t* name; DWORD type=0; std::vector<BYTE> bytes; bool exists=false; };
    std::vector<Original> originals;
    for(auto name:{L"CopyToClipboard",L"OpenEditor",L"Language",L"ScreenshotHotkeyMod",L"ScreenshotHotkeyVk",L"FullscreenHotkeyMod",L"FullscreenHotkeyVk"}) {
        Original value{name,0,{},false};DWORD size=0;
        LONG read=RegQueryValueExW(key,name,nullptr,&value.type,nullptr,&size);
        if(read==ERROR_SUCCESS) {
            value.exists=true;value.bytes.resize(size);
            read=RegQueryValueExW(key,name,nullptr,&value.type,value.bytes.data(),&size);
        }
        if(read!=ERROR_SUCCESS && read!=ERROR_FILE_NOT_FOUND) {RegCloseKey(key);return false;}
        originals.push_back(value);
    }
    bool ok = Write(key, L"CopyToClipboard", settings.copyToClipboard) && Write(key, L"OpenEditor", settings.openEditor) &&
        Write(key, L"Language", settings.language) && Write(key, L"ScreenshotHotkeyMod", settings.screenshotHotkeyMod) &&
        Write(key, L"ScreenshotHotkeyVk", settings.screenshotHotkeyVk) && Write(key, L"FullscreenHotkeyMod", settings.fullscreenHotkeyMod) &&
        Write(key, L"FullscreenHotkeyVk", settings.fullscreenHotkeyVk);
    if(!ok) for(const auto& value:originals) {
        LONG restored=value.exists?RegSetValueExW(key,value.name,0,value.type,value.bytes.data(),static_cast<DWORD>(value.bytes.size())):
            RegDeleteValueW(key,value.name);
        if(restored!=ERROR_SUCCESS && !(restored==ERROR_FILE_NOT_FOUND&&!value.exists))rollbackFailed=true;
    }
    RegCloseKey(key);
    return ok;
}
bool ScreenshotSettingsRollbackFailed(){return rollbackFailed;}
}
