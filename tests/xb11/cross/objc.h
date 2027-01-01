/* SDK-free declarations shared by our two x86_64 Objective-C probes. */
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern int puts(const char *);
typedef void *Object;
typedef unsigned long Word;
typedef signed char ObjCBool;
typedef Object (*Lookup)(const char *);
static Lookup cls, sel;
static void *send;
static int load_runtime(const char *framework) {
    if (!dlopen(framework, 2)) return 0;
    Object objc = dlopen("/usr/lib/libobjc.A.dylib", 2);
    if (!objc) return 0;
    cls = (Lookup)dlsym(objc, "objc_getClass");
    sel = (Lookup)dlsym(objc, "sel_registerName");
    send = dlsym(objc, "objc_msgSend");
    return cls && sel && send;
}
static Object get(Object obj, const char *method) {
    return ((Object (*)(Object, Object))send)(obj, sel(method));
}
static inline Object string(const char *value) {
    return ((Object (*)(Object, Object, const char *))send)(
        cls("NSString"), sel("stringWithUTF8String:"), value);
}
static inline int equal(Object a, Object b) {
    return a && b && ((ObjCBool (*)(Object, Object, Object))send)(a, sel("isEqual:"), b);
}
