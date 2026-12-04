#include <windows.h>
#include <windowsx.h>
#include <cairo.h>
#include <cairo-win32.h>

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#if !defined(CAIRO_HAS_WIN32_SURFACE) || !CAIRO_HAS_WIN32_SURFACE
#error "Cairo must be built with Win32 surface support"
#endif

#define WINDOW_CLASS_NAME L"XcodeBridgeXB8IntegratedHost"
#define CLIENT_WIDTH 180
#define CLIENT_HEIGHT 140

typedef struct WindowState {
    const char *name;
    HWND hwnd;
    RECT logical_child;
    COLORREF background;
    COLORREF child_color;
    unsigned create_count;
    unsigned paint_count;
    unsigned focus_gain_count;
    unsigned focus_loss_count;
    unsigned mouse_down_count;
    unsigned logical_child_hit_count;
    unsigned close_count;
    unsigned destroy_count;
    bool paint_ok;
} WindowState;

static bool check(bool condition, const char *message) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        return false;
    }
    printf("PASS: %s\n", message);
    return true;
}

static void draw_window(HDC dc, WindowState *state) {
    cairo_surface_t *surface = cairo_win32_surface_create(dc);
    cairo_status_t status = cairo_surface_status(surface);
    if (status != CAIRO_STATUS_SUCCESS) {
        fprintf(stderr, "%s: cairo_win32_surface_create: %s\n",
                state->name, cairo_status_to_string(status));
        state->paint_ok = false;
        cairo_surface_destroy(surface);
        return;
    }

    cairo_t *context = cairo_create(surface);
    status = cairo_status(context);
    if (status != CAIRO_STATUS_SUCCESS) {
        fprintf(stderr, "%s: cairo_create: %s\n",
                state->name, cairo_status_to_string(status));
        state->paint_ok = false;
        cairo_destroy(context);
        cairo_surface_destroy(surface);
        return;
    }

    cairo_set_antialias(context, CAIRO_ANTIALIAS_NONE);
    cairo_set_operator(context, CAIRO_OPERATOR_SOURCE);

    cairo_set_source_rgb(context,
        GetRValue(state->background) / 255.0,
        GetGValue(state->background) / 255.0,
        GetBValue(state->background) / 255.0);
    cairo_paint(context);

    cairo_set_source_rgb(context,
        GetRValue(state->child_color) / 255.0,
        GetGValue(state->child_color) / 255.0,
        GetBValue(state->child_color) / 255.0);
    cairo_rectangle(context,
        (double)state->logical_child.left,
        (double)state->logical_child.top,
        (double)(state->logical_child.right - state->logical_child.left),
        (double)(state->logical_child.bottom - state->logical_child.top));
    cairo_fill(context);

    status = cairo_status(context);
    if (status != CAIRO_STATUS_SUCCESS) {
        fprintf(stderr, "%s: Cairo drawing: %s\n",
                state->name, cairo_status_to_string(status));
        state->paint_ok = false;
    }

    cairo_destroy(context);
    cairo_surface_flush(surface);
    status = cairo_surface_status(surface);
    if (status != CAIRO_STATUS_SUCCESS) {
        fprintf(stderr, "%s: Cairo surface flush: %s\n",
                state->name, cairo_status_to_string(status));
        state->paint_ok = false;
    }
    cairo_surface_destroy(surface);
}

static LRESULT CALLBACK integrated_window_proc(
    HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    WindowState *state =
        (WindowState *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    if (message == WM_NCCREATE) {
        const CREATESTRUCTW *create = (const CREATESTRUCTW *)lparam;
        state = (WindowState *)create->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)state);
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }

    if (state == NULL) {
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }

    switch (message) {
    case WM_CREATE:
        ++state->create_count;
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(hwnd, &paint);
        if (dc != NULL) {
            draw_window(dc, state);
            EndPaint(hwnd, &paint);
            ++state->paint_count;
        } else {
            state->paint_ok = false;
        }
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_SETFOCUS:
        ++state->focus_gain_count;
        return 0;

    case WM_KILLFOCUS:
        ++state->focus_loss_count;
        return 0;

    case WM_LBUTTONDOWN: {
        POINT point = {GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
        ++state->mouse_down_count;
        if (PtInRect(&state->logical_child, point)) {
            ++state->logical_child_hit_count;
        }
        return 0;
    }

    case WM_CLOSE:
        ++state->close_count;
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        ++state->destroy_count;
        return 0;

    default:
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }
}

static bool create_window(
    HINSTANCE instance, WindowState *state, const wchar_t *title, int x) {
    state->hwnd = CreateWindowExW(
        0, WINDOW_CLASS_NAME, title, WS_OVERLAPPEDWINDOW,
        x, 100, 260, 220, NULL, NULL, instance, state);
    if (state->hwnd == NULL) {
        fprintf(stderr, "%s: CreateWindowExW failed: %lu\n",
                state->name, GetLastError());
        return false;
    }
    return true;
}

static bool pixel_matches(
    HWND hwnd, int x, int y, COLORREF expected, const char *label) {
    HDC dc = GetDC(hwnd);
    if (dc == NULL) {
        fprintf(stderr, "%s: GetDC failed: %lu\n", label, GetLastError());
        return false;
    }
    const COLORREF actual = GetPixel(dc, x, y);
    ReleaseDC(hwnd, dc);
    if (actual == CLR_INVALID || actual != expected) {
        fprintf(stderr, "%s: expected 0x%06lX, got 0x%06lX\n",
                label, (unsigned long)expected, (unsigned long)actual);
        return false;
    }
    printf("%s=0x%06lX\n", label, (unsigned long)actual);
    return true;
}

