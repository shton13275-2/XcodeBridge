#include "macho_dylib_metadata.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void put32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static size_t make_fixture(uint8_t *b, int malformed_name, int bad_offset) {
    const char name[] = "/usr/lib/libFixture.dylib";
    const size_t command_size = 24u + sizeof(name);
    memset(b, 0, 128u);
    put32(b, UINT32_C(0xFEEDFACF));
    put32(b + 4u, UINT32_C(0x01000007));
    put32(b + 16u, 1u);
    put32(b + 20u, (uint32_t)((command_size + 3u) & ~3u));
    put32(b + 32u, 0x0Cu);
    put32(b + 36u, (uint32_t)((command_size + 3u) & ~3u));
    put32(b + 40u, bad_offset ? 0xFFFFFFF0u : 24u);
    put32(b + 44u, 123u);
    put32(b + 48u, 0x10002u);
    put32(b + 52u, 0x10000u);
    if (!malformed_name) memcpy(b + 56u, name, sizeof(name));
    return 32u + ((command_size + 3u) & ~3u);
}

static size_t make_rpath_fixture(uint8_t *b, int bad_offset) {
    const char first[] = "@loader_path/../Frameworks";
    const char second[] = "@executable_path/PlugIns";
    const size_t first_size = (12u + sizeof(first) + 3u) & ~(size_t)3u;
    const size_t second_size = (12u + sizeof(second) + 3u) & ~(size_t)3u;
    memset(b, 0, 128u);
    put32(b, UINT32_C(0xFEEDFACF));
    put32(b + 4u, UINT32_C(0x01000007));
    put32(b + 16u, 2u);
    put32(b + 20u, (uint32_t)(first_size + second_size));
    put32(b + 32u, UINT32_C(0x8000001C));
    put32(b + 36u, (uint32_t)first_size);
    put32(b + 40u, bad_offset ? UINT32_C(0xFFFFFFF0) : 12u);
    memcpy(b + 44u, first, sizeof(first));
    put32(b + 32u + first_size, UINT32_C(0x8000001C));
    put32(b + 36u + first_size, (uint32_t)second_size);
    put32(b + 40u + first_size, 12u);
    memcpy(b + 44u + first_size, second, sizeof(second));
    return 32u + first_size + second_size;
}

int main(void) {
    uint8_t bytes[128];
    xb_dylib_dependency deps[2];
    size_t count = 99u, size;
    xb_dylib_metadata_status status;

    size = make_fixture(bytes, 0, 0);
    status = xb_macho_inspect_dylib_metadata(bytes, size, deps, 2u, &count);
    if (status != XB_DYLIB_METADATA_OK || count != 1u ||
        strcmp(deps[0].install_name, "/usr/lib/libFixture.dylib") != 0 ||
        deps[0].timestamp != 123u || deps[0].current_version != 0x10002u ||
        deps[0].compatibility_version != 0x10000u) return 1;

    size = make_fixture(bytes, 1, 0);
    if (xb_macho_inspect_dylib_metadata(bytes, size, deps, 2u, &count) !=
            XB_DYLIB_METADATA_MALFORMED || count != 0u) return 2;

    size = make_fixture(bytes, 0, 1);
    if (xb_macho_inspect_dylib_metadata(bytes, size, deps, 2u, &count) !=
            XB_DYLIB_METADATA_MALFORMED || count != 0u) return 3;

    size = make_fixture(bytes, 0, 0);
    if (xb_macho_inspect_dylib_metadata(bytes, size, deps, 0u, &count) !=
            XB_DYLIB_METADATA_CAPACITY_EXCEEDED || count != 0u) return 4;

    {
        char runpaths[2][XB_DYLIB_METADATA_NAME_CAPACITY];
        char untouched[1][XB_DYLIB_METADATA_NAME_CAPACITY];
        size_t rpath_count = 99u;
        size = make_rpath_fixture(bytes, 0);
        if (xb_macho_inspect_rpaths(bytes, size, runpaths, 2u,
                &rpath_count) != XB_DYLIB_METADATA_OK || rpath_count != 2u ||
            strcmp(runpaths[0], "@loader_path/../Frameworks") != 0 ||
            strcmp(runpaths[1], "@executable_path/PlugIns") != 0)
            return 5;
        memset(untouched, 0xA5, sizeof(untouched));
        if (xb_macho_inspect_rpaths(bytes, size, untouched, 1u,
                &rpath_count) != XB_DYLIB_METADATA_CAPACITY_EXCEEDED ||
            rpath_count != 0u || ((const unsigned char *)untouched)[0] != 0xA5u)
            return 6;
        size = make_rpath_fixture(bytes, 1);
        if (xb_macho_inspect_rpaths(bytes, size, runpaths, 2u,
                &rpath_count) != XB_DYLIB_METADATA_MALFORMED ||
            rpath_count != 0u)
            return 7;
    }

    puts("XB9_19_DYLIB_METADATA_OK");
    return 0;
}
