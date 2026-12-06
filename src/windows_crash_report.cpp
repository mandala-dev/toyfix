#include "windows_crash_report.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dbghelp.h>
#include <shlobj.h>

#include <filesystem>
#include <memory>
#include <string>

namespace {
// Process-lifetime state. A faulting thread can have little stack left or hold a
// CRT lock. Its filter only publishes the original context and signals the writer.
HANDLE requested;
HANDLE finished;
LONG reporting;
MINIDUMP_EXCEPTION_INFORMATION fault;
wchar_t filename[32768];

DWORD WINAPI writeDump(void*) {
    WaitForSingleObject(requested, INFINITE);
    HANDLE file = CreateFileW(filename, GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        const BOOL written = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(),
                                               file, MiniDumpNormal, &fault, nullptr, nullptr);
        CloseHandle(file);
        if (!written) DeleteFileW(filename);
    }
    SetEvent(finished);
    return 0;
}

LONG WINAPI report(EXCEPTION_POINTERS* exception) {
    if (InterlockedCompareExchange(&reporting, 1, 0) == 0) {
        fault.ThreadId = GetCurrentThreadId();
        fault.ExceptionPointers = exception;
        SetEvent(requested);
    }
    // A damaged process may hold a lock needed by DbgHelp. Bound this attempt
    // and let Windows handle termination even when the dump cannot be written.
    WaitForSingleObject(finished, 5000);
    return EXCEPTION_CONTINUE_SEARCH;
}
}

void installWindowsCrashReporter() noexcept {
    try {
        PWSTR local = nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) return;
        std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> owner(local, CoTaskMemFree);
        auto directory = std::filesystem::path(local) / L"ToyFix" / L"Crashes";
        std::filesystem::create_directories(directory);
        FILETIME time;
        GetSystemTimeAsFileTime(&time);
        ULARGE_INTEGER stamp{};
        stamp.LowPart = time.dwLowDateTime;
        stamp.HighPart = time.dwHighDateTime;
        auto path = directory / (L"toyfix-" + std::to_wstring(stamp.QuadPart) + L"-" +
                                 std::to_wstring(GetCurrentProcessId()) + L".dmp");
        if (path.native().size() >= _countof(filename)) return;
        wcscpy_s(filename, path.c_str());
        requested = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        finished = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        HANDLE writer = requested && finished ? CreateThread(nullptr, 0, writeDump, nullptr, 0, nullptr) : nullptr;
        if (!writer) {
            if (requested) CloseHandle(requested);
            if (finished) CloseHandle(finished);
            return;
        }
        CloseHandle(writer);
        ULONG reserve = 32 * 1024;
        SetThreadStackGuarantee(&reserve);
        SetUnhandledExceptionFilter(report);
    } catch (...) {
        // A missing or unwritable diagnostics directory must not prevent startup.
    }
}
