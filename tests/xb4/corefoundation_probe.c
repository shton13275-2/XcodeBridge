#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    CFStringRef string = CFStringCreateWithCString(
        kCFAllocatorDefault, "XcodeBridge CoreFoundation probe", kCFStringEncodingUTF8);
    if (string == NULL) {
        fprintf(stderr, "FAIL: CFStringCreateWithCString\n");
        return 1;
    }

    char buffer[128] = {0};
    if (!CFStringGetCString(string, buffer, sizeof(buffer), kCFStringEncodingUTF8) ||
        strcmp(buffer, "XcodeBridge CoreFoundation probe") != 0) {
        fprintf(stderr, "FAIL: CFStringGetCString\n");
        CFRelease(string);
        return 1;
    }

    const void *values[] = {string};
    CFArrayRef array = CFArrayCreate(kCFAllocatorDefault, values, 1, &kCFTypeArrayCallBacks);
    if (array == NULL || CFArrayGetCount(array) != 1 ||
        CFArrayGetValueAtIndex(array, 0) != string) {
        fprintf(stderr, "FAIL: CFArray create/count/index\n");
        if (array != NULL) CFRelease(array);
        CFRelease(string);
        return 1;
    }

    printf("COREFOUNDATION_PROBE_OK\n");
    printf("CFString.UTF8=%s CFArray.count=%ld\n",
           buffer, (long)CFArrayGetCount(array));

    CFRelease(array);
    CFRelease(string);
    return 0;
}
