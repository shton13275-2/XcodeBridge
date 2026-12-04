#include <windows.h>
#include <cairo.h>
#include <cairo-win32.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#if !defined(CAIRO_HAS_WIN32_SURFACE) || !CAIRO_HAS_WIN32_SURFACE
#error "Cairo must be built with Win32 surface support"
#endif

#define CLASS_NAME L"XcodeBridgeXB8LifecycleHost"
#define MAX_CHILDREN 4

typedef struct Rect { int x, y, width, height; } Rect;
typedef struct View {
    const char *name;
    Rect frame;
    COLORREF color;
    struct View *children[MAX_CHILDREN];
    size_t child_count;
    bool hidden;
} View;
typedef struct Host {
    HWND hwnd;
    View *root;
    bool paint_ok;
    bool paint_region_valid;
    Rect last_paint;
    unsigned paint_count;
} Host;

static bool check(bool condition, const char *message) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        return false;
    }
    printf("PASS: %s\n", message);
    return true;
}

static bool rect_valid(Rect r) { return r.width > 0 && r.height > 0; }

static bool rect_contains(Rect r, int x, int y) {
    return rect_valid(r) && x >= r.x && y >= r.y &&
           x < r.x + r.width && y < r.y + r.height;
}

static bool attach_child(View *parent, View *child) {
    size_t i;
    if (parent == NULL || child == NULL ||
        parent->child_count >= MAX_CHILDREN) return false;
    for (i = 0; i < parent->child_count; ++i)
        if (parent->children[i] == child) return false;
    parent->children[parent->child_count++] = child;
    return true;
}

static bool detach_child(View *parent, View *child) {
    size_t i;
    if (parent == NULL || child == NULL) return false;
    for (i = 0; i < parent->child_count; ++i) {
        if (parent->children[i] == child) {
            size_t j;
            for (j = i + 1; j < parent->child_count; ++j)
                parent->children[j - 1] = parent->children[j];
            parent->children[--parent->child_count] = NULL;
            return true;
        }
    }
    return false;
}

/* Frames are parent-local; hidden or detached views are not traversed. */
static void draw_tree(cairo_t *cr, View *view) {
    size_t i;
    if (view == NULL || view->hidden) return;
    cairo_save(cr);
    cairo_translate(cr, view->frame.x, view->frame.y);
    cairo_rectangle(cr, 0, 0, view->frame.width, view->frame.height);
    cairo_clip(cr);
    cairo_set_source_rgb(cr, GetRValue(view->color) / 255.0,
        GetGValue(view->color) / 255.0, GetBValue(view->color) / 255.0);
    cairo_paint(cr);
    for (i = 0; i < view->child_count; ++i)
        draw_tree(cr, view->children[i]);
    cairo_restore(cr);
}

static View *hit_test(View *view, int x, int y) {
    size_t i;
    if (view == NULL || view->hidden ||
        !rect_contains((Rect){0, 0, view->frame.width, view->frame.height}, x, y))
        return NULL;
    for (i = view->child_count; i > 0; --i) {
        View *child = view->children[i - 1];
        View *hit = hit_test(child, x - child->frame.x, y - child->frame.y);
        if (hit != NULL) return hit;
    }
    return view;
}

static void paint_host(HWND hwnd, Host *host) {
    PAINTSTRUCT paint;
    HDC dc = BeginPaint(hwnd, &paint);
    cairo_surface_t *surface;
    cairo_t *cr;
    RECT client;
    if (dc == NULL) { host->paint_ok = false; return; }
    surface = cairo_win32_surface_create(dc);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        host->paint_ok = false;
        cairo_surface_destroy(surface);
        EndPaint(hwnd, &paint);
        return;
    }
    cr = cairo_create(surface);
    cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    host->last_paint = (Rect){paint.rcPaint.left, paint.rcPaint.top,
        paint.rcPaint.right - paint.rcPaint.left,
        paint.rcPaint.bottom - paint.rcPaint.top};
    if (!GetClientRect(hwnd, &client) || !rect_valid(host->last_paint) ||
        paint.rcPaint.left < client.left || paint.rcPaint.top < client.top ||
        paint.rcPaint.right > client.right || paint.rcPaint.bottom > client.bottom) {
        host->paint_region_valid = false;
        host->paint_ok = false;
    } else {
        host->paint_region_valid = true;
        cairo_rectangle(cr, paint.rcPaint.left, paint.rcPaint.top,
            host->last_paint.width, host->last_paint.height);
        cairo_clip(cr);
        draw_tree(cr, host->root);
    }
    if (cairo_status(cr) != CAIRO_STATUS_SUCCESS) host->paint_ok = false;
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS)
        host->paint_ok = false;
    cairo_surface_destroy(surface);
    EndPaint(hwnd, &paint);
    ++host->paint_count;
}

static LRESULT CALLBACK host_proc(HWND hwnd, UINT message,
                                  WPARAM wparam, LPARAM lparam) {
    (void)wparam;
    Host *host = (Host *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (message == WM_NCCREATE) {
        CREATESTRUCTW *create = (CREATESTRUCTW *)lparam;
        host = (Host *)create->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)host);
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }
    if (host == NULL) return DefWindowProcW(hwnd, message, wparam, lparam);
    if (message == WM_PAINT) { paint_host(hwnd, host); return 0; }
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_CLOSE) { DestroyWindow(hwnd); return 0; }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

static bool repaint(HWND hwnd, RECT region) {
    if (!InvalidateRect(hwnd, &region, FALSE)) return false;
    UpdateWindow(hwnd);
    return true;
}

