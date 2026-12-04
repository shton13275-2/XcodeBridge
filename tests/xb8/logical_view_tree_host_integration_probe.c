#include <windows.h>
#include <windowsx.h>
#include <cairo.h>
#include <cairo-win32.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#if !defined(CAIRO_HAS_WIN32_SURFACE) || !CAIRO_HAS_WIN32_SURFACE
#error "Cairo must be built with Win32 surface support"
#endif

#define CLASS_NAME L"XcodeBridgeXB8LogicalTreeHost"
#define MAX_CHILDREN 8
#define MAX_DELIVERIES 16

typedef struct Rect { int x, y, width, height; } Rect;
typedef enum EventType { EVENT_POINTER_DOWN, EVENT_KEY_DOWN } EventType;
typedef enum Decision { PASS, HANDLE_CONTINUE, HANDLE_STOP } Decision;

typedef struct ViewNode {
    const char *name;
    Rect frame;
    struct ViewNode *parent;
    struct ViewNode *children[MAX_CHILDREN];
    size_t child_count;
    bool hidden;
    bool focusable;
    bool pointer_handler;
    bool keyboard_handler;
    Decision pointer_decision;
    Decision keyboard_decision;
    COLORREF color;
    bool dirty;
    Rect dirty_rect;
    unsigned focus_gained;
    unsigned focus_lost;
} ViewNode;

typedef struct EventResult {
    ViewNode *target;
    const char *delivered[MAX_DELIVERIES];
    size_t count;
    bool stopped;
} EventResult;

typedef struct HostState {
    HWND hwnd;
    ViewNode *root;
    ViewNode *panel;
    ViewNode *button_a;
    ViewNode *hidden_button;
    ViewNode *button_b;
    ViewNode *focused;
    ViewNode *focus_order[3];
    size_t focus_order_count;
    EventResult last_pointer;
    EventResult last_keyboard;
    unsigned paint_count;
    unsigned resize_count;
    Rect last_paint_rect;
    bool paint_region_valid;
    bool paint_ok;
} HostState;

static bool check(bool condition, const char *message) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        return false;
    }
    printf("PASS: %s\n", message);
    return true;
}

static bool rect_valid(Rect r) {
    return r.width > 0 && r.height > 0;
}

static bool rect_contains(Rect r, int x, int y) {
    return rect_valid(r) && x >= r.x && y >= r.y &&
           x < r.x + r.width && y < r.y + r.height;
}

static Rect rect_union(Rect a, Rect b) {
    int left, top, right, bottom;
    if (!rect_valid(a)) return b;
    if (!rect_valid(b)) return a;
    left = a.x < b.x ? a.x : b.x;
    top = a.y < b.y ? a.y : b.y;
    right = a.x + a.width > b.x + b.width
        ? a.x + a.width : b.x + b.width;
    bottom = a.y + a.height > b.y + b.height
        ? a.y + a.height : b.y + b.height;
    return (Rect){left, top, right - left, bottom - top};
}

static bool attach_child(ViewNode *parent, ViewNode *child) {
    size_t i;
    const ViewNode *ancestor;
    if (parent == NULL || child == NULL || parent == child ||
        child->parent != NULL || parent->child_count >= MAX_CHILDREN)
        return false;
    for (ancestor = parent; ancestor != NULL; ancestor = ancestor->parent)
        if (ancestor == child) return false;
    for (i = 0; i < parent->child_count; ++i)
        if (parent->children[i] == child) return false;
    parent->children[parent->child_count++] = child;
    child->parent = parent;
    return true;
}

static bool invalidate_view(ViewNode *node, Rect local_rect) {
    ViewNode *current;
    Rect translated;
    if (node == NULL || !rect_valid(local_rect)) return false;
    translated = local_rect;
    current = node;
    while (current != NULL) {
        Rect bounds = {0, 0, current->frame.width, current->frame.height};
        int left = translated.x > bounds.x ? translated.x : bounds.x;
        int top = translated.y > bounds.y ? translated.y : bounds.y;
        int right_a = translated.x + translated.width;
        int right_b = bounds.x + bounds.width;
        int bottom_a = translated.y + translated.height;
        int bottom_b = bounds.y + bounds.height;
        int right = right_a < right_b ? right_a : right_b;
        int bottom = bottom_a < bottom_b ? bottom_a : bottom_b;
        Rect clipped = {left, top, right - left, bottom - top};
        if (!rect_valid(clipped)) return false;
        current->dirty_rect = current->dirty
            ? rect_union(current->dirty_rect, clipped) : clipped;
        current->dirty = true;
        if (current->parent != NULL) {
            translated.x += current->frame.x;
            translated.y += current->frame.y;
        }
        current = current->parent;
    }
    return true;
}

