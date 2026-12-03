#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <stdio.h>
#include <string.h>

@interface XB4RuntimeProbe : NSObject
- (NSInteger)probeValue;
@end

@implementation XB4RuntimeProbe
- (NSInteger)probeValue {
    return 42;
}
@end

int main(void) {
    @autoreleasepool {
        Class localClass = objc_getClass("XB4RuntimeProbe");
        SEL selector = sel_registerName("probeValue");
        Method method = localClass ? class_getInstanceMethod(localClass, selector) : NULL;
        if (localClass == Nil || selector == NULL || method == NULL) {
            fprintf(stderr, "FAIL: Objective-C class/selector/method lookup\n");
            return 1;
        }

        XB4RuntimeProbe *instance = [[XB4RuntimeProbe alloc] init];
        NSInteger actualValue = [instance probeValue];
        const char *metadataSelectorName = sel_getName(method_getName(method));
        if (actualValue != 42) {
            fprintf(stderr, "FAIL: Objective-C method dispatch returned %ld, expected 42\n",
                    (long)actualValue);
            return 1;
        }
        if (metadataSelectorName == NULL || strcmp(metadataSelectorName, "probeValue") != 0) {
            fprintf(stderr, "FAIL: Objective-C method metadata selector name mismatch\n");
            return 1;
        }

        printf("OBJC_RUNTIME_PROBE_OK\n");
        printf("class=%s selector=%s result=%ld\n",
               class_getName(localClass), metadataSelectorName, (long)actualValue);
    }
    return 0;
}