static bool pixel_matches(HWND hwnd, int x, int y, COLORREF expected,
                          const char *label) {
    HDC dc = GetDC(hwnd);
    COLORREF actual;
    if (dc == NULL) return false;
    actual = GetPixel(dc, x, y);
    ReleaseDC(hwnd, dc);
    if (actual != expected) {
        fprintf(stderr, "%s: expected 0x%06lX got 0x%06lX\n",
            label, (unsigned long)expected, (unsigned long)actual);
        return false;
    }
    printf("%s=0x%06lX\n", label, (unsigned long)actual);
    return true;
}

static bool set_pixel(HWND hwnd, int x, int y, COLORREF color) {
    HDC dc = GetDC(hwnd);
    COLORREF result;
    if (dc == NULL) return false;
    result = SetPixel(dc, x, y, color);
    ReleaseDC(hwnd, dc);
    return result != CLR_INVALID;
}

int main(void) {
    HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSEXW wc;
    Host host;
    View root, parent, child;
    bool ok = true;
    const COLORREF root_color = RGB(20, 30, 40);
    const COLORREF parent_color = RGB(60, 70, 80);
    const COLORREF child_color = RGB(200, 80, 40);
    const COLORREF sentinel = RGB(1, 2, 3);
    const RECT old_region = {30, 30, 70, 60};
    const RECT moved_region = {30, 30, 130, 90};

    memset(&wc, 0, sizeof(wc));
    memset(&host, 0, sizeof(host));
    memset(&root, 0, sizeof(root));
    memset(&parent, 0, sizeof(parent));
    memset(&child, 0, sizeof(child));

    root.name = "root"; root.frame = (Rect){0, 0, 220, 160};
    root.color = root_color;
    parent.name = "parent"; parent.frame = (Rect){10, 10, 140, 100};
    parent.color = parent_color;
    child.name = "child"; child.frame = (Rect){20, 20, 40, 30};
    child.color = child_color;

    ok &= check(attach_child(&root, &parent) && attach_child(&parent, &child),
        "constructs root, parent, and attached child views");
    host.root = &root;
    host.paint_ok = true;

    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = host_proc;
    wc.hInstance = instance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
    if (RegisterClassExW(&wc) == 0) {
        fprintf(stderr, "RegisterClassExW failed: %lu\n", GetLastError());
        return 1;
    }
    host.hwnd = CreateWindowExW(0, CLASS_NAME, L"XB8 view lifecycle host",
        WS_OVERLAPPEDWINDOW, 100, 100, 360, 260, NULL, NULL, instance, &host);
    if (host.hwnd == NULL) {
        fprintf(stderr, "CreateWindowExW failed: %lu\n", GetLastError());
        return 1;
    }
    ShowWindow(host.hwnd, SW_SHOWNORMAL);
    UpdateWindow(host.hwnd);

    ok &= check(host.paint_ok && host.paint_count > 0,
        "initial tree is painted through the Win32/Cairo host");
    ok &= check(pixel_matches(host.hwnd, 35, 35, child_color,
                              "INITIAL_CHILD_PIXEL") &&
                hit_test(&root, 35, 35) == &child,
        "visible attached child is drawn and receives hit testing");
    ok &= check(set_pixel(host.hwnd, 210, 150, sentinel),
        "writes a sentinel outside all lifecycle update regions");

    child.hidden = true;
    ok &= check(repaint(host.hwnd, old_region),
        "invalidates the old child bounds after hiding");
    ok &= check(pixel_matches(host.hwnd, 35, 35, parent_color,
                              "HIDDEN_CHILD_PARENT_PIXEL") &&
                hit_test(&root, 35, 35) == &parent,
        "hidden child is neither drawn nor hit-tested");

    child.hidden = false;
    ok &= check(repaint(host.hwnd, old_region),
        "invalidates the old child bounds after showing");
    ok &= check(pixel_matches(host.hwnd, 35, 35, child_color,
                              "SHOWN_CHILD_PIXEL") &&
                hit_test(&root, 35, 35) == &child,
        "shown child is drawn and restored to hit testing");

    ok &= check(detach_child(&parent, &child) && parent.child_count == 0,
        "detaches child and removes it from the parent's traversal list");
    ok &= check(repaint(host.hwnd, old_region),
        "invalidates the old child bounds after detaching");
    ok &= check(pixel_matches(host.hwnd, 35, 35, parent_color,
                              "DETACHED_CHILD_PARENT_PIXEL") &&
                hit_test(&root, 35, 35) == &parent,
        "detached child is neither drawn nor hit-tested");

    child.frame = (Rect){80, 50, 40, 30};
    ok &= check(attach_child(&parent, &child),
        "reattaches the child at a new parent-local frame");
    ok &= check(repaint(host.hwnd, moved_region),
        "invalidates the combined old and new child bounds");
    ok &= check(pixel_matches(host.hwnd, 35, 35, parent_color,
                              "MOVED_CHILD_OLD_PIXEL") &&
                pixel_matches(host.hwnd, 95, 65, child_color,
                              "MOVED_CHILD_NEW_PIXEL"),
        "repositioning clears the old location and paints the new location");
    ok &= check(hit_test(&root, 35, 35) == &parent &&
                hit_test(&root, 95, 65) == &child,
        "hit testing follows the moved child and rejects its old location");
    ok &= check(pixel_matches(host.hwnd, 210, 150, sentinel,
                              "LIFECYCLE_OUTSIDE_UPDATE_SENTINEL") &&
                host.paint_ok && host.paint_region_valid,
        "partial lifecycle redraw preserves pixels outside update regions");

    SendMessageW(host.hwnd, WM_CLOSE, 0, 0);
    ok &= check(!IsWindow(host.hwnd), "lifecycle host closes cleanly");
    UnregisterClassW(CLASS_NAME, instance);

    if (!ok) return 1;
    puts("XB8_VIEW_LIFECYCLE_INVALIDATION_OK");
    return 0;
}
