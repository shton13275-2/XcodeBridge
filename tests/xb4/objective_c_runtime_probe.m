#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <stdio.h>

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
        if ([instance probeValue] != 42 || method_getName(method) != selector) {
            fprintf(stderr, "FAIL: Objective-C method dispatch/metadata\n");
            return 1;
        }

        printf("OBJC_RUNTIME_PROBE_OK\n");
        printf("class=%s selector=%s\n", class_getName(localClass), sel_getName(selector));
    }
    return 0;
}