static ViewNode *hit_test(ViewNode *node, int local_x, int local_y) {
    size_t i;
    if (node == NULL || node->hidden ||
        !rect_contains((Rect){0, 0, node->frame.width, node->frame.height},
                       local_x, local_y)) return NULL;
    for (i = node->child_count; i > 0; --i) {
        ViewNode *child = node->children[i - 1];
        ViewNode *hit = hit_test(child, local_x - child->frame.x,
                                 local_y - child->frame.y);
        if (hit != NULL) return hit;
    }
    return node;
}

static bool append_delivery(EventResult *result, ViewNode *node) {
    if (result->count >= MAX_DELIVERIES) return false;
    result->delivered[result->count++] = node->name;
    return true;
}

static bool dispatch_event(ViewNode *root, ViewNode *focused,
                           EventType type, int x, int y,
                           EventResult *result) {
    ViewNode *target;
    ViewNode *current;
    bool handled = false;
    if (root == NULL || result == NULL) return false;
    memset(result, 0, sizeof(*result));
    target = type == EVENT_POINTER_DOWN ? hit_test(root, x, y) : focused;
    result->target = target;
    if (target == NULL) return false;
    for (current = target; current != NULL; current = current->parent) {
        Decision decision = type == EVENT_POINTER_DOWN
            ? current->pointer_decision : current->keyboard_decision;
        bool has_handler = type == EVENT_POINTER_DOWN
            ? current->pointer_handler : current->keyboard_handler;
        if (has_handler && decision != PASS) {
            if (!append_delivery(result, current)) return false;
            handled = true;
        }
        if (decision == HANDLE_STOP) {
            result->stopped = true;
            break;
        }
        if (current == root) break;
    }
    return handled;
}

static bool set_focus(HostState *host, ViewNode *next) {
    if (next != NULL && (next->hidden || !next->focusable)) return false;
    if (host->focused == next) return true;
    if (host->focused != NULL) ++host->focused->focus_lost;
    host->focused = next;
    if (next != NULL) ++next->focus_gained;
    return true;
}

static bool move_focus_forward(HostState *host) {
    size_t current = host->focus_order_count;
    size_t i;
    for (i = 0; i < host->focus_order_count; ++i) {
        if (host->focus_order[i] == host->focused) {
            current = i;
            break;
        }
    }
    for (i = 1; i <= host->focus_order_count; ++i) {
        size_t index = current == host->focus_order_count
            ? (i - 1) % host->focus_order_count
            : (current + i) % host->focus_order_count;
        ViewNode *candidate = host->focus_order[index];
        if (candidate != NULL && candidate->focusable && !candidate->hidden)
            return set_focus(host, candidate);
    }
    return set_focus(host, NULL);
}

static void clear_dirty(ViewNode *node) {
    size_t i;
    if (node == NULL) return;
    node->dirty = false;
    node->dirty_rect = (Rect){0, 0, 0, 0};
    for (i = 0; i < node->child_count; ++i)
        clear_dirty(node->children[i]);
}

static bool layout_host(HostState *host, int width, int height) {
    if (host == NULL || host->root == NULL || host->panel == NULL ||
        host->button_a == NULL || host->hidden_button == NULL ||
        host->button_b == NULL || width < 120 || height < 100)
        return false;

    host->root->frame = (Rect){0, 0, width, height};
    host->panel->frame = (Rect){20, 20, width - 40, height - 40};
    host->button_a->frame = (Rect){10, 10, 40, 30};
    host->hidden_button->frame =
        (Rect){10, host->panel->frame.height - 35, 40, 25};
    host->button_b->frame =
        (Rect){host->panel->frame.width - 50, 10, 40, 30};
    ++host->resize_count;
    (void)invalidate_view(host->root, (Rect){0, 0, width, height});
    return true;
}

static bool resize_client(HWND hwnd, int width, int height) {
    RECT outer = {0, 0, width, height};
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    LONG_PTR ex_style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if (!AdjustWindowRectEx(&outer, (DWORD)style, FALSE, (DWORD)ex_style))
        return false;
    return SetWindowPos(hwnd, NULL, 100, 100,
        outer.right - outer.left, outer.bottom - outer.top,
        SWP_NOZORDER | SWP_NOACTIVATE) != FALSE;
}

