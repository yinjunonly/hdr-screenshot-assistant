#include "capture_workflow.h"

namespace screenshot_app {

bool RunCaptureWorkflow(CaptureMode mode,
                        const std::wstring& outputPath,
                        const ScreenshotSettings& settings,
                        CaptureProcessRunner* runner) {
    if (!runner) return false;

    std::wstring captureCommand = BuildCaptureCommand(mode, outputPath);
    captureCommand += settings.copyToClipboard ? L" --clipboard" : L" --no-clipboard";
    const CaptureProcessOutcome outcome = runner->RunCapture(captureCommand);
    if (!outcome.started || outcome.exitCode != 0 || !settings.openEditor ||
        !runner->OutputExists(outputPath)) {
        return false;
    }
    return runner->LaunchEditor(BuildEditorCommand(outputPath, !settings.copyToClipboard));
}

}  // namespace screenshot_app
