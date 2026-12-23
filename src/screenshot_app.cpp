#include <windows.h>
#include <shellapi.h>
#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include "product_identity.h"
#include "screenshot_settings.h"
#include "screenshot_window.h"
#include "localization.h"
#include "app_hotkeys.h"
#include "capture_paths.h"
#include "capture_pipe.h"
#include "capture_request_queue.h"
#include "fullscreen_capture_adapter.h"
#include "editor_window_control.h"
#include "process_util.h"
#include "tray_icon.h"
#include "ui_dpi.h"
#include "ui_theme.h"
#include "startup_registration.h"

// Port of the full application's screenshot workers, generation queue and tray loop.
// The retained helpers continue to own capture/HDR, selection and image algorithms.
namespace {
using namespace screenshot_app;
constexpr wchar_t kWindowClass[] = L"HdrScreenshotAssistantTrayWindow";
constexpr wchar_t kInstanceMutex[] = L"Local\\HdrScreenshotAssistantHost";
constexpr UINT kTrayMessage = WM_APP + 1;
constexpr UINT kRegionCaptureDoneMessage = WM_APP + 6;
constexpr UINT kFullscreenCaptureDoneMessage = WM_APP + 7;
constexpr UINT kShowSettingsMessage = WM_APP + 8;
constexpr int kRegionHotkey = 1, kFullscreenHotkey = 2;
constexpr UINT kRegionCommand = 1001, kFullscreenCommand = 1002;
constexpr UINT kSettingsCommand = 1003, kExitCommand = 1005;
constexpr UINT kStartupCommand = 1006;
HWND g_mainWindow = nullptr;
ScreenshotSettings g_settings;
tray_icon::TrayIcon g_tray;
capture_request::Queue g_regionCaptureRequests;
bool g_pendingFullscreen = false;
std::wstring g_pendingMonitorDevice;
std::wstring CursorMonitorDevice() {
    POINT cursor{};
    if (!GetCursorPos(&cursor)) return L"";
    MONITORINFOEXW info{}; info.cbSize = sizeof(info);
    return GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTONULL), &info)
        ? info.szDevice : L"";
}
bool g_nativeCaptureServerStartAttempted = false;
bool g_editorWarmupAttempted = false;
bool g_recording = false;
std::thread g_worker;
std::atomic<bool> g_stopping{false};
std::atomic<std::uint64_t> g_latestGeneration{0};

