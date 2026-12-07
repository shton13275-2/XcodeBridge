__attribute__((objc_root_class))
@interface XB9DispatchBase
- (long long)dispatchValue;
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
