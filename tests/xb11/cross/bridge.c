#include "bridge.h"
#include "objc.h"

int xb_check_string(const char *text, const unsigned char *data, unsigned long count) {
    if (!load_runtime("/System/Library/Frameworks/Foundation.framework/Foundation")) return -1;
    Object pool = get(cls("NSAutoreleasePool"), "new");
    Object value = string(text);
    Object bytes = ((Object (*)(Object, Object, const void *, Word))send)(
        cls("NSData"), sel("dataWithBytes:length:"), data, count);
    Object decoded = ((Object (*)(Object, Object, Object, Word))send)(
        get(cls("NSString"), "alloc"), sel("initWithData:encoding:"), bytes, 4);
    int result = -2;
    if (equal(value, string("XB11 Foundation")) && equal(decoded, string("XB11")))
        result = (int)((Word (*)(Object, Object))send)(value, sel("length"));
    ((void (*)(Object, Object))send)(decoded, sel("release"));
    ((void (*)(Object, Object))send)(pool, sel("drain"));
    return result;
}
