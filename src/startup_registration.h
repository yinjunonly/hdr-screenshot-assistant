#pragma once
#include <windows.h>
#include <string>
namespace startup_registration {
inline constexpr wchar_t kTaskId[] = L"HdrScreenshotAssistantStartup";
inline constexpr wchar_t kRunValue[] = L"HdrScreenshotAssistant";
enum class Status { Disabled, Enabled, DisabledByUser, DisabledByPolicy, EnabledByPolicy, Error };
struct State {
    Status status = Status::Disabled;
    DWORD error = ERROR_SUCCESS;
    bool enabled() const { return status == Status::Enabled || status == Status::EnabledByPolicy; }
    bool known() const { return status != Status::Error; }
};
State Query();
State SetEnabled(bool enabled);
bool IsBackgroundInvocation(const wchar_t* commandLine);
}
