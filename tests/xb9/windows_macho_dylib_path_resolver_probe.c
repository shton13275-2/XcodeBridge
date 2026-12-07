#include "macho_dylib_path_resolver.h"

#include <stdio.h>
#include <string.h>

static int expect_failure(const char *install_name,
                          const xb_macho_path_context *context,
                          xb_macho_path_status expected) {
    xb_macho_path_candidate candidates[XB_MACHO_PATH_MAX_CANDIDATES];
    size_t count = 99u, i;
    memset(candidates, 0xA5, sizeof(candidates));
    if (xb_macho_resolve_dylib_path_candidates(install_name, context,
            candidates, XB_MACHO_PATH_MAX_CANDIDATES, &count) != expected ||
        count != 0u)
        return 0;
    for (i = 0u; i < sizeof(candidates); ++i) {
        if (((const unsigned char *)candidates)[i] != 0xA5u) return 0;
    }
    return 1;
}

static size_t make_image_with_rpath(uint8_t *bytes) {
    const char path[] = "@loader_path/../Frameworks";
    const size_t command_size = (12u + sizeof(path) + 3u) & ~(size_t)3u;
    memset(bytes, 0, 128u);
    bytes[0] = 0xCFu; bytes[1] = 0xFAu; bytes[2] = 0xEDu; bytes[3] = 0xFEu;
    bytes[4] = 0x07u; bytes[5] = 0x00u; bytes[6] = 0x00u; bytes[7] = 0x01u;
    bytes[16] = 1u;
    bytes[20] = (unsigned char)command_size;
    bytes[32] = 0x1Cu; bytes[33] = 0x00u; bytes[34] = 0x00u; bytes[35] = 0x80u;
    bytes[36] = (unsigned char)command_size;
    bytes[40] = 12u;
    memcpy(bytes + 44u, path, sizeof(path));
    return 32u + command_size;
}

int main(void) {
    static const char *runpaths[] = {
        "@loader_path/../Frameworks",
        "@executable_path/PlugIns",
        "/System/Library/Frameworks"
    };
    xb_macho_path_context context = {
        "/Applications/Demo.app/Contents/Frameworks/Widget.framework/Widget",
        "/Applications/Demo.app/Contents/MacOS/Demo",
        runpaths,
        3u
    };
    xb_macho_path_candidate candidates[XB_MACHO_PATH_MAX_CANDIDATES];
    uint8_t loader_image[128];
    size_t loader_image_size;
    size_t count = 0u;

    if (xb_macho_resolve_dylib_path_candidates(
            "@loader_path/../Resources/Support.dylib", &context,
            candidates, XB_MACHO_PATH_MAX_CANDIDATES, &count) !=
            XB_MACHO_PATH_OK || count != 1u ||
        strcmp(candidates[0].path,
            "/Applications/Demo.app/Contents/Frameworks/Widget.framework/../Resources/Support.dylib") != 0 ||
        candidates[0].runpath_index != UINT32_MAX)
        return 1;

    if (xb_macho_resolve_dylib_path_candidates(
            "@executable_path/Frameworks/Engine.dylib", &context,
            candidates, XB_MACHO_PATH_MAX_CANDIDATES, &count) !=
            XB_MACHO_PATH_OK || count != 1u ||
        strcmp(candidates[0].path,
            "/Applications/Demo.app/Contents/MacOS/Frameworks/Engine.dylib") != 0)
        return 2;

    if (xb_macho_resolve_dylib_path_candidates(
            "@rpath/Kit.framework/Kit", &context, candidates,
            XB_MACHO_PATH_MAX_CANDIDATES, &count) != XB_MACHO_PATH_OK ||
        count != 3u ||
        strcmp(candidates[0].path,
            "/Applications/Demo.app/Contents/Frameworks/Widget.framework/../Frameworks/Kit.framework/Kit") != 0 ||
        strcmp(candidates[1].path,
            "/Applications/Demo.app/Contents/MacOS/PlugIns/Kit.framework/Kit") != 0 ||
        strcmp(candidates[2].path,
            "/System/Library/Frameworks/Kit.framework/Kit") != 0 ||
        candidates[0].runpath_index != 0u ||
        candidates[1].runpath_index != 1u ||
        candidates[2].runpath_index != 2u)
        return 3;

    loader_image_size = make_image_with_rpath(loader_image);
    if (xb_macho_resolve_dylib_path_candidates_from_image(
            "@rpath/Kit.framework/Kit", context.loader_image_path,
            context.executable_path, loader_image, loader_image_size,
            candidates, XB_MACHO_PATH_MAX_CANDIDATES, &count) !=
            XB_MACHO_PATH_OK || count != 1u ||
        strcmp(candidates[0].path,
            "/Applications/Demo.app/Contents/Frameworks/Widget.framework/../Frameworks/Kit.framework/Kit") != 0 ||
        candidates[0].runpath_index != 0u)
        return 11;

    if (xb_macho_resolve_dylib_path_candidates(
            "/System/Library/Frameworks/Foundation.framework/Foundation",
            &context, candidates, XB_MACHO_PATH_MAX_CANDIDATES, &count) !=
            XB_MACHO_PATH_OK || count != 1u ||
        strcmp(candidates[0].path,
            "/System/Library/Frameworks/Foundation.framework/Foundation") != 0)
        return 4;

    if (!expect_failure("libBareName.dylib", &context,
                        XB_MACHO_PATH_UNSUPPORTED))
        return 5;
    if (!expect_failure("@unknown_path/Library.dylib", &context,
                        XB_MACHO_PATH_UNSUPPORTED))
        return 6;
    if (!expect_failure("@rpath/", &context, XB_MACHO_PATH_MALFORMED))
        return 7;
    {
        xb_macho_path_context no_runpaths = {
            context.loader_image_path, context.executable_path, NULL, 0u
        };
        if (!expect_failure("@rpath/Library.dylib", &no_runpaths,
                            XB_MACHO_PATH_NO_CANDIDATE))
            return 8;
    }
    {
        xb_macho_path_context no_loader = {
            NULL, context.executable_path, NULL, 0u
        };
        if (!expect_failure("@loader_path/Library.dylib", &no_loader,
                            XB_MACHO_PATH_INVALID_ARGUMENT))
            return 9;
    }
    {
        xb_macho_path_candidate small[1];
        size_t small_count = 77u;
        memset(small, 0xA5, sizeof(small));
        if (xb_macho_resolve_dylib_path_candidates(
                "@rpath/Kit.dylib", &context, small, 1u, &small_count) !=
                XB_MACHO_PATH_CAPACITY_EXCEEDED || small_count != 0u ||
            ((const unsigned char *)small)[0] != 0xA5u)
            return 10;
    }

    puts("XB9_26_MACHO_DYLIB_PATH_CANDIDATES_OK");
    return 0;
}