static void draw_tree(cairo_t *cr, ViewNode *node) {
    size_t i;
    if (node == NULL || node->hidden) return;
    cairo_save(cr);
    cairo_translate(cr, node->frame.x, node->frame.y);
    cairo_rectangle(cr, 0, 0, node->frame.width, node->frame.height);
    cairo_clip(cr);
    cairo_set_source_rgb(cr,
        GetRValue(node->color) / 255.0,
        GetGValue(node->color) / 255.0,
        GetBValue(node->color) / 255.0);
    cairo_paint(cr);
    for (i = 0; i < node->child_count; ++i)
        draw_tree(cr, node->children[i]);
    cairo_restore(cr);
}

static void paint_host(HWND hwnd, HostState *host) {
    PAINTSTRUCT paint;
    HDC dc = BeginPaint(hwnd, &paint);
    cairo_surface_t *surface;
    cairo_t *cr;
    if (dc == NULL) {
        host->paint_ok = false;
        return;
    }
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
    host->last_paint_rect = (Rect){
        paint.rcPaint.left, paint.rcPaint.top,
        paint.rcPaint.right - paint.rcPaint.left,
        paint.rcPaint.bottom - paint.rcPaint.top
    };
    RECT client;
    if (!GetClientRect(hwnd, &client) ||
        !rect_valid(host->last_paint_rect) ||
        paint.rcPaint.left < client.left ||
        paint.rcPaint.top < client.top ||
        paint.rcPaint.right > client.right ||
        paint.rcPaint.bottom > client.bottom) {
        host->paint_region_valid = false;
        host->paint_ok = false;
    } else {
        host->paint_region_valid = true;
        cairo_rectangle(cr, paint.rcPaint.left, paint.rcPaint.top,
                        paint.rcPaint.right - paint.rcPaint.left,
                        paint.rcPaint.bottom - paint.rcPaint.top);
        cairo_clip(cr);
        draw_tree(cr, host->root);
    }
    if (cairo_status(cr) != CAIRO_STATUS_SUCCESS)
        host->paint_ok = false;
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS)
        host->paint_ok = false;
    cairo_surface_destroy(surface);
    EndPaint(hwnd, &paint);
    ++host->paint_count;
    clear_dirty(host->root);
}

static LRESULT CALLBACK host_proc(HWND hwnd, UINT message,
                                  WPARAM wparam, LPARAM lparam) {
    HostState *host = (HostState *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (message == WM_NCCREATE) {
        CREATESTRUCTW *create = (CREATESTRUCTW *)lparam;
        host = (HostState *)create->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)host);
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }
    if (host == NULL) return DefWindowProcW(hwnd, message, wparam, lparam);
    switch (message) {
    case WM_PAINT:
        paint_host(hwnd, host);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        if (!layout_host(host, (int)LOWORD(lparam), (int)HIWORD(lparam))) {
            host->paint_ok = false;
        } else {
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lparam);
        int y = GET_Y_LPARAM(lparam);
        (void)dispatch_event(host->root, NULL, EVENT_POINTER_DOWN,
                             x, y, &host->last_pointer);
        if (host->last_pointer.target != NULL &&
            host->last_pointer.target->focusable)
            (void)set_focus(host, host->last_pointer.target);
        return 0;
    }
    case WM_KEYDOWN:
        if (wparam == VK_TAB) {
            (void)move_focus_forward(host);
            return 0;
        }
        if (wparam == VK_SPACE) {
            (void)dispatch_event(host->root, host->focused, EVENT_KEY_DOWN,
                                 0, 0, &host->last_keyboard);
            return 0;
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }
}

