#pragma once

#include <string>

namespace screenshot_app {

struct ShellLaunchRequest {
    std::wstring executablePath;
    std::wstring parameters;
    std::wstring directory;

    const wchar_t* DirectoryPointer() const { return directory.c_str(); }
};

bool BuildShellLaunchRequest(const std::wstring& command,
                             const std::wstring& directory,
                             ShellLaunchRequest* request);

}  // namespace screenshot_app
