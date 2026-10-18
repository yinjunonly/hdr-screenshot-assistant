#pragma once

#include <windows.h>

namespace screenshot_app {

struct ScreenshotSettings {
    // Runtime OS state / UI draft only. Never stored as startup registration truth.
    bool startupEnabled = false;
    bool copyToClipboard = true;
    bool openEditor = true;
    int language = 0;
    UINT screenshotHotkeyMod = MOD_CONTROL | MOD_ALT;
    UINT screenshotHotkeyVk = 'S';
    UINT fullscreenHotkeyMod = MOD_CONTROL | MOD_ALT | MOD_SHIFT;
    UINT fullscreenHotkeyVk = 'S';
};

bool LoadScreenshotSettings(ScreenshotSettings* settings);
bool SaveScreenshotSettings(const ScreenshotSettings& settings);
bool ScreenshotSettingsRollbackFailed();

}  // namespace screenshot_app
