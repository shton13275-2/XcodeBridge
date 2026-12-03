#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

static int fail(const char *message) {
    fprintf(stderr, "FAIL: %s\n", message);
    return 1;
}

int main(void) {
    @autoreleasepool {
        NSString *text = [NSString stringWithUTF8String:"XcodeBridge Foundation probe"];
        if (text == nil || ![text isEqualToString:@"XcodeBridge Foundation probe"]) {
            return fail("NSString UTF-8 creation/equality");
        }
        if ([text length] == 0 || [[text dataUsingEncoding:NSUTF8StringEncoding] length] == 0) {
            return fail("NSString length/UTF-8 conversion");
        }

        NSArray *items = [NSArray arrayWithObjects:@"alpha", @"beta", nil];
        if ([items count] != 2 || ![[items objectAtIndex:1] isEqualToString:@"beta"]) {
            return fail("NSArray creation/indexing");
        }

        NSDictionary *dictionary = [NSDictionary dictionaryWithObject:@"value" forKey:@"key"];
        if (![[dictionary objectForKey:@"key"] isEqualToString:@"value"]) {
            return fail("NSDictionary creation/key lookup");
        }

        const unsigned char bytes[] = {0x58, 0x42, 0x34};
        NSData *data = [NSData dataWithBytes:bytes length:sizeof(bytes)];
        if ([data length] != sizeof(bytes) || memcmp([data bytes], bytes, sizeof(bytes)) != 0) {
            return fail("NSData byte storage/length");
        }

        NSError *error = [NSError errorWithDomain:@"XcodeBridgeProbe"
                                             code:17
                                         userInfo:nil];
        if (error == nil || [error code] != 17 ||
            ![[error domain] isEqualToString:@"XcodeBridgeProbe"]) {
            return fail("NSError creation/access");
        }

        printf("FOUNDATION_PROBE_OK\n");
        printf("NSString.length=%lu NSArray.count=%lu NSData.length=%lu NSError.code=%ld\n",
               (unsigned long)[text length],
               (unsigned long)[items count],
               (unsigned long)[data length],
               (long)[error code]);
    }
    return 0;
}
