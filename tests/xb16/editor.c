/* Exercise our app bundle, embedded framework, text view and a real LSP edit. */
#include "objc.h"

typedef struct { double x, y, width, height; } Rect;
typedef struct { Word location, length; } Range;
extern long xb16_insertion(const char *, const char *, const char *);

static Object resource(Object bundle, const char *name, const char *extension) {
    Object path = ((Object (*)(Object, Object, Object, Object))send)(
        bundle, sel("pathForResource:ofType:"), string(name), string(extension));
    if (!path) return 0;
    return ((Object (*)(Object, Object, Object, Word, Object *))send)(
        cls("NSString"), sel("stringWithContentsOfFile:encoding:error:"), path, 4, 0);
}

static const char *utf8(Object value) {
    return ((const char *(*)(Object, Object))send)(value, sel("UTF8String"));
}

static void set(Object obj, const char *selector, Object value) {
    ((void (*)(Object, Object, Object))send)(obj, sel(selector), value);
}

static void invoke(Object obj, const char *selector) {
    ((void (*)(Object, Object))send)(obj, sel(selector));
}

int main(void) {
    if (!load_runtime("/System/Library/Frameworks/AppKit.framework/AppKit")) return 1;
    Object pool = get(cls("NSAutoreleasePool"), "new");
    Object bundle = get(cls("NSBundle"), "mainBundle");
    if (!bundle || !equal(get(bundle, "bundleIdentifier"), string("org.xcodebridge.XB16Editor")))
        return 2;
    Object draft = resource(bundle, "Draft", "swift");
    Object expected = resource(bundle, "Expected", "swift");
    Object member = resource(bundle, "Completion", "txt");
    if (!draft || !expected || !member) return 3;
    long offset = xb16_insertion(utf8(draft), utf8(member), utf8(expected));
    if (offset < 0) return 4;
    puts("XB16_BUNDLE_OK");

    if (!get(cls("NSApplication"), "sharedApplication")) return 5;
    Object window = ((Object (*)(Object, Object, Rect, Word, Word, ObjCBool))send)(
        get(cls("NSWindow"), "alloc"), sel("initWithContentRect:styleMask:backing:defer:"),
        (Rect){80, 100, 560, 360}, 3, 2, 0);
    Object editor = ((Object (*)(Object, Object, Rect))send)(
        get(cls("NSTextView"), "alloc"), sel("initWithFrame:"), (Rect){16, 16, 528, 328});
    if (!window || !editor) return 6;
    set(window, "setTitle:", string("XcodeBridge-XB16"));
    set(get(window, "contentView"), "addSubview:", editor);
    set(editor, "setString:", draft);
    if (!equal(get(editor, "string"), draft)) return 7;
    set(window, "orderFront:", 0);
    if (!((ObjCBool (*)(Object, Object, Object))send)(window, sel("makeFirstResponder:"), editor)
        || get(window, "firstResponder") != editor) return 8;
    ((void (*)(Object, Object, Object, Range))send)(
        editor, sel("insertText:replacementRange:"), member, (Range){(Word)offset, 0});
    if (!equal(get(editor, "string"), expected)) return 9;
    puts("XB16_EDIT_OK");
    invoke(window, "displayIfNeeded");
    if (!((ObjCBool (*)(Object, Object))send)(window, sel("isVisible"))) return 10;
    Object loop = get(cls("NSRunLoop"), "currentRunLoop");
    for (int i = 0; i < 30; ++i) {
        Object until = ((Object (*)(Object, Object, double))send)(
            cls("NSDate"), sel("dateWithTimeIntervalSinceNow:"), 0.1);
        set(loop, "runUntilDate:", until);
    }
    if (!equal(get(editor, "string"), expected)) return 11;
    set(window, "orderOut:", 0);
    invoke(editor, "release");
    invoke(window, "release");
    invoke(pool, "drain");
    puts("XB16_EDITOR_OK");
    return 0;
}
