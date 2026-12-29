/* SDK-free, standalone test of Darling's Objective-C runtime and Foundation. */
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern int puts(const char *);
typedef void *(*lookup_fn)(const char *);
typedef void *(*send0_fn)(void *, void *);
typedef void *(*send1_fn)(void *, void *, const char *);
typedef const char *(*string_fn)(void *, void *);
int main(void) {
    void *foundation = dlopen("/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation", 2);
    if (!foundation)
        foundation = dlopen("/System/Library/Frameworks/Foundation.framework/Foundation", 2);
    if (!foundation) return 1;
    void *objc = dlopen("/usr/lib/libobjc.A.dylib", 2);
    if (!objc) return 2;
    lookup_fn getclass = (lookup_fn)dlsym(objc, "objc_getClass");
    lookup_fn sel = (lookup_fn)dlsym(objc, "sel_registerName");
    void *send = dlsym(objc, "objc_msgSend");
    if (!getclass || !sel || !send) return 3;
    void *cls = getclass("NSString");
    if (!cls) return 4;
    void *object = ((send0_fn)send)(cls, sel("alloc"));
    if (!object) return 5;
    object = ((send1_fn)send)(object, sel("initWithUTF8String:"), "XB10");
    if (!object) return 6;
    const char *str = ((string_fn)send)(object, sel("UTF8String"));
    if (!str || str[0] != 'X' || str[1] != 'B' || str[2] != '1' || str[3] != '0' || str[4] != 0)
        return 7;
    puts("XCODEBRIDGE_DARLING_PROBE_OK");
    return 23;
}
