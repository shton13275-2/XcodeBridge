#include <windows.h>
#include <cairo.h>
#include <cairo-win32.h>

#include <stdbool.h>
#include <stdio.h>

#if !defined(CAIRO_HAS_WIN32_SURFACE) || !CAIRO_HAS_WIN32_SURFACE
#error "The selected Cairo build does not advertise Win32 surface support"
#endif

static const wchar_t* WINDOW_CLASS_NAME = L"XcodeBridgeCairoHwndProbe";
static bool paint_ok = true;
static unsigned paint_count = 0;

static void report_cairo_failure(const char* operation, cairo_status_t status) {
    fprintf(stderr, "%s: %s\n", operation, cairo_status_to_string(status));
    paint_ok = false;
}

static LRESULT CALLBACK probe_window_proc(HWND window, UINT message,
                                           WPARAM wparam, LPARAM lparam) {
    (void)wparam;
    (void)lparam;

    if (message == WM_PAINT) {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window, &paint);
        if (dc == NULL) {
            fprintf(stderr, "BeginPaint failed: %lu\n", GetLastError());
            paint_ok = false;
            return 0;
        }

        RECT client;
        if (!GetClientRect(window, &client)) {
            fprintf(stderr, "GetClientRect failed: %lu\n", GetLastError());
            paint_ok = false;
        }

        cairo_surface_t* surface = cairo_win32_surface_create(dc);
        cairo_status_t status = cairo_surface_status(surface);
        if (status != CAIRO_STATUS_SUCCESS) {
            report_cairo_failure("cairo_win32_surface_create", status);
        } else {
            cairo_t* context = cairo_create(surface);
            status = cairo_status(context);
            if (status != CAIRO_STATUS_SUCCESS) {
                report_cairo_failure("cairo_create", status);
            } else {
                cairo_set_antialias(context, CAIRO_ANTIALIAS_NONE);
                cairo_set_operator(context, CAIRO_OPERATOR_SOURCE);
                cairo_set_source_rgb(context, 0.0, 0.0, 0.0);
                cairo_paint(context);

                cairo_set_source_rgb(context, 40.0 / 255.0,
                                     120.0 / 255.0, 200.0 / 255.0);
                cairo_rectangle(context, 8.0, 8.0, 24.0, 24.0);
                cairo_fill(context);

                cairo_translate(context, 40.0, 0.0);
                cairo_set_source_rgb(context, 30.0 / 255.0,
                                     180.0 / 255.0, 90.0 / 255.0);
                cairo_rectangle(context, 2.0, 40.0, 12.0, 12.0);
                cairo_fill(context);

                cairo_identity_matrix(context);
                cairo_set_source_rgb(context, 220.0 / 255.0,
                                     60.0 / 255.0, 40.0 / 255.0);
                cairo_set_line_width(context, 3.0);
                cairo_move_to(context, 8.0, 80.0);
                cairo_line_to(context, 88.0, 80.0);
                cairo_stroke(context);

                status = cairo_status(context);
                if (status != CAIRO_STATUS_SUCCESS) {
                    report_cairo_failure("Cairo drawing", status);
                }
            }

            cairo_destroy(context);
            cairo_surface_flush(surface);
            status = cairo_surface_status(surface);
            if (status != CAIRO_STATUS_SUCCESS) {
                report_cairo_failure("Cairo surface flush", status);
            }
        }

        cairo_surface_destroy(surface);
        EndPaint(window, &paint);
        ++paint_count;
        return 0;
    }

    if (message == WM_ERASEBKGND) {
        return 1;
    }

    if (message == WM_DESTROY) {
        return 0;
    }

    return DefWindowProcW(window, message, wparam, lparam);
}

static bool expect_color(HDC dc, int x, int y, COLORREF expected,
                         const char* label) {
    SetLastError(0);
    COLORREF actual = GetPixel(dc, x, y);
    if (actual == CLR_INVALID || actual != expected) {
        fprintf(stderr,
                "%s: expected COLORREF(0x%06lX), got COLORREF(0x%06lX), error=%lu\n",
                label, (unsigned long)expected, (unsigned long)actual,
                GetLastError());
        return false;
    }

    printf("%s=COLORREF(0x%06lX)\n", label, (unsigned long)actual);
    return true;
}

int main(void) {
    HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSEXW window_class = {0};
    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = probe_window_proc;
    window_class.hInstance = instance;
    window_class.lpszClassName = WINDOW_CLASS_NAME;
    window_class.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));

    if (RegisterClassExW(&window_class) == 0) {
        fprintf(stderr, "RegisterClassExW failed: %lu\n", GetLastError());
        return 1;
    }

    HWND window = CreateWindowExW(
        0, WINDOW_CLASS_NAME, L"XcodeBridge Cairo HWND probe",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        160, 160, NULL, NULL, instance, NULL);
    if (window == NULL) {
        fprintf(stderr, "CreateWindowExW failed: %lu\n", GetLastError());
        UnregisterClassW(WINDOW_CLASS_NAME, instance);
        return 2;
    }

    ShowWindow(window, SW_SHOWNORMAL);
    if (!IsWindowVisible(window)) {
        fprintf(stderr, "The test HWND is not visible after ShowWindow\n");
        DestroyWindow(window);
        UnregisterClassW(WINDOW_CLASS_NAME, instance);
        return 3;
    }

    UpdateWindow(window);
    if (!paint_ok || paint_count == 0) {
        fprintf(stderr, "WM_PAINT did not complete successfully\n");
        DestroyWindow(window);
        UnregisterClassW(WINDOW_CLASS_NAME, instance);
        return 4;
    }

    RECT client;
    if (!GetClientRect(window, &client) ||
        client.right < 96 || client.bottom < 96) {
        fprintf(stderr, "Unexpected client area dimensions\n");
        DestroyWindow(window);
        UnregisterClassW(WINDOW_CLASS_NAME, instance);
        return 5;
    }

    HDC read_dc = GetDC(window);
    if (read_dc == NULL) {
        fprintf(stderr, "GetDC for HWND readback failed: %lu\n", GetLastError());
        DestroyWindow(window);
        UnregisterClassW(WINDOW_CLASS_NAME, instance);
        return 6;
    }

    printf("CAIRO_VERSION=%s\n", cairo_version_string());
    puts("CAIRO_WIN32_SURFACE=visible-HWND-paint-DC");
    printf("HWND_VISIBLE=%s\n", IsWindowVisible(window) ? "true" : "false");
    printf("WM_PAINT_COUNT=%u\n", paint_count);

    bool ok = expect_color(read_dc, 16, 16, RGB(40, 120, 200),
                           "HWND_BITMAP_FILL") &&
              expect_color(read_dc, 46, 46, RGB(30, 180, 90),
                           "HWND_TRANSFORMED_FILL") &&
              expect_color(read_dc, 48, 80, RGB(220, 60, 40),
                           "HWND_STROKED_PATH");

    ReleaseDC(window, read_dc);
    DestroyWindow(window);
    UnregisterClassW(WINDOW_CLASS_NAME, instance);

    if (!ok) return 7;
    puts("CAIRO_WIN32_HWND_PROBE_OK");
    return 0;
}