static bool set_pixel(HWND hwnd, int x, int y, COLORREF color) {
    HDC dc = GetDC(hwnd);
    COLORREF actual;
    if (dc == NULL) return false;
    actual = SetPixel(dc, x, y, color);
    ReleaseDC(hwnd, dc);
    return actual != CLR_INVALID;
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

int main(void) {
    HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSEXW wc;
    HostState host;
    ViewNode root, panel, button_a, hidden_button, button_b;
    bool ok = true;

    memset(&wc, 0, sizeof(wc));
    memset(&host, 0, sizeof(host));
    memset(&root, 0, sizeof(root));
    memset(&panel, 0, sizeof(panel));
    memset(&button_a, 0, sizeof(button_a));
    memset(&hidden_button, 0, sizeof(hidden_button));
    memset(&button_b, 0, sizeof(button_b));

    root.name = "root"; root.frame = (Rect){0,0,1,1};
    root.color = RGB(20,40,60); root.pointer_handler = true;
    root.keyboard_handler = true; root.pointer_decision = HANDLE_CONTINUE;
    root.keyboard_decision = HANDLE_CONTINUE;

    panel.name = "panel"; panel.frame = (Rect){20,20,1,1};
    panel.color = RGB(60,80,100); panel.pointer_handler = true;
    panel.keyboard_handler = true; panel.pointer_decision = HANDLE_CONTINUE;
    panel.keyboard_decision = HANDLE_CONTINUE;

    button_a.name = "button-a"; button_a.frame = (Rect){10,10,40,30};
    button_a.color = RGB(200,60,40); button_a.focusable = true;
    button_a.pointer_handler = true; button_a.keyboard_handler = true;
    button_a.pointer_decision = HANDLE_CONTINUE;
    button_a.keyboard_decision = HANDLE_CONTINUE;

    hidden_button.name = "hidden"; hidden_button.frame = (Rect){10,55,40,25};
    hidden_button.hidden = true; hidden_button.focusable = true;

    button_b.name = "button-b"; button_b.frame = (Rect){70,10,40,30};
    button_b.color = RGB(40,160,80); button_b.focusable = true;
    button_b.pointer_handler = true; button_b.keyboard_handler = true;
    button_b.pointer_decision = HANDLE_CONTINUE;
    button_b.keyboard_decision = HANDLE_CONTINUE;

    ok &= check(attach_child(&root, &panel) &&
                attach_child(&panel, &button_a) &&
                attach_child(&panel, &hidden_button) &&
                attach_child(&panel, &button_b),
                "builds a nested logical view tree attached to the host");
    host.root = &root;
    host.panel = &panel;
    host.button_a = &button_a;
    host.hidden_button = &hidden_button;
    host.button_b = &button_b;
    host.focus_order[0] = &button_a;
    host.focus_order[1] = &hidden_button;
    host.focus_order[2] = &button_b;
    host.focus_order_count = 3;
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

    host.hwnd = CreateWindowExW(0, CLASS_NAME, L"XB8 logical tree host",
        WS_OVERLAPPEDWINDOW, 100, 100, 420, 340, NULL, NULL, instance, &host);
    if (host.hwnd == NULL) {
        fprintf(stderr, "CreateWindowExW failed: %lu\n", GetLastError());
        return 1;
    }
    ShowWindow(host.hwnd, SW_SHOWNORMAL);
    UpdateWindow(host.hwnd);

    ok &= check(host.paint_ok && host.paint_count > 0,
                "WM_PAINT renders the logical view tree through Cairo");
    RECT initial_client;
    GetClientRect(host.hwnd, &initial_client);
    ok &= check(root.frame.width == initial_client.right &&
                root.frame.height == initial_client.bottom &&
                panel.frame.width == initial_client.right - 40 &&
                panel.frame.height == initial_client.bottom - 40 &&
                button_b.frame.x == panel.frame.width - 50,
                "initial WM_SIZE lays out root, inset panel, and trailing button");
    ok &= check(pixel_matches(host.hwnd, 35, 35, RGB(200,60,40),
                              "BUTTON_A_PIXEL") &&
                pixel_matches(host.hwnd, 25, 90, RGB(60,80,100),
                              "PANEL_PIXEL") &&
                pixel_matches(host.hwnd, 5, 5, RGB(20,40,60),
                              "ROOT_PIXEL"),
                "host pixels match nested view colors and local bounds");

    unsigned resize_before = host.resize_count;
    ok &= check(resize_client(host.hwnd, 300, 220),
                "host client area can be enlarged");
    UpdateWindow(host.hwnd);
    RECT enlarged_client;
    GetClientRect(host.hwnd, &enlarged_client);
    ok &= check(host.resize_count > resize_before &&
                root.frame.width == enlarged_client.right &&
                root.frame.height == enlarged_client.bottom &&
                panel.frame.width == enlarged_client.right - 40 &&
                panel.frame.height == enlarged_client.bottom - 40 &&
                button_b.frame.x == panel.frame.width - 50,
                "WM_SIZE expands the root and recomputes nested trailing layout");
    ok &= check(pixel_matches(host.hwnd,
                              20 + button_b.frame.x + 20, 45,
                              RGB(40,160,80), "RESIZED_BUTTON_B_PIXEL"),
                "Cairo redraw places the trailing button at its resized position");

    resize_before = host.resize_count;
    ok &= check(resize_client(host.hwnd, 200, 160),
                "host client area can be reduced");
    UpdateWindow(host.hwnd);
    RECT reduced_client;
    GetClientRect(host.hwnd, &reduced_client);
    ok &= check(host.resize_count > resize_before &&
                root.frame.width == reduced_client.right &&
                root.frame.height == reduced_client.bottom &&
                panel.frame.width == reduced_client.right - 40 &&
                panel.frame.height == reduced_client.bottom - 40 &&
                button_b.frame.x == panel.frame.width - 50,
                "WM_SIZE contracts the root and keeps child layout in bounds");
    ok &= check(pixel_matches(host.hwnd,
                              20 + button_b.frame.x + 20, 45,
                              RGB(40,160,80), "REDUCED_BUTTON_B_PIXEL"),
                "Cairo redraw follows the trailing button after contraction");

    RECT partial_update = {
        20 + button_b.frame.x + 5, 20 + button_b.frame.y + 5,
        20 + button_b.frame.x + 13, 20 + button_b.frame.y + 13
    };
    const COLORREF sentinel = RGB(1,2,3);
    ok &= check(set_pixel(host.hwnd, 5, 5, sentinel),
                "places a sentinel pixel outside the next update region");
    ok &= check(InvalidateRect(host.hwnd, &partial_update, FALSE) != FALSE,
                "invalidates only a small rectangle over the trailing button");
    UpdateWindow(host.hwnd);
    ok &= check(host.paint_region_valid &&
                host.last_paint_rect.x == partial_update.left &&
                host.last_paint_rect.y == partial_update.top &&
                host.last_paint_rect.width ==
                    partial_update.right - partial_update.left &&
                host.last_paint_rect.height ==
                    partial_update.bottom - partial_update.top,
                "WM_PAINT reports the bounded Win32 update rectangle");
    ok &= check(pixel_matches(host.hwnd, 5, 5, sentinel,
                              "OUTSIDE_UPDATE_SENTINEL"),
                "Cairo clipping preserves pixels outside the update rectangle");
    ok &= check(pixel_matches(host.hwnd, partial_update.left + 2,
                              partial_update.top + 2, RGB(40,160,80),
                              "PARTIAL_UPDATE_BUTTON_PIXEL"),
                "Cairo redraw updates the requested portion of the button");

    SendMessageW(host.hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(35,35));
    ok &= check(host.last_pointer.target == &button_a &&
                host.last_pointer.count == 3 &&
                strcmp(host.last_pointer.delivered[0], "button-a") == 0 &&
                strcmp(host.last_pointer.delivered[1], "panel") == 0 &&
                strcmp(host.last_pointer.delivered[2], "root") == 0,
                "host mouse message hit-tests the leaf and bubbles to root");
    ok &= check(host.focused == &button_a && button_a.focus_gained == 1,
                "pointer activation assigns logical focus to the hit view");

    SendMessageW(host.hwnd, WM_KEYDOWN, VK_TAB, 0);
    ok &= check(host.focused == &button_b &&
                button_a.focus_lost == 1 && button_b.focus_gained == 1,
                "Tab traversal skips hidden view and transfers logical focus");
    SendMessageW(host.hwnd, WM_KEYDOWN, VK_SPACE, 0);
    ok &= check(host.last_keyboard.target == &button_b &&
                host.last_keyboard.count == 3 &&
                strcmp(host.last_keyboard.delivered[0], "button-b") == 0 &&
                strcmp(host.last_keyboard.delivered[1], "panel") == 0 &&
                strcmp(host.last_keyboard.delivered[2], "root") == 0,
                "keyboard message dispatches from focused view through ancestors");

    ok &= check(invalidate_view(&button_b, (Rect){2,3,12,8}) &&
                button_b.dirty && panel.dirty && root.dirty,
                "logical invalidation translates and marks every ancestor");
    InvalidateRect(host.hwnd, NULL, FALSE);
    UpdateWindow(host.hwnd);
    ok &= check(host.paint_ok && !button_b.dirty && !panel.dirty && !root.dirty,
                "host repaint consumes logical dirty state");

    SendMessageW(host.hwnd, WM_CLOSE, 0, 0);
    ok &= check(!IsWindow(host.hwnd), "integrated logical-tree host closes cleanly");
    UnregisterClassW(CLASS_NAME, instance);

    if (!ok) return 1;
    puts("XB8_LOGICAL_VIEW_TREE_HOST_OK");
    return 0;
}
