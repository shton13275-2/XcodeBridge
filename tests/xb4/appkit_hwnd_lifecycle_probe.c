#include <windows.h>

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define WINDOW_CLASS_NAME L"XcodeBridgeHwndLifecycleProbe"

typedef struct WindowObservation {
    const char *name;
    HWND hwnd;
    unsigned create_count;
    unsigned show_count;
    unsigned hide_count;
    unsigned move_count;
    unsigned size_count;
    unsigned focus_gain_count;
    unsigned focus_loss_count;
    unsigned paint_count;
    unsigned close_count;
    unsigned destroy_count;
    unsigned long create_order;
    unsigned long first_show_order;
    unsigned long first_paint_order;
    unsigned long close_order;
    unsigned long destroy_order;
} WindowObservation;

static unsigned long event_sequence = 0;

static unsigned long next_event_order(void) {
    return ++event_sequence;
}

static LRESULT CALLBACK lifecycle_window_proc(HWND hwnd, UINT message,
                                               WPARAM wparam, LPARAM lparam) {
    WindowObservation *observation =
        (WindowObservation *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    if (message == WM_NCCREATE) {
        const CREATESTRUCTW *create = (const CREATESTRUCTW *)lparam;
        observation = (WindowObservation *)create->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)observation);
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }

    if (observation == NULL) {
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }

    switch (message) {
    case WM_CREATE:
        ++observation->create_count;
        observation->create_order = next_event_order();
        return 0;

    case WM_SHOWWINDOW:
        if (wparam != 0) {
            ++observation->show_count;
            if (observation->first_show_order == 0) {
                observation->first_show_order = next_event_order();
            } else {
                (void)next_event_order();
            }
        } else {
            ++observation->hide_count;
            (void)next_event_order();
        }
        return 0;

    case WM_MOVE:
        ++observation->move_count;
        (void)next_event_order();
        return 0;

    case WM_SIZE:
        ++observation->size_count;
        (void)next_event_order();
        return 0;

    case WM_SETFOCUS:
        ++observation->focus_gain_count;
        (void)next_event_order();
        return 0;

    case WM_KILLFOCUS:
        ++observation->focus_loss_count;
        (void)next_event_order();
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(hwnd, &paint);
        if (dc == NULL) {
            return 0;
        }
        (void)FillRect(dc, &paint.rcPaint, GetSysColorBrush(COLOR_WINDOW));
        EndPaint(hwnd, &paint);
        ++observation->paint_count;
        if (observation->first_paint_order == 0) {
            observation->first_paint_order = next_event_order();
        } else {
            (void)next_event_order();
        }
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_CLOSE:
        ++observation->close_count;
        observation->close_order = next_event_order();
        if (!DestroyWindow(hwnd)) {
            fprintf(stderr, "%s: DestroyWindow failed: %lu\n",
                    observation->name, GetLastError());
        }
        return 0;

    case WM_DESTROY:
        ++observation->destroy_count;
        observation->destroy_order = next_event_order();
        return 0;

    default:
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }
}

static bool check(bool condition, const char *message) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        return false;
    }
    printf("PASS: %s\n", message);
    return true;
}

static bool create_probe_window(HINSTANCE instance,
                                WindowObservation *observation,
                                const wchar_t *title,
                                int x, int y) {
    observation->hwnd = CreateWindowExW(
        0, WINDOW_CLASS_NAME, title, WS_OVERLAPPEDWINDOW,
        x, y, 360, 240, NULL, NULL, instance, observation);
    if (observation->hwnd == NULL) {
        fprintf(stderr, "%s: CreateWindowExW failed: %lu\n",
                observation->name, GetLastError());
        return false;
    }
    return true;
}

static bool show_probe_window(WindowObservation *observation) {
    ShowWindow(observation->hwnd, SW_SHOWNOACTIVATE);
    return IsWindowVisible(observation->hwnd) != FALSE;
}

static bool focus_probe_window(WindowObservation *observation) {
    SetLastError(ERROR_SUCCESS);
    (void)SetFocus(observation->hwnd);
    return GetFocus() == observation->hwnd;
}

static bool move_resize_probe_window(WindowObservation *observation,
                                     int x, int y, int width, int height) {
    return MoveWindow(observation->hwnd, x, y, width, height, TRUE) != FALSE;
}

static void close_probe_window(WindowObservation *observation) {
    if (observation->hwnd != NULL && IsWindow(observation->hwnd)) {
        (void)SendMessageW(observation->hwnd, WM_CLOSE, 0, 0);
    }
}