int main(void) {
    HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSEXW window_class;
    WindowState first;
    WindowState second;
    bool ok = true;

    memset(&window_class, 0, sizeof(window_class));
    memset(&first, 0, sizeof(first));
    memset(&second, 0, sizeof(second));

    first.name = "window-1";
    first.logical_child = (RECT){20, 20, 80, 60};
    first.background = RGB(40, 120, 200);
    first.child_color = RGB(220, 60, 40);
    first.paint_ok = true;

    second.name = "window-2";
    second.logical_child = (RECT){20, 20, 80, 60};
    second.background = RGB(30, 180, 90);
    second.child_color = RGB(220, 180, 40);
    second.paint_ok = true;

    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = integrated_window_proc;
    window_class.hInstance = instance;
    window_class.lpszClassName = WINDOW_CLASS_NAME;
    window_class.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));

    if (RegisterClassExW(&window_class) == 0) {
        fprintf(stderr, "RegisterClassExW failed: %lu\n", GetLastError());
        return 1;
    }

    if (!create_window(instance, &first,
                       L"XcodeBridge integrated host window 1", 100) ||
        !create_window(instance, &second,
                       L"XcodeBridge integrated host window 2", 420)) {
        ok = false;
        goto cleanup;
    }

    ok &= check(first.create_count == 1 && second.create_count == 1,
                "both host windows were created");

    ShowWindow(first.hwnd, SW_SHOWNORMAL);
    ShowWindow(second.hwnd, SW_SHOWNORMAL);
    UpdateWindow(first.hwnd);
    UpdateWindow(second.hwnd);

    ok &= check(IsWindowVisible(first.hwnd) && IsWindowVisible(second.hwnd),
                "both top-level HWNDs became visible");
    ok &= check(first.paint_ok && second.paint_ok &&
                first.paint_count > 0 && second.paint_count > 0,
                "Cairo completed WM_PAINT on both windows");

    ok &= check(pixel_matches(first.hwnd, 5, 5, first.background,
                              "WINDOW_1_BACKGROUND") &&
                pixel_matches(first.hwnd, 30, 30, first.child_color,
                              "WINDOW_1_LOGICAL_CHILD") &&
                pixel_matches(second.hwnd, 5, 5, second.background,
                              "WINDOW_2_BACKGROUND") &&
                pixel_matches(second.hwnd, 30, 30, second.child_color,
                              "WINDOW_2_LOGICAL_CHILD"),
                "both windows rendered distinct background and child regions");

    (void)SetFocus(first.hwnd);
    ok &= check(GetFocus() == first.hwnd,
                "first host window received focus");
    (void)SetFocus(second.hwnd);
    ok &= check(GetFocus() == second.hwnd,
                "focus moved to the second host window");

    (void)SendMessageW(first.hwnd, WM_LBUTTONDOWN, MK_LBUTTON,
                       MAKELPARAM(30, 30));
    (void)SendMessageW(second.hwnd, WM_LBUTTONDOWN, MK_LBUTTON,
                       MAKELPARAM(30, 30));
    (void)SendMessageW(second.hwnd, WM_LBUTTONDOWN, MK_LBUTTON,
                       MAKELPARAM(120, 100));

    ok &= check(first.mouse_down_count == 1 &&
                first.logical_child_hit_count == 1 &&
                second.mouse_down_count == 2 &&
                second.logical_child_hit_count == 1,
                "window input reached the correct logical child region");

    ok &= check(first.focus_gain_count > 0 && second.focus_gain_count > 0,
                "both windows observed focus gain");
    ok &= check(first.focus_loss_count > 0,
                "first window observed focus loss after focus transfer");

    (void)SendMessageW(first.hwnd, WM_CLOSE, 0, 0);
    (void)SendMessageW(second.hwnd, WM_CLOSE, 0, 0);
    ok &= check(first.close_count == 1 && second.close_count == 1 &&
                first.destroy_count == 1 && second.destroy_count == 1 &&
                !IsWindow(first.hwnd) && !IsWindow(second.hwnd),
                "both integrated host windows closed and were destroyed");

    printf("WINDOW_1 paint=%u focus_gain=%u focus_loss=%u mouse=%u child_hit=%u\n",
           first.paint_count, first.focus_gain_count, first.focus_loss_count,
           first.mouse_down_count, first.logical_child_hit_count);
    printf("WINDOW_2 paint=%u focus_gain=%u focus_loss=%u mouse=%u child_hit=%u\n",
           second.paint_count, second.focus_gain_count, second.focus_loss_count,
           second.mouse_down_count, second.logical_child_hit_count);

cleanup:
    if (first.hwnd != NULL && IsWindow(first.hwnd)) DestroyWindow(first.hwnd);
    if (second.hwnd != NULL && IsWindow(second.hwnd)) DestroyWindow(second.hwnd);
    UnregisterClassW(WINDOW_CLASS_NAME, instance);

    if (!ok) return 2;
    puts("XB8_HOST_UI_INTEGRATION_OK");
    return 0;
}
