#include "objc_guest_memory.h"

#include <stdio.h>
#include <string.h>
#include <windows.h>

static xb_macho_runtime_application_result g_application;
static xb_macho_runtime_application_result g_invalid_application;
static uint8_t g_root_mapping[0x2000];
static uint8_t g_dylib_mapping[0x1000];
static xb9_objc_guest_memory_space g_space;

static int xb9_expect_bytes(
    uint64_t guest_address,
    const void *expected,
    size_t size) {
    uint8_t buffer[64];
    if (size > sizeof(buffer) ||
        !xb9_objc_guest_memory_space_read(
            &g_space, guest_address, buffer, size))
        return 0;
    return memcmp(buffer, expected, size) == 0;
}

static void xb9_initialize_application(void) {
    xb_macho_runtime_application_result *app = &g_application;
    xb_macho_runtime_dependency_mapping_image *dependency;
    xb_macho_runtime_image_result *transaction_image;

    memset(app, 0, sizeof(*app));
    memset(g_root_mapping, 0, sizeof(g_root_mapping));
    memset(g_dylib_mapping, 0, sizeof(g_dylib_mapping));

    memcpy(g_root_mapping + 0x10u, "root-data", sizeof("root-data"));
    memcpy(g_root_mapping + 0x20u, "root-host", sizeof("root-host"));
    memcpy(g_dylib_mapping + 0x30u, "dylib-vm", sizeof("dylib-vm"));
    memcpy(g_dylib_mapping + 0x40u, "dylib-host", sizeof("dylib-host"));

    app->root_image.allocation = g_root_mapping;
    app->root_image.allocation_size = sizeof(g_root_mapping);
    app->root_image.minimum_vm_address = UINT64_C(0x100000000);
    app->root_image.segment_count = 2u;
    app->root_image.segments[0].vm_address = UINT64_C(0x100000000);
    app->root_image.segments[0].vm_size = UINT64_C(0x1000);
    app->root_image.segments[0].file_size = UINT64_C(0x800);
    app->root_image.segments[0].initial_protection = 1;
    app->root_image.segments[1].vm_address = UINT64_C(0x100001000);
    app->root_image.segments[1].vm_size = UINT64_C(0x1000);
    app->root_image.segments[1].file_size = UINT64_C(0x1000);
    app->root_image.segments[1].initial_protection = 4;

    app->dylibs.image_count = 1u;
    app->dylibs.transaction.status = XB_MACHO_RUNTIME_OK;
    app->dylibs.transaction.image_count = 1u;
    app->dylibs.transaction.bound_count = 1u;
    dependency = &app->dylibs.images[0];
    dependency->discovery_image_index = 1u;
    dependency->runtime_image.mapped_image.allocation = g_dylib_mapping;
    dependency->runtime_image.mapped_image.allocation_size =
        sizeof(g_dylib_mapping);
    dependency->runtime_image.mapped_image.minimum_vm_address =
        UINT64_C(0x200000000);
    dependency->runtime_image.mapped_image.segment_count = 1u;
    dependency->runtime_image.mapped_image.segments[0].vm_address =
        UINT64_C(0x200000000);
    dependency->runtime_image.mapped_image.segments[0].vm_size =
        UINT64_C(0x1000);
    dependency->runtime_image.mapped_image.segments[0].file_size =
        UINT64_C(0x800);
    dependency->runtime_image.mapped_image.segments[0].initial_protection = 1;

    transaction_image = &app->dylibs.transaction.images[0];
    transaction_image->last_lifecycle_state = XB_IMAGE_BOUND;
    transaction_image->image_handle =
        &dependency->runtime_image.mapped_image;
    transaction_image->mapped = 1u;
    transaction_image->bound = 1u;
}

