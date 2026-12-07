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

    puts("XB9_19_DYLIB_METADATA_OK");
    return 0;
}
