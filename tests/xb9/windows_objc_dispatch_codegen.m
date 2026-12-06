#import <Foundation/Foundation.h>

@interface XB9DispatchBase : NSObject
- (long long)dispatchValue;
@end

@implementation XB9DispatchBase
- (long long)dispatchValue { return 7; }
@end

@interface XB9DispatchChild : XB9DispatchBase
- (long long)ordinarySend:(XB9DispatchBase *)target;
- (long long)superSend;
@end

@implementation XB9DispatchChild
- (long long)ordinarySend:(XB9DispatchBase *)target {
    return [target dispatchValue];
}
- (long long)superSend {
    return [super dispatchValue];
}
@end

int main(void) {
    @autoreleasepool {
        XB9DispatchChild *object = [[XB9DispatchChild alloc] init];
        return (int)[object ordinarySend:object] + (int)[object superSend];
    }
}
