#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

typedef struct process_result {
    BOOL started;
    DWORD error;
    DWORD exit_code;
} process_result;

static process_result observe_process(const wchar_t *application) {
    STARTUPINFOW startup;
    PROCESS_INFORMATION process;
    process_result result = { FALSE, ERROR_SUCCESS, 0 };

    ZeroMemory(&startup, sizeof(startup));
    ZeroMemory(&process, sizeof(process));
    startup.cb = sizeof(startup);

    if (!CreateProcessW(
            application, NULL, NULL, NULL, FALSE, CREATE_NO_WINDOW,
            NULL, NULL, &startup, &process)) {
        result.error = GetLastError();
        return result;
    }

    result.started = TRUE;
    if (WaitForSingleObject(process.hProcess, 10000) == WAIT_OBJECT_0) {
        if (!GetExitCodeProcess(process.hProcess, &result.exit_code)) {
            result.error = GetLastError();
        }
    } else {
        result.error = GetLastError();
        TerminateProcess(process.hProcess, 1);
        WaitForSingleObject(process.hProcess, 10000);
    }

    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return result;
}

int wmain(int argc, wchar_t **argv) {
    process_result macho;
    process_result control;

    if (argc != 3) {
        fwprintf(stderr, L"usage: loader-observer.exe <darwin-mach-o> <windows-pe>\n");
        return 2;
    }

    macho = observe_process(argv[1]);
    control = observe_process(argv[2]);

    wprintf(
        L"{\"darwin_macho_started\":%s,\"darwin_macho_error\":%lu,"
        L"\"windows_pe_control_started\":%s,\"windows_pe_control_error\":%lu,"
        L"\"windows_pe_control_exit_code\":%lu}\n",
        macho.started ? L"true" : L"false",
        (unsigned long)macho.error,
        control.started ? L"true" : L"false",
        (unsigned long)control.error,
        (unsigned long)control.exit_code
    );

    if (macho.started || macho.error != ERROR_BAD_EXE_FORMAT) {
        return 1;
    }
    if (!control.started || control.error != ERROR_SUCCESS || control.exit_code != 42) {
        return 1;
    }
    return 0;
}