static int xb9_test_application_segment_aliases(void) {
    uintptr_t root_host = (uintptr_t)(g_root_mapping + 0x20u);
    uintptr_t dylib_host = (uintptr_t)(g_dylib_mapping + 0x40u);

    xb9_objc_guest_memory_space_init(&g_space);
    if (xb9_objc_guest_memory_space_add_application(
            &g_space, &g_application) != XB9_OBJC_GUEST_MEMORY_OK)
        return 1;
    if (xb9_objc_guest_memory_space_seal(&g_space) !=
        XB9_OBJC_GUEST_MEMORY_OK)
        return 2;

    if (!xb9_expect_bytes(
            UINT64_C(0x100000010), "root-data", sizeof("root-data")) ||
        !xb9_expect_bytes(
            (uint64_t)root_host, "root-host", sizeof("root-host")))
        return 3;

    if (!xb9_expect_bytes(
            UINT64_C(0x200000030), "dylib-vm", sizeof("dylib-vm")) ||
        !xb9_expect_bytes(
            (uint64_t)dylib_host, "dylib-host", sizeof("dylib-host")))
        return 4;

    /* The root's execute-only second segment was intentionally not registered. */
    if (xb9_objc_guest_memory_space_read(
            &g_space, UINT64_C(0x100001000),
            g_root_mapping, 1u))
        return 5;

    /* A read crossing the end of one readable segment is not split into
     * multiple unchecked copies and therefore fails closed. */
    if (xb9_objc_guest_memory_space_read(
            &g_space, UINT64_C(0x100000ff0),
            g_root_mapping, 32u))
        return 6;
    return 0;
}

static int xb9_test_explicit_stack_range_and_seal(void) {
    uint8_t stack_bytes[96];
    uint8_t output[8];
    uintptr_t stack_address = (uintptr_t)stack_bytes;
    size_t index;

    xb9_objc_guest_memory_space_init(&g_space);
    for (index = 0u; index < sizeof(stack_bytes); ++index)
        stack_bytes[index] = (uint8_t)(index + 1u);

    if (xb9_objc_guest_memory_space_add_host_range(
            &g_space, stack_bytes, sizeof(stack_bytes)) !=
        XB9_OBJC_GUEST_MEMORY_OK)
        return 1;
    if (xb9_objc_guest_memory_space_read(
            &g_space, (uint64_t)(stack_address + 4u),
            output, sizeof(output)))
        return 2; /* A mutable table cannot be read before it is sealed. */

    if (xb9_objc_guest_memory_space_seal(&g_space) !=
        XB9_OBJC_GUEST_MEMORY_OK)
        return 3;
    if (!xb9_objc_guest_memory_space_read(
            &g_space, (uint64_t)(stack_address + 4u),
            output, sizeof(output)))
        return 4;
    if (memcmp(output, stack_bytes + 4u, sizeof(output)) != 0)
        return 5;

    if (xb9_objc_guest_memory_space_add_host_range(
            &g_space, stack_bytes, sizeof(stack_bytes)) !=
        XB9_OBJC_GUEST_MEMORY_ALREADY_SEALED)
        return 6;
    if (xb9_objc_guest_memory_space_read(
            &g_space, (uint64_t)(stack_address + sizeof(stack_bytes) - 4u),
            output, sizeof(output)))
        return 7;
    if (xb9_objc_guest_memory_space_read(
            &g_space, UINT64_C(0x7000), output, sizeof(output)))
        return 8;
    return 0;
}

static int xb9_test_application_build_is_atomic(void) {
    xb9_objc_guest_memory_space space;
    g_invalid_application = g_application;
    g_invalid_application.dylibs.transaction.images[0].image_handle = NULL;

    xb9_objc_guest_memory_space_init(&space);
    if (xb9_objc_guest_memory_space_add_application(
            &space, &g_invalid_application) !=
        XB9_OBJC_GUEST_MEMORY_MALFORMED_APPLICATION)
        return 1;
    if (space.region_count != 0u || space.sealed != 0u)
        return 2;
    return 0;
}

