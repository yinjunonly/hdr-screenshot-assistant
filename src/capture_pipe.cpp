#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cwchar>
#include <string>
#include <vector>

#include "capture_pipe.h"

namespace {

const wchar_t kCapturePipeName[] = L"\\\\.\\pipe\\HdrScreenshotCapture";

std::wstring PipePath(const std::wstring& pipeName) {
    const std::wstring prefix = L"\\\\.\\pipe\\";
    if (pipeName.rfind(prefix, 0) == 0) return pipeName;
    return prefix + pipeName;
}

DWORD ElapsedSince(DWORD startTick) {
    return GetTickCount() - startTick;
}

void WaitForNextPipeAttempt(const std::wstring& pipePath, DWORD error, DWORD remainingMs) {
    if (error == ERROR_PIPE_BUSY) {
        WaitNamedPipeW(pipePath.c_str(), std::min<DWORD>(remainingMs, 100));
    } else {
        Sleep(std::min<DWORD>(remainingMs, 50));
    }
}

bool WriteCommand(HANDLE pipe, const std::wstring& command) {
    std::wstring payload = command + L"\n";
    DWORD bytesWritten = 0;
    DWORD bytesToWrite = static_cast<DWORD>(payload.size() * sizeof(wchar_t));
    BOOL ok = WriteFile(pipe, payload.data(), bytesToWrite, &bytesWritten, NULL);
    return ok && bytesWritten == bytesToWrite;
}

bool Cancelled(const std::atomic<bool>* cancelled) {
    return cancelled && cancelled->load();
}

// Every operation owns its OVERLAPPED/event until completion, including cancellation.
// No synchronous WriteFile can pin the host worker when a server stops reading.
bool Transfer(HANDLE pipe, bool write, void* buffer, DWORD size, DWORD* transferred,
              DWORD start, DWORD timeoutMs, const std::atomic<bool>* cancelled) {
    *transferred = 0;
    if (Cancelled(cancelled) || ElapsedSince(start) >= timeoutMs) return false;
    OVERLAPPED operation{};
    operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!operation.hEvent) return false;
    BOOL complete = write ? WriteFile(pipe, buffer, size, transferred, &operation)
                          : ReadFile(pipe, buffer, size, transferred, &operation);
    if (!complete && GetLastError() == ERROR_IO_PENDING) {
        for (;;) {
            DWORD elapsed = ElapsedSince(start);
            if (Cancelled(cancelled) || elapsed >= timeoutMs) {
                // CancelIo is safe here: this same worker issued the operation.
                CancelIo(pipe);
                GetOverlappedResult(pipe, &operation, transferred, TRUE);
                CloseHandle(operation.hEvent);
                return false;
            }
            DWORD wait = WaitForSingleObject(operation.hEvent, std::min<DWORD>(50, timeoutMs - elapsed));
            if (wait == WAIT_OBJECT_0) {
                complete = GetOverlappedResult(pipe, &operation, transferred, FALSE);
                break;
            }
            if (wait == WAIT_FAILED) {
                CancelIo(pipe);
                GetOverlappedResult(pipe, &operation, transferred, TRUE);
                complete = FALSE;
                break;
            }
        }
    }
    CloseHandle(operation.hEvent);
    return complete != FALSE && !Cancelled(cancelled);
}

bool TryParseExitCodeResponse(const std::vector<char>& responseBytes, DWORD* exitCode, bool* hasCompleteLine) {
    *hasCompleteLine = false;
    size_t charCount = responseBytes.size() / sizeof(wchar_t);
    if (charCount == 0) return false;

    std::wstring response(reinterpret_cast<const wchar_t*>(responseBytes.data()), charCount);
    size_t newline = response.find(L'\n');
    if (newline == std::wstring::npos) return false;

    *hasCompleteLine = true;
    response.resize(newline);
    if (!response.empty() && response.back() == L'\r') response.pop_back();

    wchar_t* end = NULL;
    unsigned long value = wcstoul(response.c_str(), &end, 10);
    if (end == response.c_str() || *end != L'\0') return false;

    if (exitCode) *exitCode = static_cast<DWORD>(value);
    return true;
}

}

namespace capture_pipe {

bool SendCommand(const std::wstring& command, DWORD timeoutMs) {
    return SendCommandToPipe(kCapturePipeName, command, timeoutMs);
}

bool SendCommandToPipe(const std::wstring& pipeName, const std::wstring& command, DWORD timeoutMs) {
    std::wstring pipePath = PipePath(pipeName);
    DWORD startTick = GetTickCount();
    for (;;) {
        HANDLE pipe = CreateFileW(pipePath.c_str(), GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                                  FILE_ATTRIBUTE_NORMAL, NULL);
        if (pipe != INVALID_HANDLE_VALUE) {
            bool ok = WriteCommand(pipe, command);
            CloseHandle(pipe);
            return ok;
        }

        DWORD error = GetLastError();
        DWORD elapsed = ElapsedSince(startTick);
        if (elapsed >= timeoutMs) return false;

        WaitForNextPipeAttempt(pipePath, error, timeoutMs - elapsed);
    }
}

bool SendCommandForExitCode(const std::wstring& command, DWORD timeoutMs, DWORD* exitCode) {
    return SendCommandForExitCodeToPipe(kCapturePipeName, command, timeoutMs, exitCode);
}

bool SendCommandForExitCodeToPipe(const std::wstring& pipeName,
                                  const std::wstring& command,
                                  DWORD timeoutMs,
                                  DWORD* exitCode,
                                  const std::atomic<bool>* cancelled) {
    if (exitCode) *exitCode = 1;

    std::wstring pipePath = PipePath(pipeName);
    DWORD startTick = GetTickCount();
    HANDLE pipe = INVALID_HANDLE_VALUE;
    for (;;) {
        if (Cancelled(cancelled)) return false;
        pipe = CreateFileW(pipePath.c_str(), GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                           FILE_FLAG_OVERLAPPED, NULL);
        if (pipe != INVALID_HANDLE_VALUE) break;

        DWORD elapsed = ElapsedSince(startTick);
        if (elapsed >= timeoutMs) return false;

        WaitForNextPipeAttempt(pipePath, GetLastError(), timeoutMs - elapsed);
    }

    std::wstring payload = command + L"\n";
    const DWORD bytes = static_cast<DWORD>(payload.size() * sizeof(wchar_t));
    DWORD written = 0;
    if (!Transfer(pipe, true, &payload[0], bytes, &written, startTick, timeoutMs, cancelled) ||
        written != bytes) {
        CloseHandle(pipe);
        return false;
    }

    std::vector<char> responseBytes;
    for (;;) {
        DWORD elapsed = ElapsedSince(startTick);
        if (Cancelled(cancelled) || elapsed >= timeoutMs) {
            CloseHandle(pipe);
            return false;
        }

        std::vector<char> buffer(4096);
        DWORD read = 0;
        if (!Transfer(pipe, false, buffer.data(), static_cast<DWORD>(buffer.size()), &read,
                      startTick, timeoutMs, cancelled) || read == 0) {
            CloseHandle(pipe);
            return false;
        }
        responseBytes.insert(responseBytes.end(), buffer.data(), buffer.data() + read);

        bool hasCompleteLine = false;
        bool parsed = TryParseExitCodeResponse(responseBytes, exitCode, &hasCompleteLine);
        if (!hasCompleteLine) continue;

        CloseHandle(pipe);
        return parsed;
    }
}

}
