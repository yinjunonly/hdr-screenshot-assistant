#include "screenshot_commands.h"

namespace screenshot_app {

namespace {

std::wstring Quote(const std::wstring& value) {
    return L"\"" + value + L"\"";
}

}  // namespace

std::wstring BuildCaptureCommand(CaptureMode mode, const std::wstring& outputPath) {
    std::wstring command = Quote(L"HdrScreenshotCapture.exe");
    if (mode == CaptureMode::Region) {
        command += L" --select-region";
    }
    command += L" --output " + Quote(outputPath);
    return command;
}

std::wstring BuildEditorCommand(const std::wstring& inputPath, bool skipInitialCopy) {
    std::wstring command = Quote(L"HdrScreenshotEditor.exe") + L" --edit-file " + Quote(inputPath);
    if (skipInitialCopy) {
        command += L" --skip-initial-copy";
    }
    return command;
}

}  // namespace screenshot_app
