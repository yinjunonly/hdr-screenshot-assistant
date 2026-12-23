#pragma once

#include <string>
#include <windows.h>

namespace editor {

struct EditorOptions {
    bool warmup = false;
    bool selectMode = false;
    std::wstring monitorDevice;
    std::wstring imagePath;
    std::wstring outputPath;
    int language = 2;
    bool skipInitialCopy = false;
    bool allowWindowCaptureForTests = false;
};

inline bool TargetMonitorInfo(const EditorOptions& options, MONITORINFOEXW* result) {
    if (options.monitorDevice.empty()) {
        result->cbSize = sizeof(*result);
        return GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), result) != FALSE;
    }
    struct Search { const std::wstring* device; MONITORINFOEXW* result; bool found; } search{&options.monitorDevice, result, false};
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, LPRECT, LPARAM data) -> BOOL {
        auto* search = reinterpret_cast<Search*>(data);
        MONITORINFOEXW info{}; info.cbSize = sizeof(info);
        if (GetMonitorInfoW(monitor, &info) && *search->device == info.szDevice) {
            *search->result = info; search->found = true; return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&search));
    return search.found;
}

bool ParseEditorOptions(EditorOptions* options, std::wstring* error);

}  // namespace editor
