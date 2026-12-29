/* Verify AppKit state and leave the window up briefly for an independent X11 observer. */
#include "objc.h"
typedef struct { double x, y, width, height; } Rect;
static void set(Object obj, const char *method, Object value) {
    ((void (*)(Object, Object, Object))send)(obj, sel(method), value);
}
static void invoke(Object obj, const char *method) {
    ((void (*)(Object, Object))send)(obj, sel(method));
}
static int visible(Object window) {
    return ((ObjCBool (*)(Object, Object))send)(window, sel("isVisible"));
}
int main(void) {
    if (!load_runtime("/System/Library/Frameworks/AppKit.framework/AppKit")) return 1;
    Object pool = get(cls("NSAutoreleasePool"), "new");
    Object app = get(cls("NSApplication"), "sharedApplication");
    if (!app) return 2;
    Object window = ((Object (*)(Object, Object, Rect, Word, Word, ObjCBool))send)(
        get(cls("NSWindow"), "alloc"), sel("initWithContentRect:styleMask:backing:defer:"),
        (Rect){80, 100, 480, 260}, 3, 2, 0);
    if (!window) return 3;
    Object title = string("XcodeBridge-XB12");
    set(window, "setTitle:", title);
    if (!equal(get(window, "title"), title)) return 4;
    Object content = get(window, "contentView");
    Object field = ((Object (*)(Object, Object, Rect))send)(
        get(cls("NSTextField"), "alloc"), sel("initWithFrame:"), (Rect){24, 130, 330, 32});
    if (!field || !content) return 5;
    set(field, "setStringValue:", string("Initial"));
    set(content, "addSubview:", field);
    set(field, "setStringValue:", string("XB12 AppKit"));
    if (get(field, "superview") != content || !equal(get(field, "stringValue"), string("XB12 AppKit")))
        return 6;
    set(window, "orderFront:", (Object)0);
    invoke(window, "displayIfNeeded");
    if (!visible(window)) return 7;
    Object loop = get(cls("NSRunLoop"), "currentRunLoop");
    for (int i = 0; i < 30; ++i) {
        Object until = ((Object (*)(Object, Object, double))send)(
            cls("NSDate"), sel("dateWithTimeIntervalSinceNow:"), 0.1);
        set(loop, "runUntilDate:", until);
    }
    set(window, "orderOut:", (Object)0);
    if (visible(window)) return 8;
    invoke(field, "release");
    invoke(window, "release");
    invoke(pool, "drain");
    puts("XB12_APPKIT_OK");
    return 0;
}