static int xb9_test_overlap_and_overflow_rejected(void) {
    xb9_objc_guest_memory_space space;
    uint8_t host_range[0x200];

    xb9_objc_guest_memory_space_init(&space);
    if (xb9_objc_guest_memory_space_add_region(
            &space, UINT64_C(0x1000), (uintptr_t)host_range, 0x100u) !=
        XB9_OBJC_GUEST_MEMORY_OK)
        return 1;
    if (xb9_objc_guest_memory_space_add_region(
            &space, UINT64_C(0x1080), (uintptr_t)(host_range + 0x100u), 0x100u) !=
        XB9_OBJC_GUEST_MEMORY_REGION_OVERLAP)
        return 2;
    if (xb9_objc_guest_memory_space_add_region(
            &space, UINT64_MAX - UINT64_C(7), (uintptr_t)host_range, 16u) !=
        XB9_OBJC_GUEST_MEMORY_ADDRESS_OVERFLOW)
        return 3;
    if (xb9_objc_guest_memory_space_add_region(
            &space, UINT64_C(0x2000), UINTPTR_MAX - (uintptr_t)7u, 16u) !=
        XB9_OBJC_GUEST_MEMORY_ADDRESS_OVERFLOW)
        return 4;
    return 0;
}

static int xb9_test_unreadable_host_range_rejected(void) {
    xb9_objc_guest_memory_space space;
    SYSTEM_INFO system_info;
    DWORD old_protection = 0u;
    void *reserved;
    void *no_access;

    xb9_objc_guest_memory_space_init(&space);
    GetSystemInfo(&system_info);
    reserved = VirtualAlloc(
        NULL, system_info.dwPageSize, MEM_RESERVE, PAGE_NOACCESS);
    if (reserved == NULL) return 1;
    if (xb9_objc_guest_memory_space_add_host_range(
            &space, reserved, (size_t)system_info.dwPageSize) !=
        XB9_OBJC_GUEST_MEMORY_UNREADABLE) {
        (void)VirtualFree(reserved, 0u, MEM_RELEASE);
        return 2;
    }
    if (!VirtualFree(reserved, 0u, MEM_RELEASE))
        return 3;

    no_access = VirtualAlloc(
        NULL, system_info.dwPageSize, MEM_RESERVE | MEM_COMMIT,
        PAGE_READWRITE);
    if (no_access == NULL) return 4;
    if (!VirtualProtect(
            no_access, system_info.dwPageSize, PAGE_NOACCESS,
            &old_protection)) {
        (void)VirtualFree(no_access, 0u, MEM_RELEASE);
        return 5;
    }

    if (xb9_objc_guest_memory_space_add_host_range(
            &space, no_access, (size_t)system_info.dwPageSize) !=
        XB9_OBJC_GUEST_MEMORY_UNREADABLE) {
        (void)VirtualFree(no_access, 0u, MEM_RELEASE);
        return 6;
    }
    if (!VirtualFree(no_access, 0u, MEM_RELEASE))
        return 7;
    return 0;
}

int main(void) {
    int result;
    xb9_initialize_application();

    result = xb9_test_application_segment_aliases();
    if (result != 0) return 10 + result;
    result = xb9_test_explicit_stack_range_and_seal();
    if (result != 0) return 30 + result;
    result = xb9_test_application_build_is_atomic();
    if (result != 0) return 50 + result;
    result = xb9_test_overlap_and_overflow_rejected();
    if (result != 0) return 70 + result;
    result = xb9_test_unreadable_host_range_rejected();
    if (result != 0) return 90 + result;

    puts("XB9_126_ROOT_AND_DYLIB_VM_HOST_SEGMENTS_REGISTERED_OK");
    puts("XB9_126_EXECUTE_ONLY_AND_CROSS_SEGMENT_READS_REJECTED_OK");
    puts("XB9_126_EXPLICIT_STACK_RANGE_READABLE_AFTER_SEAL_OK");
    puts("XB9_126_APPLICATION_RANGE_BUILD_FAILURE_IS_ATOMIC_OK");
    puts("XB9_126_REGION_OVERLAP_AND_ADDRESS_OVERFLOW_REJECTED_OK");
    puts("XB9_126_UNCOMMITTED_OR_NOACCESS_HOST_RANGES_REJECTED_OK");
    return 0;
}
