/* Isolated editor-to-host exchange. No Apple SDK, network or shell commands. */
#include "objc.h"
typedef struct { double x, y, width, height; } Rect;
typedef struct { Word location, length; } Range;
static Object path(Object root, const char *name) {
    return ((Object (*)(Object,Object,Object))send)(root, sel("stringByAppendingPathComponent:"), string(name));
}
static Object read_text(Object root, const char *name) {
    return ((Object (*)(Object,Object,Object,Word,Object *))send)(
        cls("NSString"), sel("stringWithContentsOfFile:encoding:error:"), path(root,name),4,0);
}
static int save(Object value,Object root,const char *name) {
    return ((ObjCBool (*)(Object,Object,Object,ObjCBool,Word,Object *))send)(
        value,sel("writeToFile:atomically:encoding:error:"),path(root,name),1,4,0);
}
static void set(Object obj,const char *method,Object val) {
    ((void (*)(Object,Object,Object))send)(obj,sel(method),val);
}
static void tick(void) {
    Object until=((Object (*)(Object,Object,double))send)(cls("NSDate"),sel("dateWithTimeIntervalSinceNow:"),0.1);
    set(get(cls("NSRunLoop"),"currentRunLoop"),"runUntilDate:",until);
}
static Object wait_text(Object root,const char *name) {
    for(int i=0;i<2400;++i) {
        Object val=read_text(root,name);
        if(val) return val;
        tick();
    }
    return 0;
}
int main(int argc,char **argv) {
    if(argc!=2 || !load_runtime("/System/Library/Frameworks/AppKit.framework/AppKit")) return 1;
    Object pool=get(cls("NSAutoreleasePool"),"new");
    Object root=string(argv[1]), draft=read_text(root,"initial.swift");
    if(!draft || !get(cls("NSApplication"),"sharedApplication")) return 2;
    Object window=((Object (*)(Object,Object,Rect,Word,Word,ObjCBool))send)(
        get(cls("NSWindow"),"alloc"),sel("initWithContentRect:styleMask:backing:defer:"),(Rect){80,100,560,360},3,2,0);
    Object view=((Object (*)(Object,Object,Rect))send)(get(cls("NSTextView"),"alloc"),sel("initWithFrame:"),(Rect){16,16,528,328});
    if(!window || !view) return 3;
    set(window,"setTitle:",string("XcodeBridge-XB16-Live"));
    set(get(window,"contentView"),"addSubview:",view);
    set(view,"setString:",draft);
    set(window,"orderFront:",0);
    if(!save(get(view,"string"),root,"opened.swift")) return 4;
    if(!equal(wait_text(root,"opened.ok"),string("ok"))) return 5;
    Object revised=((Object (*)(Object,Object,Object,Object))send)(
        get(view,"string"),sel("stringByReplacingOccurrencesOfString:withString:"),string("xb15Member"),string("xb16LiveMember"));
    revised=((Object (*)(Object,Object,Object,Object))send)(
        revised,sel("stringByReplacingOccurrencesOfString:withString:"),string("    let observed"),string("\n    let observed"));
    set(view,"setString:",revised);
    if(!save(get(view,"string"),root,"changed.swift")) return 6;
    Object member=wait_text(root,"completion.txt");
    if(!equal(member,string("xb16LiveMember"))) return 7;
    Range range=((Range (*)(Object,Object,Object))send)(get(view,"string"),sel("rangeOfString:"),string("sample."));
    if(range.length!=7) return 8;
    ((void (*)(Object,Object,Object,Range))send)(view,sel("insertText:replacementRange:"),member,(Range){range.location+range.length,0});
    if(!save(get(view,"string"),root,"edited.swift")) return 9;
    puts("XB16_LIVE_EDIT_OK");
    if(!equal(wait_text(root,"build.ok"),string("ok"))) return 10;
    puts("XB16_LIVE_BUILD_OK");
    set(window,"orderOut:",0);
    ((void (*)(Object,Object))send)(pool,sel("drain"));
    return 0;
}
