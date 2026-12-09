#include "objc_selrefs_reader.h"

#include <stdio.h>
#include <string.h>

#define FIXTURE_SIZE 4096u
#define VM_BASE UINT64_C(0x100000000)

static void put16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8u);
}
static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8u);
    p[2] = (uint8_t)(v >> 16u);
    p[3] = (uint8_t)(v >> 24u);
}
static void put64(uint8_t *p, uint64_t v) {
    put32(p, (uint32_t)v);
    put32(p + 4u, (uint32_t)(v >> 32u));
}
static void put_name(uint8_t *p, const char *name) {
    size_t n = strlen(name);
    memset(p, 0, 16u);
    if (n > 16u) n = 16u;
    memcpy(p, name, n);
}
static void make_fixture(uint8_t bytes[FIXTURE_SIZE], int chained) {
    const uint32_t segment_command_size = 72u + 80u;
    const uint32_t fixup_command_size = chained ? 16u : 0u;
    const uint32_t command_bytes = segment_command_size + fixup_command_size;
    uint8_t *segment = bytes + 32u;
    memset(bytes, 0, FIXTURE_SIZE);
    put32(bytes, UINT32_C(0xFEEDFACF));
    put32(bytes + 4u, UINT32_C(0x01000007));
    put32(bytes + 12u, 2u);
    put32(bytes + 16u, chained ? 2u : 1u);
    put32(bytes + 20u, command_bytes);

    put32(segment, UINT32_C(0x19));
    put32(segment + 4u, segment_command_size);
    put_name(segment + 8u, "__TEXT");
    put64(segment + 24u, VM_BASE);
    put64(segment + 32u, FIXTURE_SIZE);
    put64(segment + 40u, 0u);
    put64(segment + 48u, FIXTURE_SIZE);
    put32(segment + 56u, 7u);
    put32(segment + 60u, 3u);
    put32(segment + 64u, 1u);
    put_name(segment + 72u, "__objc_selrefs");
    put_name(segment + 88u, "__TEXT");
    put64(segment + 104u, VM_BASE + 0x400u);
    put64(segment + 112u, 16u);
    put32(segment + 120u, 0x400u);
    put32(segment + 136u, 5u);

    if (chained) {
        uint8_t *command = segment + segment_command_size;
        uint8_t *payload = bytes + 0xC00u;
        put32(command, UINT32_C(0x80000034));
        put32(command + 4u, fixup_command_size);
        put32(command + 8u, 0xC00u);
        put32(command + 12u, 60u);
        put32(payload, 0u);
        put32(payload + 4u, 28u);
        put32(payload + 8u, 0u);
        put32(payload + 12u, 0u);
        put32(payload + 16u, 0u);
        put32(payload + 20u, 1u);
        put32(payload + 24u, 0u);
        put32(payload + 28u, 1u);
        put32(payload + 32u, 8u);
        put32(payload + 36u, 24u);
        put16(payload + 40u, 4096u);
        put16(payload + 42u, 6u);
        put64(payload + 44u, 0u);
        put32(payload + 52u, 0u);
        put16(payload + 56u, 1u);
        put16(payload + 58u, 0x400u);
        put64(bytes + 0x400u, UINT64_C(0x500u) | (UINT64_C(2) << 51u));
        put64(bytes + 0x408u, UINT64_C(0x510u));
    } else {
        put64(bytes + 0x400u, VM_BASE + 0x500u);
        put64(bytes + 0x408u, VM_BASE + 0x510u);
    }
    memcpy(bytes + 0x500u, "copy", sizeof("copy"));
    memcpy(bytes + 0x510u, "alloc", sizeof("alloc"));
}

static int test_direct_inventory(void) {
    uint8_t bytes[FIXTURE_SIZE];
    xb9_objc_metadata_selref refs[4];
    size_t count = 0u;
    make_fixture(bytes, 0);
    memset(refs, 0, sizeof(refs));
    if (xb9_objc_metadata_inspect_selrefs_macho(
            bytes, sizeof(bytes), refs, 4u, &count) != XB9_OBJC_METADATA_OK ||
        count != 2u)
        return 1;
    if (refs[0].slot_vm_address != VM_BASE + 0x400u ||
        refs[0].selector_vm_address != VM_BASE + 0x500u ||
        strcmp(refs[0].selector, "copy") != 0 ||
        refs[1].slot_vm_address != VM_BASE + 0x408u ||
        refs[1].selector_vm_address != VM_BASE + 0x510u ||
        strcmp(refs[1].selector, "alloc") != 0)
        return 2;
    return 0;
}

static int test_chained_rebase_inventory(void) {
    uint8_t bytes[FIXTURE_SIZE];
    xb9_objc_metadata_selref refs[4];
    size_t count = 0u;
    make_fixture(bytes, 1);
    if (xb9_objc_metadata_inspect_selrefs_macho(
            bytes, sizeof(bytes), refs, 4u, &count) != XB9_OBJC_METADATA_OK ||
        count != 2u ||
        refs[0].selector_vm_address != VM_BASE + 0x500u ||
        refs[1].selector_vm_address != VM_BASE + 0x510u)
        return 1;
    return 0;
}

static int test_failure_is_atomic(void) {
    uint8_t bytes[FIXTURE_SIZE];
    xb9_objc_metadata_selref refs[1];
    size_t count = 77u;
    make_fixture(bytes, 0);
    memset(&refs[0], 0, sizeof(refs[0]));
    refs[0].slot_vm_address = UINT64_C(0x12345678);
    if (xb9_objc_metadata_inspect_selrefs_macho(
            bytes, sizeof(bytes), refs, 1u, &count) !=
            XB9_OBJC_METADATA_CAPACITY_EXCEEDED ||
        count != 0u ||
        refs[0].slot_vm_address != UINT64_C(0x12345678))
        return 1;
    make_fixture(bytes, 0);
    put64(bytes + 0x408u, UINT64_C(0xDEADBEEF));
    count = 77u;
    if (xb9_objc_metadata_inspect_selrefs_macho(
            bytes, sizeof(bytes), refs, 1u, &count) !=
            XB9_OBJC_METADATA_UNSUPPORTED_FORMAT ||
        count != 0u ||
        refs[0].slot_vm_address != UINT64_C(0x12345678))
        return 2;
    return 0;
}

int main(void) {
    int result = test_direct_inventory();
    if (result != 0) return 10 + result;
    result = test_chained_rebase_inventory();
    if (result != 0) return 20 + result;
    result = test_failure_is_atomic();
    if (result != 0) return 30 + result;
    puts("XB9_123_DIRECT_OBJC_SELREFS_ENUMERATION_OK");
    puts("XB9_123_CHAINED_FIXUP_SELREFS_ENUMERATION_OK");
    puts("XB9_123_SELREFS_CAPACITY_AND_TARGET_VALIDATION_OK");
    return 0;
}
