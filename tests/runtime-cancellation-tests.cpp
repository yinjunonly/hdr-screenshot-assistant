#include <windows.h>
#include <atomic>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>
#include "capture_pipe.h"
#include "process_util.h"

namespace {
int failures = 0;
void Check(bool value, const char* name) {
    std::printf("%s: %s\n", value ? "PASS" : "FAIL", name);
    if (!value) ++failures;
}
std::wstring PipeName(const wchar_t* scenario) {
    return L"\\\\.\\pipe\\HsaCancellationTest-" + std::to_wstring(GetCurrentProcessId()) + L"-" + scenario;
}
void PipeCancellation(const wchar_t* scenario, bool createServer, bool nonreading) {
    const auto name = PipeName(scenario);
    HANDLE server = INVALID_HANDLE_VALUE;
    if (createServer) {
        server = CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT, 1, 256, 256, 0, nullptr);
        Check(server != INVALID_HANDLE_VALUE, "create isolated test server");
        if (server == INVALID_HANDLE_VALUE) return;
    }
    HANDLE busyClient = INVALID_HANDLE_VALUE;
    if (createServer && !nonreading) {
        busyClient = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        Check(busyClient != INVALID_HANDLE_VALUE, "occupy sole server instance");
    }
    std::atomic<bool> cancel{false};
    bool result = true;
    DWORD code = 0;
    const std::wstring command = nonreading ? std::wstring(2 * 1024 * 1024, L'x') : L"capture-file\t1\tunused.bmp";
    std::thread worker([&] {
        result = capture_pipe::SendCommandForExitCodeToPipe(name, command, 30000, &code, &cancel);
    });
    Sleep(200);
    const DWORD start = GetTickCount();
    cancel = true;
    worker.join();
    const DWORD elapsed = GetTickCount() - start;
    std::printf("PIPE %ls: cancel_join_ms=%lu result=%d code=%lu\n", scenario, elapsed, result, code);
    Check(!result && code != 0, "cancelled pipe reports failure");
    Check(elapsed < 2000, "cancelled pipe joins within two seconds");
    if (busyClient != INVALID_HANDLE_VALUE) CloseHandle(busyClient);
    if (server != INVALID_HANDLE_VALUE) CloseHandle(server);
}
std::wstring EventName(const wchar_t* scenario) {
    return L"Local\\HsaCancellation-" + std::to_wstring(GetCurrentProcessId()) + L"-" + scenario;
}
bool StartOwnedChild(const std::wstring& command, PROCESS_INFORMATION* process) {
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    std::vector<wchar_t> buffer(command.begin(), command.end());
    buffer.push_back(0);
    return CreateProcessW(nullptr, buffer.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                           nullptr, nullptr, &startup, process) != FALSE;
}
void ProcessCancellation() {
    const auto startedName = EventName(L"started");
    HANDLE started = CreateEventW(nullptr, TRUE, FALSE, startedName.c_str());
    Check(started != nullptr, "create child readiness event");
    const auto command = QuoteCommandLineArgument(GetExePath()) + L" --sleep-child " + QuoteCommandLineArgument(startedName);
    PROCESS_INFORMATION unrelated{};
    Check(StartOwnedChild(QuoteCommandLineArgument(GetExePath()) + L" --sleep-child", &unrelated),
          "start unrelated sentinel child");
    std::atomic<bool> cancel{false};
    bool result = true;
    DWORD code = 0;
    std::thread worker([&] { result = RunHiddenCommandExitCode(command, 30000, &code, &cancel); });
    Check(WaitForSingleObject(started, 3000) == WAIT_OBJECT_0, "fallback child actually started");
    // Child writes its PID into a shared mapping, to prove exactly that process terminates.
    const auto mappingName = startedName + L"-pid";
    HANDLE mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, mappingName.c_str());
    DWORD pid = 0;
    if (mapping) {
        auto view = static_cast<const DWORD*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, sizeof(DWORD)));
        if (view) { pid = *view; UnmapViewOfFile(view); }
    }
    HANDLE fallback = pid ? OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr;
    Check(fallback != nullptr, "observe owned fallback process");
    const DWORD start = GetTickCount();
    cancel = true;
    worker.join();
    const DWORD elapsed = GetTickCount() - start;
    std::printf("PROCESS: cancel_join_ms=%lu result=%d code=%lu fallback_pid=%lu\n", elapsed, result, code, pid);
    Check(!result && code != 0, "cancelled fallback reports failure");
    Check(elapsed < 2000, "cancelled fallback joins within two seconds");
    Check(fallback && WaitForSingleObject(fallback, 0) == WAIT_OBJECT_0, "owned fallback terminated");
    Check(unrelated.hProcess && WaitForSingleObject(unrelated.hProcess, 0) == WAIT_TIMEOUT,
          "unrelated sentinel child remains alive");
    // The test owns the sentinel too; clean up only its explicit process handle.
    if (unrelated.hProcess) {
        TerminateProcess(unrelated.hProcess, 0);
        WaitForSingleObject(unrelated.hProcess, 1000);
        CloseHandle(unrelated.hProcess);
        CloseHandle(unrelated.hThread);
    }
    if (fallback) CloseHandle(fallback);
    if (mapping) CloseHandle(mapping);
    if (started) CloseHandle(started);
}
}
int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--sleep-child") {
        if (argc > 2) {
            int count = MultiByteToWideChar(CP_ACP, 0, argv[2], -1, nullptr, 0);
            std::vector<wchar_t> name(count);
            MultiByteToWideChar(CP_ACP, 0, argv[2], -1, name.data(), count);
            const auto mappingName = std::wstring(name.data()) + L"-pid";
            HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                                 sizeof(DWORD), mappingName.c_str());
            auto view = static_cast<DWORD*>(MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(DWORD)));
            if (view) { *view = GetCurrentProcessId(); UnmapViewOfFile(view); }
            HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, name.data());
            if (event) { SetEvent(event); CloseHandle(event); }
            // Keep mapping alive until the parent terminates this owned child.
        }
        Sleep(30000);
        return 0;
    }
    PipeCancellation(L"missing", false, false);
    PipeCancellation(L"busy", true, false);
    PipeCancellation(L"nonreading", true, true);
    ProcessCancellation();
    std::printf("CANCELLATION_FAILURES=%d\n", failures);
    return failures ? 1 : 0;
}
