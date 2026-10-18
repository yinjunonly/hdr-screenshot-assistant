#pragma once
#include "screenshot_settings.h"
#include <windows.h>
#include <string>

namespace screenshot_app {
struct WindowActions {
    bool (*apply)(const ScreenshotSettings&, std::wstring* error) = nullptr;
    void (*captureRegion)() = nullptr;
    void (*captureFullscreen)() = nullptr;
    void (*recordingChanged)(bool) = nullptr;
};
void ShowSettingsWindow(HWND owner, const ScreenshotSettings&, const WindowActions&);
void HideSettingsWindow();
void CloseSettingsWindow();
HWND GetSettingsWindow();
bool HandleSettingsMessage(MSG* message);
void RefreshSettingsStartupState(bool enabled);
int ResolveUiLanguage(int language);
}
