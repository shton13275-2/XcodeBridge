#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import <objc/capabilities.h>
#include <stdio.h>

@interface XB9RuntimeReportAnchor : NSObject
- (int)anchorValue;
@end

@implementation XB9RuntimeReportAnchor
- (int)anchorValue {
    return 42;
}
@end

static void reportCapability(const char *name, int capability) {
    printf("capability.%s=%d\n", name, objc_test_capability(capability));
}

int main(void) {
    @autoreleasepool {
        XB9RuntimeReportAnchor *anchor = [[XB9RuntimeReportAnchor alloc] init];
        int anchorValue = [anchor anchorValue];
        if (anchorValue != 42) {
            fprintf(stderr, "FAIL: Objective-C metadata anchor dispatch returned %d, expected 42\n",
                    anchorValue);
            return 1;
        }

        printf("compiler_abi=gnustep-2.0\n");
        printf("objc_metadata_anchor=%s result=%d\n",
               class_getName(object_getClass(anchor)), anchorValue);
        printf("BOOL.size=%zu\n", sizeof(BOOL));
        printf("BOOL.encoding=%s\n", @encode(BOOL));
        printf("BOOL.signed=%d\n", ((BOOL)-1 < (BOOL)0) ? 1 : 0);
#if defined(STRICT_APPLE_COMPATIBILITY)
        printf("macro.STRICT_APPLE_COMPATIBILITY=1\n");
#else
        printf("macro.STRICT_APPLE_COMPATIBILITY=0\n");
#endif
#if defined(__OBJC_BOOL_IS_BOOL)
        printf("macro.__OBJC_BOOL_IS_BOOL=1\n");
#else
        printf("macro.__OBJC_BOOL_IS_BOOL=0\n");
#endif
#ifdef OBJC_CAP_ARC
        printf("header.OBJC_CAP_ARC=1\n");
        reportCapability("ARC", OBJC_CAP_ARC);
#else
        printf("header.OBJC_CAP_ARC=0\n");
#endif
#ifdef OBJC_CAP_ASSOCIATED_REFERENCES
        printf("header.OBJC_CAP_ASSOCIATED_REFERENCES=1\n");
        reportCapability("ASSOCIATED_REFERENCES", OBJC_CAP_ASSOCIATED_REFERENCES);
#else
        printf("header.OBJC_CAP_ASSOCIATED_REFERENCES=0\n");
#endif
#ifdef OBJC_CAP_NONFRAGILE_IVARS
        printf("header.OBJC_CAP_NONFRAGILE_IVARS=1\n");
        reportCapability("NONFRAGILE_IVARS", OBJC_CAP_NONFRAGILE_IVARS);
#else
        printf("header.OBJC_CAP_NONFRAGILE_IVARS=0\n");
#endif
#ifdef OBJC_CAP_EXCEPTIONS
        printf("header.OBJC_CAP_EXCEPTIONS=1\n");
        reportCapability("EXCEPTIONS", OBJC_CAP_EXCEPTIONS);
#else
        printf("header.OBJC_CAP_EXCEPTIONS=0\n");
#endif
#ifdef OBJC_CAP_PROPERTIES
        printf("header.OBJC_CAP_PROPERTIES=1\n");
        reportCapability("PROPERTIES", OBJC_CAP_PROPERTIES);
#else
        printf("header.OBJC_CAP_PROPERTIES=0\n");
#endif
#ifdef OBJC_CAP_OPTIONAL_PROTOCOLS
        printf("header.OBJC_CAP_OPTIONAL_PROTOCOLS=1\n");
        reportCapability("OPTIONAL_PROTOCOLS", OBJC_CAP_OPTIONAL_PROTOCOLS);
#else
        printf("header.OBJC_CAP_OPTIONAL_PROTOCOLS=0\n");
#endif
        printf("XB9_12_WINDOWS_OBJC_RUNTIME_REPORT_OK\n");
    }
    return 0;
}
