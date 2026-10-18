#pragma once

#include <string>

namespace screenshot_app {

enum class CaptureMode {
    Region,
    Fullscreen,
};

std::wstring BuildCaptureCommand(CaptureMode mode, const std::wstring& outputPath);
std::wstring BuildEditorCommand(const std::wstring& inputPath, bool skipInitialCopy);

}  // namespace screenshot_app
