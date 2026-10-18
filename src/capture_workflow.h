#pragma once

#include "screenshot_commands.h"
#include "screenshot_settings.h"

#include <string>

namespace screenshot_app {

struct CaptureProcessOutcome {
    bool started = false;
    unsigned long exitCode = 1;
};

class CaptureProcessRunner {
public:
    virtual ~CaptureProcessRunner() = default;
    virtual CaptureProcessOutcome RunCapture(const std::wstring& command) = 0;
    virtual bool OutputExists(const std::wstring& outputPath) = 0;
    virtual bool LaunchEditor(const std::wstring& command) = 0;
};

bool RunCaptureWorkflow(CaptureMode mode,
                        const std::wstring& outputPath,
                        const ScreenshotSettings& settings,
                        CaptureProcessRunner* runner);

}  // namespace screenshot_app
