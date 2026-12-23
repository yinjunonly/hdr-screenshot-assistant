#include "capture_request_queue.h"
#include "fullscreen_capture_adapter.h"
#include "capture_paths.h"
#include "process_util.h"
#include "screenshot_settings.h"
#include "product_identity.h"
#include "localization.h"
#include <windows.h>
#include <cstdio>
#include <string>
#include <vector>
#include "isolated-registry.h"
namespace {
int failures = 0;
void Expect(bool ok, const char* message) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); ++failures; }
}
struct Value { const wchar_t* name; bool exists = false; DWORD type = 0; std::vector<BYTE> bytes; };
// Restore exact original types/bytes, including malformed values and absent keys.
class SettingsBackup {
    HKEY key = nullptr; bool existed = false; std::vector<Value> values;
public:
    SettingsBackup() {
        existed = RegOpenKeyExW(HKEY_CURRENT_USER, screenshot_app::kSettingsSubkey, 0,
            KEY_QUERY_VALUE | KEY_SET_VALUE, &key) == ERROR_SUCCESS;
        for (auto name : {L"CopyToClipboard", L"OpenEditor", L"Language", L"ScreenshotHotkeyMod",
                          L"ScreenshotHotkeyVk", L"FullscreenHotkeyMod", L"FullscreenHotkeyVk"}) {
            Value value{name, false, 0, {}}; DWORD size = 0;
            if (existed && RegQueryValueExW(key, name, nullptr, &value.type, nullptr, &size) == ERROR_SUCCESS) {
                value.bytes.resize(size);
                value.exists = RegQueryValueExW(key, name, nullptr, &value.type, value.bytes.data(), &size) == ERROR_SUCCESS;
            }
            values.push_back(value);
        }
        if (!key) RegCreateKeyExW(HKEY_CURRENT_USER, screenshot_app::kSettingsSubkey, 0, nullptr, 0,
            KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &key, nullptr);
    }
    void Clear() { for (const auto& v : values) RegDeleteValueW(key, v.name); }
    HKEY Key() { return key; }
    ~SettingsBackup() {
        for (const auto& v : values) {
            if (v.exists) RegSetValueExW(key, v.name, 0, v.type, v.bytes.data(), static_cast<DWORD>(v.bytes.size()));
            else RegDeleteValueW(key, v.name);
        }
        if (key) RegCloseKey(key);
        if (!existed) RegDeleteKeyW(HKEY_CURRENT_USER, screenshot_app::kSettingsSubkey);
    }
};
void QueueTests() {
    using capture_request::CompletionAction;
    capture_request::Queue q;
    auto first = q.Request(); auto second = q.Request(); auto third = q.Request();
    Expect(first.startCapture && !second.startCapture && !third.startCapture, "rapid requests do not reenter");
    Expect(q.Complete(999).action == CompletionAction::Ignore, "unknown completion ignored");
    auto next = q.Complete(first.generation);
    Expect(next.action == CompletionAction::StartLatest && next.generation == third.generation, "pending requests coalesce to latest");
    Expect(q.Complete(first.generation).action == CompletionAction::Ignore, "stale completion ignored");
    Expect(q.Complete(third.generation).action == CompletionAction::ShowResult, "latest capture displays result");
    auto cancelled = q.Request(); q.Request(); q.Cancel();
    Expect(q.Complete(cancelled.generation).action == CompletionAction::Ignore, "cancel suppresses active and pending result");
    auto fresh = q.Request();
    Expect(fresh.startCapture && q.Complete(fresh.generation).action == CompletionAction::ShowResult, "queue reusable after cancel completes");
}
void AdapterTests() {
    using namespace fullscreen_capture;
    const std::wstring image = L"C:\\capture space\\input.bmp", output = L"C:\\capture space\\output.png";
    Expect(GetNativePipeName() == L"HdrScreenshotCaptureMonitorV2", "independent native pipe identity");
    Expect(GetNativeHelperPath().find(L"HdrScreenshotCapture.exe") != std::wstring::npos, "colocated capture helper");
    Expect(BuildCaptureFilePipeCommand(2, image, L"") == L"capture-file\t2\t" + image, "file pipe protocol preserves spaced path");
    Expect(BuildFullscreenPipeCommand(1, image, L"80") == L"fullscreen-clip\t1\t" + image + L"\t80", "fullscreen pipe protocol");
    const std::wstring device = L"\\\\.\\DISPLAY2";
    const auto targetArg = L" --monitor-device " + QuoteCommandLineArgument(device);
    Expect(WithMonitorDevice(L"capture", device) == L"capture" + targetArg, "CLI locks requested device");
    Expect(WithMonitorDevice(L"", device).empty(), "missing helper remains missing");
    Expect(WithMonitorDevice(L"legacy", L"") == L"legacy", "legacy command remains valid");
    Expect(WithPipeMonitorDevice(BuildCaptureFilePipeCommand(2, image, L""), device, false) ==
        L"capture-file\t2\t" + image + L"\t\t" + device, "empty white slot preserved before target");
    Expect(WithPipeMonitorDevice(BuildFullscreenPipeCommand(1, image, L"3500"), device, true) ==
        L"fullscreen-clip\t1\t" + image + L"\t3500\t" + device, "white slot and fullscreen target preserved");
    Expect(WithMonitorDevice(BuildCaptureFileCommand(image, 1, L""), device).find(targetArg) != std::wstring::npos,
        "fallback command locks same target");
    Expect(WithMonitorDevice(BuildEditorSelectCommand(image, output, 2), device).find(targetArg) != std::wstring::npos,
        "selection editor locks same target");
    auto select = BuildEditorSelectCommand(image, output, 2);
    Expect(select.find(L" --select-file \"" + image + L"\"") != std::wstring::npos, "region editor retains selection and quotes input");
    Expect(select.find(L" --output \"" + output + L"\"") != std::wstring::npos, "editor quotes output");
    auto edit = BuildEditorEditCommand(image, output, 1, true);
    Expect(edit.find(L" --edit-file ") != std::wstring::npos && edit.find(L" --skip-initial-copy") != std::wstring::npos, "edit existing supports clipboard opt-out");
    Expect(BuildEditorEditCommand(image, output, 1, false).find(L"--skip-initial-copy") == std::wstring::npos, "clipboard enabled keeps initial copy");
    Expect(BuildCaptureFileCommand(image, 1, L"").find(L" --no-clipboard") != std::wstring::npos, "file fallback does not copy");
    Expect(BuildFullscreenCommand(image, 1, L"").find(L" --fullscreen-clip") != std::wstring::npos, "fullscreen fallback mode");
    Expect(capture_paths::RegionEditBmpPath() != capture_paths::FullscreenNotificationBmpPath(), "independent region and fullscreen paths");
    Expect(capture_paths::RegionEditBmpPath().find(L"HdrScreenshot") != std::wstring::npos, "capture path product namespace");
}
void SettingsTests() {
    SettingsBackup backup; backup.Clear(); screenshot_app::ScreenshotSettings settings;
    Expect(screenshot_app::LoadScreenshotSettings(&settings), "missing settings load defaults");
    Expect(settings.copyToClipboard && settings.openEditor && settings.language == 0, "missing boolean/language defaults");
    Expect(settings.screenshotHotkeyVk == 'S' && settings.fullscreenHotkeyVk == 'S', "missing hotkey defaults");
    Expect(settings.screenshotHotkeyMod == (MOD_CONTROL | MOD_ALT) &&
        settings.fullscreenHotkeyMod == (MOD_CONTROL | MOD_ALT | MOD_SHIFT), "missing hotkey modifier defaults");
    settings.copyToClipboard = false; settings.openEditor = false; settings.language = 7;
    settings.screenshotHotkeyMod = MOD_ALT; settings.screenshotHotkeyVk = 'Q';
    settings.fullscreenHotkeyMod = 0; settings.fullscreenHotkeyVk = 0;
    Expect(screenshot_app::SaveScreenshotSettings(settings), "save settings");
    screenshot_app::ScreenshotSettings actual;
    Expect(screenshot_app::LoadScreenshotSettings(&actual), "reload settings");
    Expect(!actual.copyToClipboard && !actual.openEditor && actual.language == 7 &&
        actual.screenshotHotkeyMod == MOD_ALT && actual.screenshotHotkeyVk == 'Q' && actual.fullscreenHotkeyVk == 0,
        "persist booleans language custom and cleared hotkeys");
    DWORD invalid = 999;
    RegSetValueExW(backup.Key(), L"Language", 0, REG_DWORD, reinterpret_cast<BYTE*>(&invalid), sizeof(invalid));
    Expect(!screenshot_app::LoadScreenshotSettings(&actual) && actual.language == 0, "invalid stored language rejected with safe default");
    backup.Clear();
    RegSetValueExW(backup.Key(), L"ScreenshotHotkeyMod", 0, REG_DWORD, reinterpret_cast<BYTE*>(&invalid), sizeof(invalid));
    Expect(!screenshot_app::LoadScreenshotSettings(&actual) && actual.screenshotHotkeyMod == (MOD_CONTROL | MOD_ALT),
        "invalid stored modifier mask rejected with safe default");
    backup.Clear();
    const wchar_t malformed[] = L"not a boolean";
    RegSetValueExW(backup.Key(), L"CopyToClipboard", 0, REG_SZ, reinterpret_cast<const BYTE*>(malformed), sizeof(malformed));
    Expect(!screenshot_app::LoadScreenshotSettings(&actual) && actual.copyToClipboard, "wrong registry type rejected with safe default");
    settings.screenshotHotkeyMod = 0xffff;
    Expect(!screenshot_app::SaveScreenshotSettings(settings), "invalid hotkey cannot be saved");
    Expect(!screenshot_app::LoadScreenshotSettings(nullptr), "null load destination rejected");
}
void LocalizationTests() {
    for (int language = 1; language <= 7; ++language)
        for (int text = 0; text < TxtTextCount; ++text)
            Expect(LocalizedText(language, static_cast<TextId>(text))[0] != 0, "supported localized labels nonempty");
    Expect(std::wstring(LocalizedText(1, TxtHotkeyScreenshot)) != LocalizedText(2, TxtHotkeyScreenshot), "language changes shortcut label");
}
}
int main() {
    IsolatedRegistry isolatedRegistry;
    QueueTests(); AdapterTests(); SettingsTests(); LocalizationTests();
    if (failures) return 1;
    std::puts("PASS: migrated queue, adapter, settings and localization behavior"); return 0;
}