int main(void) {
    HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSEXW window_class;
    WindowObservation first;
    WindowObservation second;
    bool ok = true;

    memset(&window_class, 0, sizeof(window_class));
    memset(&first, 0, sizeof(first));
    memset(&second, 0, sizeof(second));
    first.name = "window-1";
    second.name = "window-2";

    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = lifecycle_window_proc;
    window_class.hInstance = instance;
    window_class.lpszClassName = WINDOW_CLASS_NAME;
    window_class.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));

    if (RegisterClassExW(&window_class) == 0) {
        fprintf(stderr, "RegisterClassExW failed: %lu\n", GetLastError());
        return 1;
    }

    if (!create_probe_window(instance, &first,
                             L"XcodeBridge lifecycle window 1", 80, 80) ||
        !create_probe_window(instance, &second,
                             L"XcodeBridge lifecycle window 2", 480, 80)) {
        ok = false;
        goto cleanup;
    }

    ok &= check(first.create_count == 1 && second.create_count == 1,
                "both top-level HWNDs received exactly one WM_CREATE");

    ok &= check(show_probe_window(&first) && show_probe_window(&second),
                "both top-level HWNDs became visible");

    ok &= check(move_resize_probe_window(&first, 100, 120, 420, 280) &&
                move_resize_probe_window(&second, 560, 140, 400, 260),
                "both top-level HWNDs accepted move and resize operations");

    ok &= check(focus_probe_window(&first),
                "window 1 became the thread's focused HWND");
    ok &= check(focus_probe_window(&second),
                "focus moved from window 1 to window 2");
    ok &= check(focus_probe_window(&first),
                "focus moved back from window 2 to window 1");

    InvalidateRect(first.hwnd, NULL, TRUE);
    InvalidateRect(second.hwnd, NULL, TRUE);
    UpdateWindow(first.hwnd);
    UpdateWindow(second.hwnd);

    ok &= check(first.paint_count > 0 && second.paint_count > 0,
                "both visible HWNDs processed WM_PAINT");

    ShowWindow(second.hwnd, SW_HIDE);
    ok &= check(!IsWindowVisible(second.hwnd),
                "window 2 became hidden");
    ok &= check(show_probe_window(&second),
                "window 2 became visible again");

    close_probe_window(&first);
    close_probe_window(&second);

    ok &= check(first.close_count == 1 && second.close_count == 1,
                "both HWNDs received exactly one WM_CLOSE");
    ok &= check(first.destroy_count == 1 && second.destroy_count == 1 &&
                !IsWindow(first.hwnd) && !IsWindow(second.hwnd),
                "both HWNDs received WM_DESTROY and were destroyed");

    ok &= check(first.first_show_order > first.create_order &&
                first.first_paint_order > first.first_show_order &&
                first.close_order > first.first_paint_order &&
                first.destroy_order > first.close_order,
                "window 1 lifecycle observations followed create/show/paint/close/destroy order");
    ok &= check(second.first_show_order > second.create_order &&
                second.first_paint_order > second.first_show_order &&
                second.close_order > second.first_paint_order &&
                second.destroy_order > second.close_order,
                "window 2 lifecycle observations followed create/show/paint/close/destroy order");

    ok &= check(first.move_count > 0 && first.size_count > 0 &&
                second.move_count > 0 && second.size_count > 0,
                "both HWNDs emitted move and size notifications");
    ok &= check(first.focus_gain_count > 0 && first.focus_loss_count > 0 &&
                second.focus_gain_count > 0 && second.focus_loss_count > 0,
                "both HWNDs emitted focus gain and loss notifications");
    ok &= check(second.hide_count > 0 && second.show_count >= 2,
                "window 2 emitted hide and subsequent show notifications");

    printf("WINDOW_1 create=%u show=%u hide=%u move=%u size=%u "
           "focus_gain=%u focus_loss=%u paint=%u close=%u destroy=%u\n",
           first.create_count, first.show_count, first.hide_count,
           first.move_count, first.size_count, first.focus_gain_count,
           first.focus_loss_count, first.paint_count, first.close_count,
           first.destroy_count);
    printf("WINDOW_2 create=%u show=%u hide=%u move=%u size=%u "
           "focus_gain=%u focus_loss=%u paint=%u close=%u destroy=%u\n",
           second.create_count, second.show_count, second.hide_count,
           second.move_count, second.size_count, second.focus_gain_count,
           second.focus_loss_count, second.paint_count, second.close_count,
           second.destroy_count);

cleanup:
    close_probe_window(&first);
    close_probe_window(&second);
    UnregisterClassW(WINDOW_CLASS_NAME, instance);

    if (!ok) {
        return 2;
    }
    puts("XB4_HWND_LIFECYCLE_PROBE_OK");
    return 0;
}
