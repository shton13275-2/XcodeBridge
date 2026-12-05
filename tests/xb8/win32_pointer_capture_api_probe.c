#include <windows.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define CLASS_NAME L"XcodeBridgeXB8PointerCaptureApi"

typedef struct WindowState {
    const wchar_t *name;
    HWND hwnd;
    unsigned capture_changed_count;
    unsigned cancel_mode_count;
    HWND last_capture_owner;
} WindowState;

static bool check(bool condition, const char *message) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s (GetLastError=%lu)\n",
                message, (unsigned long)GetLastError());
        return false;
    }
    printf("PASS: %s\n", message);
    return true;
}

static LRESULT CALLBACK capture_window_proc(
    HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    WindowState *state =
        (WindowState *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    if (message == WM_NCCREATE) {
        const CREATESTRUCTW *create = (const CREATESTRUCTW *)lparam;
        state = (WindowState *)create->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)state);
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }
    if (state == NULL)
        return DefWindowProcW(hwnd, message, wparam, lparam);

    switch (message) {
    case WM_CAPTURECHANGED:
        ++state->capture_changed_count;
        state->last_capture_owner = (HWND)lparam;
        printf("%ls: WM_CAPTURECHANGED new_owner=%p\n",
               state->name, (void *)state->last_capture_owner);
        return 0;

    case WM_CANCELMODE:
        ++state->cancel_mode_count;
        printf("%ls: WM_CANCELMODE\n", state->name);
        if (GetCapture() == hwnd)
            (void)ReleaseCapture();
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    default:
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }
}

static bool create_test_window(
    HINSTANCE instance, WindowState *state, const wchar_t *title, int x) {
    state->hwnd = CreateWindowExW(
        0, CLASS_NAME, title, WS_OVERLAPPEDWINDOW,
        x, 100, 240, 180, NULL, NULL, instance, state);
    if (state->hwnd == NULL) {
        fprintf(stderr, "%ls: CreateWindowExW failed: %lu\n",
                title, (unsigned long)GetLastError());
        return false;
    }
    ShowWindow(state->hwnd, SW_SHOWNORMAL);
    UpdateWindow(state->hwnd);
    return true;
}

int main(void) {
    HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSEXW wc;
    WindowState first;
    WindowState second;
    bool ok = true;

    memset(&wc, 0, sizeof(wc));
    memset(&first, 0, sizeof(first));
    memset(&second, 0, sizeof(second));
    first.name = L"first";
    second.name = L"second";

    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = capture_window_proc;
    wc.hInstance = instance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));

    if (RegisterClassExW(&wc) == 0) {
        fprintf(stderr, "RegisterClassExW failed: %lu\n",
                (unsigned long)GetLastError());
        return 1;
    }

    if (!create_test_window(instance, &first,
                            L"XB8 pointer capture first", 100) ||
        !create_test_window(instance, &second,
                            L"XB8 pointer capture second", 400)) {
        ok = false;
        goto cleanup;
    }

    ok &= check(SetCapture(first.hwnd) != NULL ||
                GetCapture() == first.hwnd,
                "first window can acquire Win32 mouse capture");
    ok &= check(GetCapture() == first.hwnd,
                "GetCapture reports the first HWND as capture owner");

    (void)SetCapture(second.hwnd);
    ok &= check(GetCapture() == second.hwnd,
                "second window takes capture from the first window");
    ok &= check(first.capture_changed_count == 1 &&
                first.last_capture_owner == second.hwnd,
                "previous owner receives WM_CAPTURECHANGED with the new HWND");

    ok &= check(ReleaseCapture() != FALSE && GetCapture() == NULL,
                "ReleaseCapture clears the current Win32 capture owner");
    ok &= check(second.capture_changed_count == 1 &&
                second.last_capture_owner == NULL,
                "released owner receives WM_CAPTURECHANGED with NULL");

    (void)SetCapture(first.hwnd);
    ok &= check(GetCapture() == first.hwnd,
                "first window reacquires capture before cancel-mode test");
    (void)SendMessageW(first.hwnd, WM_CANCELMODE, 0, 0);
    ok &= check(first.cancel_mode_count == 1 && GetCapture() == NULL,
                "WM_CANCELMODE handler releases capture for its HWND");

    (void)SetCapture(second.hwnd);
    ok &= check(GetCapture() == second.hwnd,
                "second window acquires capture before destruction test");
    DestroyWindow(second.hwnd);
    ok &= check(!IsWindow(second.hwnd) && GetCapture() == NULL,
                "destroying the capture owner leaves no stale HWND capture");

cleanup:
    if (first.hwnd != NULL && IsWindow(first.hwnd)) {
        if (GetCapture() == first.hwnd) (void)ReleaseCapture();
        DestroyWindow(first.hwnd);
    }
    if (second.hwnd != NULL && IsWindow(second.hwnd)) {
        if (GetCapture() == second.hwnd) (void)ReleaseCapture();
        DestroyWindow(second.hwnd);
    }
    UnregisterClassW(CLASS_NAME, instance);

    if (!ok) return 2;
    puts("XB8_WIN32_POINTER_CAPTURE_API_OK");
    return 0;
}
