#include "shell_launch_request.h"

namespace screenshot_app {

bool BuildShellLaunchRequest(const std::wstring& command,
                             const std::wstring& directory,
                             ShellLaunchRequest* request) {
    if (!request || directory.empty() || command.empty() || command.front() != L'\"') return false;
    const size_t executableEnd = command.find(L'\"', 1);
    if (executableEnd == std::wstring::npos) return false;

    request->directory = directory;
    request->executablePath = request->directory;
    if (request->executablePath.back() != L'\\' && request->executablePath.back() != L'/') {
        request->executablePath += L"\\";
    }
    request->executablePath += command.substr(1, executableEnd - 1);
    request->parameters = command.substr(executableEnd + 1);
    return true;
}

}  // namespace screenshot_app
