#include "screenshot_window.h"
#include "ui_dpi.h"
#include <windows.h>
#include <cstdio>
#include <cstring>

namespace {
int failures = 0;

void Check(bool value, const char* description) {
    std::printf("%s: %s\n", value ? "PASS" : "FAIL", description);
    if (!value) ++failures;
}

void Pump() {
    MSG message = {};
    for (int pass = 0; pass < 40; ++pass) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        Sleep(5);
    }
}

RECT Bounds(HWND window) {
    RECT result = {};
    GetWindowRect(window, &result);
    return result;
}

bool IntersectsWorkArea(HWND window) {
    RECT bounds = Bounds(window);
    HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info = {};
    info.cbSize = sizeof(info);
    if (!monitor || !GetMonitorInfoW(monitor, &info)) return true;
    RECT intersection = {};
    return IntersectRect(&intersection, &bounds, &info.rcWork) != FALSE;
}

bool VisibleWorkAreaCaption(HWND window) {
    RECT bounds = Bounds(window);
    const int width = bounds.right - bounds.left;
    const int height = bounds.bottom - bounds.top;
    POINT center = {bounds.left + width / 2, bounds.top + height / 2};
    return IsIconic(window) && IsWindowVisible(window) && width < 400 && height < 100 &&
        IntersectsWorkArea(window) && WindowFromPoint(center) == window;
}
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    ui_dpi::EnablePerMonitorV2();

    WNDCLASSW ownerClass = {};
    ownerClass.hInstance = GetModuleHandleW(nullptr);
    ownerClass.lpfnWndProc = DefWindowProcW;
    ownerClass.lpszClassName = L"HsaMinimizeWindowRegression.Owner";
    RegisterClassW(&ownerClass);
    HWND owner = CreateWindowExW(0, ownerClass.lpszClassName, L"hidden tray owner",
        0, 0, 0, 0, 0, nullptr, nullptr, ownerClass.hInstance, nullptr);
    Check(owner != nullptr, "owned settings fixture creates a hidden tray owner");
    if (!owner) return 1;

    screenshot_app::ScreenshotSettings settings = {};
    screenshot_app::WindowActions actions = {};
    screenshot_app::ShowSettingsWindow(owner, settings, actions);
    HWND window = screenshot_app::GetSettingsWindow();
    Check(window != nullptr, "settings window is created through the public ShowSettingsWindow seam");
    if (window) {
        Pump();
        RECT normal = Bounds(window);
        Check(GetWindow(window, GW_OWNER) == owner && !IsWindowVisible(owner),
            "settings window retains the hidden tray owner relationship");
        Check(IsWindowVisible(window) && !IsIconic(window) && normal.right > normal.left &&
            normal.bottom > normal.top, "settings window starts visible with normal bounds");

        SendMessageW(window, WM_SYSCOMMAND, SC_MINIMIZE, 0);
        Pump();
        Check(IsIconic(window) && IsWindowVisible(window),
            "SC_MINIMIZE makes the settings window iconic while retaining taskbar-visible state");
        Check(!VisibleWorkAreaCaption(window),
            "minimizing an owned settings window does not leave a visible work-area caption");

        ShowWindow(window, SW_RESTORE);
        Pump();
        RECT restored = Bounds(window);
        Check(IsWindowVisible(window) && !IsIconic(window),
            "restoring the minimized settings window makes it visible and non-iconic");
        Check(restored.left == normal.left && restored.top == normal.top &&
            restored.right == normal.right && restored.bottom == normal.bottom,
            "restoring the minimized settings window returns its original normal bounds");
    }

    screenshot_app::CloseSettingsWindow();
    DestroyWindow(owner);
    Pump();
    std::printf("Minimize window tests: %d failure(s)\n", failures);
    return failures ? 1 : 0;
}
