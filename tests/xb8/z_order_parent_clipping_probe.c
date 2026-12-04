#include <windows.h>
#include <cairo.h>
#include <cairo-win32.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#if !defined(CAIRO_HAS_WIN32_SURFACE) || !CAIRO_HAS_WIN32_SURFACE
#error "Cairo must be built with Win32 surface support"
#endif
#define CLASS_NAME L"XcodeBridgeXB8ZOrderHost"
#define MAX_CHILDREN 4
typedef struct Rect { int x, y, width, height; } Rect;
typedef struct View {
    const char *name; Rect frame; COLORREF color;
    struct View *children[MAX_CHILDREN]; size_t child_count; bool hidden;
} View;
typedef struct Host {
    HWND hwnd; View *root; Rect last_paint;
    bool paint_region_valid; bool paint_ok; unsigned paint_count;
} Host;
static bool check(bool condition, const char *message) {
    if (!condition) { fprintf(stderr, "FAIL: %s\n", message); return false; }
    printf("PASS: %s\n", message); return true;
}
static bool rect_valid(Rect r) { return r.width > 0 && r.height > 0; }
static bool rect_contains(Rect r, int x, int y) {
    return rect_valid(r) && x >= r.x && y >= r.y &&
           x < r.x + r.width && y < r.y + r.height;
}
static bool attach_child(View *parent, View *child) {
    if (parent == NULL || child == NULL || parent->child_count >= MAX_CHILDREN)
        return false;
    parent->children[parent->child_count++] = child; return true;
}
/* Child array order is back-to-front for painting. */
static void draw_tree(cairo_t *cr, View *view) {
    size_t i;
    if (view == NULL || view->hidden) return;
    cairo_save(cr); cairo_translate(cr, view->frame.x, view->frame.y);
    cairo_rectangle(cr, 0, 0, view->frame.width, view->frame.height);
    cairo_clip(cr);
    cairo_set_source_rgb(cr, GetRValue(view->color) / 255.0,
        GetGValue(view->color) / 255.0, GetBValue(view->color) / 255.0);
    cairo_paint(cr);
    for (i = 0; i < view->child_count; ++i) draw_tree(cr, view->children[i]);
    cairo_restore(cr);
}
/* Reverse traversal makes the last painted sibling the hit-test winner. */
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
    PAINTSTRUCT paint; HDC dc = BeginPaint(hwnd, &paint);
    cairo_surface_t *surface; cairo_t *cr; RECT client;
    if (dc == NULL) { host->paint_ok = false; return; }
    surface = cairo_win32_surface_create(dc);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        host->paint_ok = false; cairo_surface_destroy(surface);
        EndPaint(hwnd, &paint); return;
    }
    cr = cairo_create(surface); cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    host->last_paint = (Rect){paint.rcPaint.left, paint.rcPaint.top,
        paint.rcPaint.right - paint.rcPaint.left,
        paint.rcPaint.bottom - paint.rcPaint.top};
    if (!GetClientRect(hwnd, &client) || !rect_valid(host->last_paint) ||
        paint.rcPaint.left < client.left || paint.rcPaint.top < client.top ||
        paint.rcPaint.right > client.right || paint.rcPaint.bottom > client.bottom) {
        host->paint_region_valid = false; host->paint_ok = false;
    } else {
        host->paint_region_valid = true;
        cairo_rectangle(cr, paint.rcPaint.left, paint.rcPaint.top,
            host->last_paint.width, host->last_paint.height);
        cairo_clip(cr); draw_tree(cr, host->root);
    }
    if (cairo_status(cr) != CAIRO_STATUS_SUCCESS) host->paint_ok = false;
    cairo_destroy(cr); cairo_surface_flush(surface);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) host->paint_ok = false;
    cairo_surface_destroy(surface); EndPaint(hwnd, &paint); ++host->paint_count;
}
static LRESULT CALLBACK host_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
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
static bool set_pixel(HWND hwnd, int x, int y, COLORREF color) {
    HDC dc = GetDC(hwnd); COLORREF result;
    if (dc == NULL) return false;
    result = SetPixel(dc, x, y, color); ReleaseDC(hwnd, dc);
    return result != CLR_INVALID;
}
static bool pixel_matches(HWND hwnd, int x, int y, COLORREF expected, const char *label) {
    HDC dc = GetDC(hwnd); COLORREF actual;
    if (dc == NULL) return false;
    actual = GetPixel(dc, x, y); ReleaseDC(hwnd, dc);
    if (actual != expected) {
        fprintf(stderr, "%s: expected 0x%06lX got 0x%06lX\n",
            label, (unsigned long)expected, (unsigned long)actual); return false;
    }
    printf("%s=0x%06lX\n", label, (unsigned long)actual); return true;
}
int main(void) {
    HINSTANCE instance = GetModuleHandleW(NULL); WNDCLASSEXW wc;
    Host host; View root, parent, back, front, overflow; bool ok = true;
    const COLORREF root_color = RGB(24,32,40), parent_color = RGB(80,88,96);
    const COLORREF back_color = RGB(200,60,40), front_color = RGB(40,80,220);
    const COLORREF overflow_color = RGB(220,180,40), sentinel = RGB(1,2,3);
    memset(&wc,0,sizeof(wc)); memset(&host,0,sizeof(host));
    memset(&root,0,sizeof(root)); memset(&parent,0,sizeof(parent));
    memset(&back,0,sizeof(back)); memset(&front,0,sizeof(front));
    memset(&overflow,0,sizeof(overflow));
    root.name="root"; root.frame=(Rect){0,0,220,160}; root.color=root_color;
    parent.name="parent"; parent.frame=(Rect){20,20,100,80}; parent.color=parent_color;
    back.name="back"; back.frame=(Rect){30,30,50,40}; back.color=back_color;
    front.name="front"; front.frame=(Rect){50,40,50,40}; front.color=front_color;
    overflow.name="overflow"; overflow.frame=(Rect){80,30,40,40}; overflow.color=overflow_color;
    ok &= check(attach_child(&root,&parent) && attach_child(&parent,&back) &&
        attach_child(&parent,&front) && attach_child(&parent,&overflow),
        "constructs parent with ordered overlapping and overflowing children");
    host.root=&root; host.paint_ok=true;
    wc.cbSize=sizeof(wc); wc.lpfnWndProc=host_proc; wc.hInstance=instance;
    wc.lpszClassName=CLASS_NAME; wc.hCursor=LoadCursorW(NULL,MAKEINTRESOURCEW(32512));
    if (RegisterClassExW(&wc)==0) { fprintf(stderr,"RegisterClassExW failed: %lu\n",GetLastError()); return 1; }
    host.hwnd=CreateWindowExW(0,CLASS_NAME,L"XB8 z-order and clipping host",
        WS_OVERLAPPEDWINDOW,100,100,360,260,NULL,NULL,instance,&host);
    if (host.hwnd==NULL) { fprintf(stderr,"CreateWindowExW failed: %lu\n",GetLastError()); return 1; }
    ShowWindow(host.hwnd,SW_SHOWNORMAL); UpdateWindow(host.hwnd);
    ok &= check(host.paint_ok && host.paint_count>0,"host paints the view tree through Cairo");
    ok &= check(pixel_matches(host.hwnd,55,55,back_color,"BACK_ONLY_PIXEL") &&
        pixel_matches(host.hwnd,115,65,overflow_color,"OVERFLOW_INSIDE_PARENT_PIXEL") &&
        pixel_matches(host.hwnd,125,65,root_color,"OVERFLOW_CLIPPED_OUTSIDE_PARENT_PIXEL"),
        "parent clip contains overflowing child drawing");
    ok &= check(pixel_matches(host.hwnd,75,65,front_color,"OVERLAP_TOPMOST_PIXEL"),
        "later sibling is painted above the earlier sibling");
    ok &= check(hit_test(&root,75,65)==&front,
        "hit testing selects the topmost overlapping sibling");
    ok &= check(hit_test(&root,125,65)==&root,
        "hit testing rejects a child outside its parent clip");
    RECT update={72,62,78,68};
    ok &= check(set_pixel(host.hwnd,5,5,sentinel),"writes sentinel outside the partial update");
    ok &= check(InvalidateRect(host.hwnd,&update,FALSE)!=FALSE,
        "invalidates only the overlap area");
    UpdateWindow(host.hwnd);
    ok &= check(host.paint_region_valid && host.last_paint.x==update.left &&
        host.last_paint.y==update.top && host.last_paint.width==update.right-update.left &&
        host.last_paint.height==update.bottom-update.top,
        "partial paint receives the requested bounded update rectangle");
    ok &= check(pixel_matches(host.hwnd,5,5,sentinel,"Z_ORDER_OUTSIDE_UPDATE_SENTINEL") &&
        pixel_matches(host.hwnd,75,65,front_color,"Z_ORDER_PARTIAL_REDRAW_TOPMOST_PIXEL"),
        "partial redraw preserves outside pixels and topmost ordering");
    SendMessageW(host.hwnd,WM_CLOSE,0,0);
    ok &= check(!IsWindow(host.hwnd),"z-order host closes cleanly");
    UnregisterClassW(CLASS_NAME,instance);
    if (!ok) return 1;
    puts("XB8_Z_ORDER_PARENT_CLIP_OK"); return 0;
}
