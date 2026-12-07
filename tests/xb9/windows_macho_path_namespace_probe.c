#include "macho_path_namespace.h"

#include <stdio.h>
#include <string.h>

int main(void) {
    const xb_macho_path_mapping mappings[] = {
        { "/System", "C:\\MacOSRoot\\System" },
        { "/System/Library", "D:\\MacOSVolume\\System\\Library" },
        { "/usr/lib", "C:\\MacOSRoot\\usr\\lib" }
    };
    char output[XB_MACHO_NAMESPACE_PATH_CAPACITY];
    char before[XB_MACHO_NAMESPACE_PATH_CAPACITY];

    memset(output, 0x5A, sizeof(output));
    if (xb_macho_translate_path("/System/Library/Frameworks/Foo.framework/Foo",
            mappings, 3u, output, sizeof(output)) != XB_MACHO_NAMESPACE_OK ||
        strcmp(output, "D:\\MacOSVolume\\System\\Library\\Frameworks\\Foo.framework\\Foo") != 0)
        return 1;

    if (xb_macho_translate_path("/Systematic/Library/Foo.dylib",
            mappings, 3u, output, sizeof(output)) != XB_MACHO_NAMESPACE_UNMAPPED_PATH)
        return 2;

    if (xb_macho_translate_path("/usr/lib/libSystem.B.dylib",
            mappings, 3u, output, sizeof(output)) != XB_MACHO_NAMESPACE_OK ||
        strcmp(output, "C:\\MacOSRoot\\usr\\lib\\libSystem.B.dylib") != 0)
        return 3;

    memcpy(before, output, sizeof(output));
    if (xb_macho_translate_path("/usr/lib/../private/evil.dylib",
            mappings, 3u, output, sizeof(output)) != XB_MACHO_NAMESPACE_PATH_TRAVERSAL ||
        memcmp(before, output, sizeof(output)) != 0)
        return 4;

    if (xb_macho_translate_path("/System/Foo", mappings, 3u,
            output, 4u) != XB_MACHO_NAMESPACE_CAPACITY_EXCEEDED ||
        memcmp(before, output, sizeof(output)) != 0)
        return 5;

    if (xb_macho_translate_path("/System/Foo", mappings, 3u,
            output, sizeof(output)) != XB_MACHO_NAMESPACE_OK ||
        strcmp(output, "C:\\MacOSRoot\\System\\Foo") != 0)
        return 6;

    if (xb_macho_translate_path("/System/Foo", mappings, 9u,
            output, sizeof(output)) != XB_MACHO_NAMESPACE_CAPACITY_EXCEEDED)
        return 7;

    if (xb_macho_translate_path("/System/Foo", mappings, 3u,
            NULL, sizeof(output)) != XB_MACHO_NAMESPACE_INVALID_ARGUMENT)
        return 8;

    puts("XB9_28_MACHO_PATH_NAMESPACE_OK");
    return 0;
}