const wchar_t* T(TextId id) { return LocalizedText(ResolveUiLanguage(g_settings.language), id); }
void Notify(TextId id) {
    g_tray.ShowNotification(kProductName, T(id));
}
bool RegisterHotkeys(const ScreenshotSettings& settings) {
    return app_hotkeys::Register(g_mainWindow, kRegionHotkey,
        {settings.screenshotHotkeyMod, settings.screenshotHotkeyVk}, kFullscreenHotkey,
        {settings.fullscreenHotkeyMod, settings.fullscreenHotkeyVk});
}
void StartNativeCaptureHelperServer() {
    if (g_nativeCaptureServerStartAttempted || g_stopping) return;
    auto command = fullscreen_capture::BuildNativeServerCommand(ResolveUiLanguage(g_settings.language));
    if (!command.empty())
        g_nativeCaptureServerStartAttempted = LaunchDetachedHidden(command, DirectoryFromPath(GetExePath()));
}
void StartNativeEditorWarmup() {
    if (g_editorWarmupAttempted || g_stopping) return;
    auto command = fullscreen_capture::BuildEditorWarmupCommand();
    if (!command.empty())
        g_editorWarmupAttempted = LaunchDetachedHidden(command, DirectoryFromPath(GetExePath()));
}
struct CaptureResult {
    std::uint64_t generation;
    bool fullscreen;
    bool captured;
    bool pipeFailed;
    bool helperMissing;
    ScreenshotSettings settings;
    std::wstring path;
    std::wstring editCommand;
    std::wstring monitorDevice;
};
std::wstring EditorCommand(bool fullscreen, const std::wstring& path, const ScreenshotSettings& settings, const std::wstring& monitorDevice) {
    const int language = ResolveUiLanguage(settings.language);
    auto command = fullscreen
        ? fullscreen_capture::BuildEditorEditCommand(path, capture_paths::ReplaceExtension(path, L".png"), language, !settings.copyToClipboard)
        : fullscreen_capture::BuildEditorSelectCommand(path, capture_paths::ReplaceExtension(path, L".png"), language);
    if (!command.empty() && !fullscreen && !settings.copyToClipboard) command += L" --skip-initial-copy";
    command = fullscreen_capture::WithMonitorDevice(command, monitorDevice);
    return command;
}
void StartRegionCapture(HWND owner, std::uint64_t generation) {
    if (g_worker.joinable()) g_worker.join();
    const bool fullscreen = g_pendingFullscreen;
    const auto settings = g_settings;
    const int language = ResolveUiLanguage(settings.language);
    const auto path = fullscreen ? capture_paths::FullscreenNotificationBmpPath() : capture_paths::RegionEditBmpPath();
    const bool nativeCopy = fullscreen && settings.copyToClipboard && !settings.openEditor;
    const auto monitorDevice = g_pendingMonitorDevice;
    const std::wstring whiteField, whiteArgument;
    auto nativeCommand = nativeCopy
        ? fullscreen_capture::BuildFullscreenCommand(path, language, whiteArgument)
        : fullscreen_capture::BuildCaptureFileCommand(path, language, whiteArgument);
    auto pipeCommand = nativeCopy
        ? fullscreen_capture::BuildFullscreenPipeCommand(language, path, whiteField)
        : fullscreen_capture::BuildCaptureFilePipeCommand(language, path, whiteField);
    nativeCommand = fullscreen_capture::WithMonitorDevice(nativeCommand, monitorDevice);
    pipeCommand = fullscreen_capture::WithPipeMonitorDevice(pipeCommand, monitorDevice, false);
    auto editCommand = EditorCommand(fullscreen, path, settings, monitorDevice);
    StartNativeCaptureHelperServer();
    StartNativeEditorWarmup();
    auto result = std::unique_ptr<CaptureResult>(new CaptureResult{
        generation, fullscreen, false, false, nativeCommand.empty() || editCommand.empty(), settings, path, editCommand, monitorDevice});
    g_worker = std::thread([owner, nativeCommand, pipeCommand, result = std::move(result)]() mutable {
        if (!result->helperMissing && !g_stopping) {
            DWORD code = 1;
            bool sent = capture_pipe::SendCommandForExitCodeToPipe(
                fullscreen_capture::GetNativePipeName(), pipeCommand, 15000, &code, &g_stopping);
            result->pipeFailed = !sent;
            result->captured = sent && code == 0 && FileExists(result->path);
            if (!result->captured && !g_stopping && g_latestGeneration == result->generation) {
                // The timed-out server can still own the original output. A fallback must
                // never share it, or a late write could corrupt the selected editor input.
                const auto fallbackPath = result->fullscreen
                    ? capture_paths::FullscreenNotificationBmpPath() : capture_paths::RegionEditBmpPath();
                auto command = nativeCommand;
                const auto quoted = QuoteCommandLineArgument(result->path);
                auto position = command.find(quoted);
                if (position != std::wstring::npos)
                    command.replace(position, quoted.size(), QuoteCommandLineArgument(fallbackPath));
                bool completed = RunHiddenCommandExitCode(command, 30000, &code, &g_stopping);
                result->captured = completed && code == 0 && FileExists(fallbackPath);
                if (result->captured) {
                    result->path = fallbackPath;
                    result->editCommand = EditorCommand(result->fullscreen, fallbackPath, result->settings, result->monitorDevice);
                }
            }
        }
        UINT message = result->fullscreen ? kFullscreenCaptureDoneMessage : kRegionCaptureDoneMessage;
        if (!g_stopping && PostMessageW(owner, message, 0, reinterpret_cast<LPARAM>(result.get())))
            result.release();
    });
}
void RequestCapture(bool fullscreen) {
    if (g_stopping) return;
    const auto monitorDevice = CursorMonitorDevice();
    if (monitorDevice.empty()) { Notify(TxtCaptureLaunchFailed); return; }
    g_pendingMonitorDevice = monitorDevice;
    HideSettingsWindow();
    editor_window_control::CloseAll();
    g_pendingFullscreen = fullscreen;
    auto request = g_regionCaptureRequests.Request();
    g_latestGeneration = request.generation;
    if (request.startCapture) StartRegionCapture(g_mainWindow, request.generation);
}
void CaptureRegion() { RequestCapture(false); }
void CaptureFullscreen() { RequestCapture(true); }
void LaunchEditor(const std::wstring& command) {
    editor_window_control::CloseAll();
    if (command.empty() || !LaunchDetached(command, DirectoryFromPath(GetExePath())))
        Notify(TxtCaptureLaunchFailed);
}
void ExitApp() { PostMessageW(g_mainWindow, WM_CLOSE, 0, 0); }
bool ApplySettings(const ScreenshotSettings& next, std::wstring* error) {
    const auto before=startup_registration::Query();
    if(!before.known()) { if(error)*error=T(TxtStartupError); return false; }
    const auto previous=g_settings;
    if (!RegisterHotkeys(next)) {
        bool restored=RegisterHotkeys(g_settings);
        if (g_recording) app_hotkeys::Unregister(g_mainWindow, kRegionHotkey, kFullscreenHotkey);
        if (error) *error = T(restored?TxtApplyError:TxtStartupRollbackError);
        return false;
    }
    const bool change=next.startupEnabled!=before.enabled();
    auto actual=before;
    if(change) actual=startup_registration::SetEnabled(next.startupEnabled);
    if(!actual.known() || actual.enabled()!=next.startupEnabled) {
        bool hotkeysRestored=RegisterHotkeys(previous);
        // Re-read because an API error can follow a successful OS write.
        auto observed=startup_registration::Query();
        bool rollback=true;
        if(change && (!observed.known() || observed.enabled()!=before.enabled())) {
            observed=startup_registration::SetEnabled(before.enabled());
            rollback=observed.known() && observed.enabled()==before.enabled();
        }
        if(observed.known()) g_settings.startupEnabled=observed.enabled();
        if(g_recording) app_hotkeys::Unregister(g_mainWindow,kRegionHotkey,kFullscreenHotkey);
        if(error)*error=T(rollback&&hotkeysRestored?TxtStartupError:TxtStartupRollbackError);
        return false;
    }
    if (!SaveScreenshotSettings(next)) {
        bool hotkeysRestored=RegisterHotkeys(previous);
        auto restored=change?startup_registration::SetEnabled(before.enabled()):before;
        auto observed=restored.known()?restored:startup_registration::Query();
        if(observed.known()) g_settings.startupEnabled=observed.enabled();
        if (g_recording) app_hotkeys::Unregister(g_mainWindow, kRegionHotkey, kFullscreenHotkey);
        if (error) *error = T(hotkeysRestored&&!ScreenshotSettingsRollbackFailed()&&restored.known()&&restored.enabled()==before.enabled()?TxtApplyError:TxtStartupRollbackError);
        return false;
    }
    g_settings = next;
    if (g_recording) app_hotkeys::Unregister(g_mainWindow, kRegionHotkey, kFullscreenHotkey);
    return true;
}
void RecordingChanged(bool recording) {
    g_recording = recording;
    if (recording) app_hotkeys::Unregister(g_mainWindow, kRegionHotkey, kFullscreenHotkey);
    else if (!RegisterHotkeys(g_settings)) Notify(TxtApplyError);
}
void ShowSettings() {
    auto state=startup_registration::Query();
    if(state.known()) g_settings.startupEnabled=state.enabled();
    WindowActions actions{};
    actions.apply = ApplySettings;
    actions.captureRegion = CaptureRegion;
    actions.captureFullscreen = CaptureFullscreen;
    actions.recordingChanged = RecordingChanged;
    ShowSettingsWindow(g_mainWindow, g_settings, actions);
}
void ShowMenu(HWND owner) {
    const auto appearance=ui_theme::BuildTheme();
    ui_theme::ApplySystemMenuTheme(appearance.dark,appearance.highContrast);
    const auto startup=startup_registration::Query();
    if(startup.known()) {g_settings.startupEnabled=startup.enabled();RefreshSettingsStartupState(startup.enabled());}
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kRegionCommand, T(TxtHotkeyScreenshot));
    AppendMenuW(menu, MF_STRING, kFullscreenCommand, T(TxtHotkeyFullscreen));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (startup.enabled()?MF_CHECKED:MF_UNCHECKED),kStartupCommand,T(TxtStartWithWindows));
    AppendMenuW(menu, MF_STRING, kSettingsCommand, T(TxtMenuSettings));
    AppendMenuW(menu, MF_STRING, kExitCommand, T(TxtMenuExit));
    POINT point{}; GetCursorPos(&point);
    SetForegroundWindow(owner);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, point.x, point.y, 0, owner, nullptr);
    DestroyMenu(menu);
    PostMessageW(owner, WM_NULL, 0, 0);
}
LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    static const UINT taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    if (message == taskbarCreated) {
        g_tray.Add(GetModuleHandleW(nullptr), hwnd, kTrayMessage, 1, kProductName);
        return 0;
    }
    switch (message) {
    case WM_THEMECHANGED:
    case WM_SETTINGCHANGE: {
        const auto appearance=ui_theme::BuildTheme();
        ui_theme::ApplySystemMenuTheme(appearance.dark,appearance.highContrast);
        return 0;
    }
    case WM_TIMER:
        KillTimer(hwnd, 1);
        StartNativeCaptureHelperServer(); StartNativeEditorWarmup();
        return 0;
    case kShowSettingsMessage: ShowSettings(); return 0;
    case WM_HOTKEY:
        if (wParam == kRegionHotkey) CaptureRegion();
        else if (wParam == kFullscreenHotkey) CaptureFullscreen();
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case kRegionCommand: CaptureRegion(); break;
        case kFullscreenCommand: CaptureFullscreen(); break;
        case kSettingsCommand: ShowSettings(); break;
        case kStartupCommand: {
            auto before=startup_registration::Query();
            auto actual=before.known()?startup_registration::SetEnabled(!before.enabled()):before;
            const bool changed=actual.known()&&actual.enabled()!=before.enabled();
            if(!actual.known())actual=startup_registration::Query();
            if(actual.known()) {
                g_settings.startupEnabled=actual.enabled();
                RefreshSettingsStartupState(actual.enabled());
            }
            if(!changed) Notify(TxtStartupError);
            break;
        }
        case kExitCommand: ExitApp(); break;
        }
        return 0;
    case kTrayMessage:
        switch (LOWORD(lParam)) {
        case WM_RBUTTONUP: case WM_CONTEXTMENU: ShowMenu(hwnd); break;
        case WM_LBUTTONUP: case NIN_SELECT: case NIN_KEYSELECT: ShowSettings(); break;
        }
        return 0;
    case kRegionCaptureDoneMessage:
    case kFullscreenCaptureDoneMessage: {
        std::unique_ptr<CaptureResult> result(reinterpret_cast<CaptureResult*>(lParam));
        if (g_worker.joinable()) g_worker.join();
        if (result->pipeFailed) g_nativeCaptureServerStartAttempted = false;
        auto completion = g_regionCaptureRequests.Complete(result->generation);
        if (completion.action == capture_request::CompletionAction::StartLatest) {
            StartRegionCapture(hwnd, completion.generation);
            return 0;
        }
        if (completion.action != capture_request::CompletionAction::ShowResult) return 0;
        if (!result->captured || !FileExists(result->path)) {
            Notify(result->helperMissing ? TxtCaptureHelperMissing : TxtCaptureLaunchFailed);
            return 0;
        }
        if (result->fullscreen) {
            Notify(result->settings.copyToClipboard && !result->settings.openEditor ? TxtHotkeyCopied : TxtCaptureReady);
            if (result->settings.openEditor) LaunchEditor(result->editCommand);
        } else LaunchEditor(result->editCommand);
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd); return 0;
    case WM_DESTROY: {
        g_stopping = true;
        KillTimer(hwnd, 1);
        app_hotkeys::Unregister(hwnd, kRegionHotkey, kFullscreenHotkey);
        CloseSettingsWindow();
        if (g_worker.joinable()) g_worker.join();
        MSG pending{};
        while (PeekMessageW(&pending, hwnd, kRegionCaptureDoneMessage, kFullscreenCaptureDoneMessage, PM_REMOVE))
            delete reinterpret_cast<CaptureResult*>(pending.lParam);
        editor_window_control::CloseAll();
        g_tray.Remove();
        PostQuitMessage(0); return 0;
    }
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}
}
int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) {
    const bool background=startup_registration::IsBackgroundInvocation(GetCommandLineW());
    ui_dpi::EnablePerMonitorV2();
    HANDLE mutex = CreateMutexW(nullptr, FALSE, kInstanceMutex);
    if (!mutex) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = nullptr;
        for (int attempt = 0; attempt < 40 && !existing; ++attempt) {
            existing = FindWindowW(kWindowClass, nullptr);
            if (!existing) Sleep(50);
        }
        if (existing && !background) {
            DWORD process = 0; GetWindowThreadProcessId(existing, &process);
            AllowSetForegroundWindow(process);
            PostMessageW(existing, kShowSettingsMessage, 0, 0);
        }
        CloseHandle(mutex); return 0;
    }
    LoadScreenshotSettings(&g_settings);
    WNDCLASSW wc{}; wc.hInstance = instance;
    wc.lpfnWndProc = WindowProc; wc.lpszClassName = kWindowClass;
    if (!RegisterClassW(&wc)) { CloseHandle(mutex); return 1; }
    g_mainWindow = CreateWindowExW(0, kWindowClass, kProductName, 0, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    if (!g_mainWindow) { CloseHandle(mutex); return 1; }
    g_tray.Add(instance, g_mainWindow, kTrayMessage, 1, kProductName);
    bool registered = RegisterHotkeys(g_settings);
    if(!background) ShowSettings();
    if (!registered) {
        if(background) Notify(TxtApplyError);
        else MessageBoxW(GetSettingsWindow(), T(TxtApplyError), kProductName, MB_OK | MB_ICONWARNING);
    }
    SetTimer(g_mainWindow, 1, 250, nullptr);
    MSG message{};
    int status;
    while ((status = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        if (screenshot_app::HandleSettingsMessage(&message)) continue;
        TranslateMessage(&message); DispatchMessageW(&message);
    }
    CloseHandle(mutex);
    return status == -1 ? 1 : static_cast<int>(message.wParam);
}
