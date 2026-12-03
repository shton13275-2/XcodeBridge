#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdbool.h>
#include <stdio.h>

static const wchar_t* WINDOW_CLASS_NAME = L"XcodeBridgeWindowMessageProbe";
static unsigned size_count = 0;
static unsigned keydown_count = 0;
static unsigned mousemove_count = 0;
static unsigned close_count = 0;
static unsigned destroy_count = 0;
static WPARAM last_key = 0;
static int last_mouse_x = -1;
static int last_mouse_y = -1;
static int last_width = 0;
static int last_height = 0;

static LRESULT CALLBACK probe_window_proc(HWND window, UINT message,
                                           WPARAM wparam, LPARAM lparam) {
    switch (message) {
        case WM_SIZE:
            last_width = (int)LOWORD(lparam);
            last_height = (int)HIWORD(lparam);
            if (last_width == 320 && last_height == 240) ++size_count;
            return 0;

        case WM_KEYDOWN:
            last_key = wparam;
            if (last_key == VK_F6) ++keydown_count;
            return 0;

        case WM_MOUSEMOVE:
            last_mouse_x = (int)(short)LOWORD(lparam);
            last_mouse_y = (int)(short)HIWORD(lparam);
            if (last_mouse_x == 37 && last_mouse_y == 29) ++mousemove_count;
            return 0;

        case WM_CLOSE:
            ++close_count;
            DestroyWindow(window);
            return 0;

        case WM_DESTROY:
            ++destroy_count;
            return 0;

        default:
            return DefWindowProcW(window, message, wparam, lparam);
    }
}

static bool post_probe_messages(HWND window) {
    if (!PostMessageW(window, WM_SIZE, SIZE_RESTORED,
                      MAKELPARAM(320, 240))) {
        fprintf(stderr, "PostMessageW(WM_SIZE) failed: %lu\n", GetLastError());
        return false;
    }
    if (!PostMessageW(window, WM_KEYDOWN, VK_F6, 1)) {
        fprintf(stderr, "PostMessageW(WM_KEYDOWN) failed: %lu\n", GetLastError());
        return false;
    }
    if (!PostMessageW(window, WM_MOUSEMOVE, 0, MAKELPARAM(37, 29))) {
        fprintf(stderr, "PostMessageW(WM_MOUSEMOVE) failed: %lu\n", GetLastError());
        return false;
    }
    if (!PostMessageW(window, WM_CLOSE, 0, 0)) {
        fprintf(stderr, "PostMessageW(WM_CLOSE) failed: %lu\n", GetLastError());
        return false;
    }
    return true;
}

static bool pump_messages_until_closed(HWND window) {
    unsigned dispatched = 0;
    MSG message;

    while (IsWindow(window) && dispatched < 64) {
        if (!PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
            continue;
        }
        if (message.message == WM_QUIT) {
            fprintf(stderr, "Unexpected WM_QUIT during probe\n");
            return false;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
        ++dispatched;
    }

    if (IsWindow(window)) {
        fprintf(stderr, "Message pump limit reached before window closed\n");
        return false;
    }
    printf("MESSAGES_DISPATCHED=%u\n", dispatched);
    return true;
}

int main(void) {
    HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSEXW window_class = {0};
    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = probe_window_proc;
    window_class.hInstance = instance;
    window_class.lpszClassName = WINDOW_CLASS_NAME;

    if (RegisterClassExW(&window_class) == 0) {
        fprintf(stderr, "RegisterClassExW failed: %lu\n", GetLastError());
        return 1;
    }

    HWND window = CreateWindowExW(
        0, WINDOW_CLASS_NAME, L"XcodeBridge Win32 message probe",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        400, 300, NULL, NULL, instance, NULL);
    if (window == NULL) {
        fprintf(stderr, "CreateWindowExW failed: %lu\n", GetLastError());
        UnregisterClassW(WINDOW_CLASS_NAME, instance);
        return 2;
    }

    ShowWindow(window, SW_SHOWNORMAL);
    if (!IsWindowVisible(window)) {
        fprintf(stderr, "Probe HWND did not become visible\n");
        DestroyWindow(window);
        UnregisterClassW(WINDOW_CLASS_NAME, instance);
        return 3;
    }

    if (!post_probe_messages(window)) {
        DestroyWindow(window);
        UnregisterClassW(WINDOW_CLASS_NAME, instance);
        return 4;
    }

    if (!pump_messages_until_closed(window)) {
        if (IsWindow(window)) DestroyWindow(window);
        UnregisterClassW(WINDOW_CLASS_NAME, instance);
        return 5;
    }

    printf("WM_SIZE_COUNT=%u SIZE=%dx%d\n",
           size_count, last_width, last_height);
    printf("WM_KEYDOWN_COUNT=%u VK=0x%llX\n",
           keydown_count, (unsigned long long)last_key);
    printf("WM_MOUSEMOVE_COUNT=%u POSITION=%d,%d\n",
           mousemove_count, last_mouse_x, last_mouse_y);
    printf("WM_CLOSE_COUNT=%u\n", close_count);
    printf("WM_DESTROY_COUNT=%u\n", destroy_count);

    const bool ok =
        size_count >= 1 && last_width == 320 && last_height == 240 &&
        keydown_count == 1 && last_key == VK_F6 &&
        mousemove_count == 1 && last_mouse_x == 37 && last_mouse_y == 29 &&
        close_count == 1 && destroy_count == 1;

    UnregisterClassW(WINDOW_CLASS_NAME, instance);
    if (!ok) {
        fprintf(stderr, "Win32 message dispatch assertions failed\n");
        return 6;
    }

    puts("WIN32_WINDOW_MESSAGE_PROBE_OK");
    return 0;
}
