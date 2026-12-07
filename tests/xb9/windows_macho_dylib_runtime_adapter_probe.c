#include "macho_dylib_runtime_adapter.h"
#include "macho_runtime_chained_binding.h"
#include "macho_runtime_classic_binding.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FIXTURE_FILE_SIZE 0x3000u
#define FIXTURE_COMMAND_OFFSET 32u
#define FIXTURE_SEGMENT_SIZE 72u
#define FIXTURE_TEXT_VM UINT64_C(0x100000000)
#define FIXTURE_DATA_VM (FIXTURE_TEXT_VM + UINT64_C(0x1000))
#define LC_SEGMENT_64 UINT32_C(0x19)
#define LC_ID_DYLIB UINT32_C(0x0D)
#define LC_DYLD_CHAINED_FIXUPS UINT32_C(0x80000034)
#define LC_LOAD_DYLIB UINT32_C(0x0000000C)
#define LC_SYMTAB UINT32_C(0x00000002)

static void put16(uint8_t *bytes, size_t offset, uint16_t value) {
    bytes[offset] = (uint8_t)value;
    bytes[offset + 1u] = (uint8_t)(value >> 8u);
}

static void put32(uint8_t *bytes, size_t offset, uint32_t value) {
    bytes[offset] = (uint8_t)value;
    bytes[offset + 1u] = (uint8_t)(value >> 8u);
    bytes[offset + 2u] = (uint8_t)(value >> 16u);
    bytes[offset + 3u] = (uint8_t)(value >> 24u);
}

static void put64(uint8_t *bytes, size_t offset, uint64_t value) {
    put32(bytes, offset, (uint32_t)value);
    put32(bytes, offset + 4u, (uint32_t)(value >> 32u));
}

static size_t add_segment(uint8_t *bytes, size_t cursor, const char *name,
                          uint64_t vm_address, uint64_t file_offset,
                          int32_t protection) {
    size_t i;
    put32(bytes, cursor, LC_SEGMENT_64);
    put32(bytes, cursor + 4u, FIXTURE_SEGMENT_SIZE);
    for (i = 0u; i < strlen(name) && i < 16u; ++i)
        bytes[cursor + 8u + i] = (uint8_t)name[i];
    put64(bytes, cursor + 24u, vm_address);
    put64(bytes, cursor + 32u, UINT64_C(0x1000));
    put64(bytes, cursor + 40u, file_offset);
    put64(bytes, cursor + 48u, UINT64_C(0x1000));
    put32(bytes, cursor + 56u, (uint32_t)protection);
    put32(bytes, cursor + 60u, (uint32_t)protection);
    put32(bytes, cursor + 64u, 0u);
    put32(bytes, cursor + 68u, 0u);
    return cursor + FIXTURE_SEGMENT_SIZE;
}

static size_t add_install_name(uint8_t *bytes, size_t cursor,
                               const char *install_name) {
    size_t name_size = strlen(install_name) + 1u;
    size_t command_size = (24u + name_size + 3u) & ~(size_t)3u;
    put32(bytes, cursor, LC_ID_DYLIB);
    put32(bytes, cursor + 4u, (uint32_t)command_size);
    put32(bytes, cursor + 8u, 24u);
    put32(bytes, cursor + 12u, 1u);
    put32(bytes, cursor + 16u, UINT32_C(0x10000));
    put32(bytes, cursor + 20u, UINT32_C(0x10000));
    memcpy(bytes + cursor + 24u, install_name, name_size);
    return cursor + command_size;
}

static size_t build_fixture(uint8_t *bytes, uint64_t base,
                            const char *install_name, uint8_t marker) {
    size_t cursor = FIXTURE_COMMAND_OFFSET;

    memset(bytes, 0, FIXTURE_FILE_SIZE);
    put32(bytes, 0u, UINT32_C(0xFEEDFACF));
    put32(bytes, 4u, UINT32_C(0x01000007));
    put32(bytes, 8u, 3u);
    put32(bytes, 12u, 6u);

    cursor = add_segment(bytes, cursor, "__TEXT", base, 0u, 5);
    cursor = add_segment(bytes, cursor, "__DATA",
                         base + UINT64_C(0x1000), UINT64_C(0x1000), 3);
    cursor = add_install_name(bytes, cursor, install_name);

    put32(bytes, 16u, 3u);
    put32(bytes, 20u, (uint32_t)(cursor - FIXTURE_COMMAND_OFFSET));
    bytes[0x400u] = marker;
    bytes[0x1000u] = (uint8_t)(marker + 1u);
    return FIXTURE_FILE_SIZE;
}

static size_t build_chained_rebase_fixture(
    uint8_t *bytes, uint64_t base, const char *install_name) {
    const size_t payload = 0x2080u;
    size_t cursor = FIXTURE_COMMAND_OFFSET;

    memset(bytes, 0, FIXTURE_FILE_SIZE);
    put32(bytes, 0u, UINT32_C(0xFEEDFACF));
    put32(bytes, 4u, UINT32_C(0x01000007));
    put32(bytes, 8u, 3u);
    put32(bytes, 12u, 6u);

    cursor = add_segment(bytes, cursor, "__TEXT", base, 0u, 5);
    cursor = add_segment(bytes, cursor, "__DATA",
                         base + UINT64_C(0x1000), UINT64_C(0x1000), 3);
    cursor = add_segment(bytes, cursor, "__LINKEDIT",
                         base + UINT64_C(0x2000), UINT64_C(0x2000), 1);
    cursor = add_install_name(bytes, cursor, install_name);
    put32(bytes, cursor, LC_DYLD_CHAINED_FIXUPS);
    put32(bytes, cursor + 4u, 16u);
    put32(bytes, cursor + 8u, (uint32_t)payload);
    put32(bytes, cursor + 12u, 68u);
    cursor += 16u;

    put32(bytes, 16u, 5u);
    put32(bytes, 20u, (uint32_t)(cursor - FIXTURE_COMMAND_OFFSET));

    /* version 0 chained fixups; three segment slots, DATA has one chain. */
    put32(bytes, payload, 0u);
    put32(bytes, payload + 4u, 28u);
    put32(bytes, payload + 8u, 0u);
    put32(bytes, payload + 12u, 0u);
    put32(bytes, payload + 16u, 0u);
    put32(bytes, payload + 20u, 1u);
    put32(bytes, payload + 24u, 0u);
    put32(bytes, payload + 28u, 3u);
    put32(bytes, payload + 32u, 0u);
    put32(bytes, payload + 36u, 16u);
    put32(bytes, payload + 40u, 0u);
    put32(bytes, payload + 44u, 24u);
    put16(bytes, payload + 48u, 4096u);
    put16(bytes, payload + 50u, 6u);
    put64(bytes, payload + 52u, UINT64_C(0x1000));
    put32(bytes, payload + 60u, 0u);
    put16(bytes, payload + 64u, 1u);
    put16(bytes, payload + 66u, 0x20u);

    /* DATA+0x20 rebases to __TEXT+0x400. */
    put64(bytes, 0x1020u, UINT64_C(0x400));
    bytes[0x400u] = 0xC7u;
    return FIXTURE_FILE_SIZE;
}

static int expect_protection(const void *address, DWORD expected) {
    MEMORY_BASIC_INFORMATION information;
    SIZE_T queried = VirtualQuery(address, &information, sizeof(information));
    return queried == sizeof(information) &&
           information.State == MEM_COMMIT &&
           information.Protect == expected;
}

static int test_chained_rebase_apply(
    const xb_macho_runtime_ops *ops) {
    uint8_t bytes[FIXTURE_FILE_SIZE];
    xb_macho_dylib_runtime_image image;
    xb_macho_runtime_image_spec spec;
    xb_macho_runtime_result result;
    xb_macho_runtime_status status;
    uint64_t actual_value = 0u;
    void *destination;
    void *expected_target;
    uint64_t base = UINT64_C(0x300000000);

    (void)build_chained_rebase_fixture(
        bytes, base, "@rpath/libChainedRebase.dylib");
    if (xb_macho_dylib_runtime_image_prepare(
            &image, bytes, sizeof(bytes)) != XB_MACHO_DYLIB_MAP_OK ||
        image.validated_plan.chained_pointer_count != 1u ||
        image.validated_plan.chained_bind_count != 0u ||
        image.validated_plan.chained_rebase_count != 1u ||
        image.validated_plan.chained_text_vm_address != base)
        return 0;

    spec.install_name = "@rpath/libChainedRebase.dylib";
    spec.user_context = &image;
    status = xb_macho_run_load_transaction(
        &spec, 1u, NULL, 0u, ops, NULL, &result);
    if (status != XB_MACHO_RUNTIME_OK ||
        result.validated_count != 1u ||
        result.mapped_count != 1u ||
        result.bound_count != 1u ||
        result.mapped_after_return_count != 1u ||
        result.images[0].last_lifecycle_state != XB_IMAGE_BOUND ||
        image.mapped_image.allocation == NULL ||
        image.chained_rebases_applied == 0)
        return 0;

    destination = xb_macho_dylib_vm_address_to_host(
        &image.mapped_image, base + UINT64_C(0x1020));
    expected_target = xb_macho_dylib_vm_address_to_host(
        &image.mapped_image, base + UINT64_C(0x400));
    if (destination == NULL || expected_target == NULL)
        return 0;
    memcpy(&actual_value, destination, sizeof(actual_value));
    if (actual_value != (uint64_t)(uintptr_t)expected_target ||
        !expect_protection(
            xb_macho_dylib_vm_address_to_host(
                &image.mapped_image, base + UINT64_C(0x400)),
            PAGE_EXECUTE_READ) ||
        !expect_protection(
            xb_macho_dylib_vm_address_to_host(
                &image.mapped_image, base + UINT64_C(0x1020)),
            PAGE_READWRITE) ||
        !expect_protection(
            xb_macho_dylib_vm_address_to_host(
                &image.mapped_image, base + UINT64_C(0x2020)),
            PAGE_READONLY))
        return 0;

    return xb_macho_dylib_runtime_image_release(&image);
}

static size_t add_load_dylib(
    uint8_t *bytes, size_t cursor, const char *install_name) {
    size_t name_size = strlen(install_name) + 1u;
    size_t command_size = (24u + name_size + 3u) & ~(size_t)3u;
    put32(bytes, cursor, LC_LOAD_DYLIB);
    put32(bytes, cursor + 4u, (uint32_t)command_size);
    put32(bytes, cursor + 8u, 24u);
    put32(bytes, cursor + 12u, 1u);
    put32(bytes, cursor + 16u, UINT32_C(0x10000));
    put32(bytes, cursor + 20u, UINT32_C(0x10000));
    memcpy(bytes + cursor + 24u, install_name, name_size);
    return cursor + command_size;
}

static size_t add_symtab_command(uint8_t *bytes, size_t cursor) {
    put32(bytes, cursor, LC_SYMTAB);
    put32(bytes, cursor + 4u, 24u);
    put32(bytes, cursor + 8u, UINT32_C(0x2800));
    put32(bytes, cursor + 12u, 1u);
    put32(bytes, cursor + 16u, UINT32_C(0x2810));
    put32(bytes, cursor + 20u, 32u);
    return cursor + 24u;
}

static size_t build_chained_export_target(
    uint8_t *bytes, uint64_t base, const char *install_name) {
    size_t cursor = FIXTURE_COMMAND_OFFSET;
    const char symbol_name[] = "_chained_symbol";

    memset(bytes, 0, FIXTURE_FILE_SIZE);
    put32(bytes, 0u, UINT32_C(0xFEEDFACF));
    put32(bytes, 4u, UINT32_C(0x01000007));
    put32(bytes, 8u, 3u);
    put32(bytes, 12u, 6u);

    cursor = add_segment(bytes, cursor, "__TEXT", base, 0u, 5);
    cursor = add_segment(bytes, cursor, "__DATA",
                         base + UINT64_C(0x1000), UINT64_C(0x1000), 3);
    cursor = add_segment(bytes, cursor, "__LINKEDIT",
                         base + UINT64_C(0x2000), UINT64_C(0x2000), 1);
    cursor = add_install_name(bytes, cursor, install_name);
    cursor = add_symtab_command(bytes, cursor);

    put32(bytes, 16u, 5u);
    put32(bytes, 20u, (uint32_t)(cursor - FIXTURE_COMMAND_OFFSET));

    /* One external N_SECT symbol at __TEXT+0x400. */
    put32(bytes, 0x2800u, 1u);
    bytes[0x2804u] = UINT8_C(0x0F); /* N_SECT | N_EXT */
    bytes[0x2805u] = 1u;
    put64(bytes, 0x2808u, base + UINT64_C(0x400));
    bytes[0x2810u] = 0u;
    memcpy(bytes + 0x2811u, symbol_name, sizeof(symbol_name));
    bytes[0x400u] = UINT8_C(0xCC);
    return FIXTURE_FILE_SIZE;
}

static size_t build_chained_bind_importer(
    uint8_t *bytes, uint64_t base,
    const char *install_name, const char *dependency_name) {
    const size_t payload = 0x2080u;
    const char symbol_name[] = "_chained_symbol";
    size_t cursor = FIXTURE_COMMAND_OFFSET;
    size_t payload_size = 76u + sizeof(symbol_name);

    memset(bytes, 0, FIXTURE_FILE_SIZE);
    put32(bytes, 0u, UINT32_C(0xFEEDFACF));
    put32(bytes, 4u, UINT32_C(0x01000007));
    put32(bytes, 8u, 3u);
    put32(bytes, 12u, 6u);
    cursor = add_segment(bytes, cursor, "__TEXT", base, 0u, 5);
    cursor = add_segment(bytes, cursor, "__DATA",
                         base + UINT64_C(0x1000), UINT64_C(0x1000), 3);
    cursor = add_segment(bytes, cursor, "__LINKEDIT",
                         base + UINT64_C(0x2000), UINT64_C(0x2000), 1);
    cursor = add_install_name(bytes, cursor, install_name);
    cursor = add_load_dylib(bytes, cursor, dependency_name);
    put32(bytes, cursor, LC_DYLD_CHAINED_FIXUPS);
    put32(bytes, cursor + 4u, 16u);
    put32(bytes, cursor + 8u, (uint32_t)payload);
    put32(bytes, cursor + 12u, (uint32_t)payload_size);
    cursor += 16u;

    put32(bytes, 16u, 6u);
    put32(bytes, 20u, (uint32_t)(cursor - FIXTURE_COMMAND_OFFSET));

    /* version 0; segment 1 (__DATA) contains one format-6 chain. */
    put32(bytes, payload, 0u);
    put32(bytes, payload + 4u, 28u);
    put32(bytes, payload + 8u, 68u);
    put32(bytes, payload + 12u, 76u);
    put32(bytes, payload + 16u, 1u);
    put32(bytes, payload + 20u, 2u); /* DYLD_CHAINED_IMPORT_ADDEND */
    put32(bytes, payload + 24u, 0u);
    put32(bytes, payload + 28u, 3u);
    put32(bytes, payload + 32u, 0u);
    put32(bytes, payload + 36u, 16u);
    put32(bytes, payload + 40u, 0u);
    put32(bytes, payload + 44u, 24u);
    put16(bytes, payload + 48u, 4096u);
    put16(bytes, payload + 50u, 6u);
    put64(bytes, payload + 52u, UINT64_C(0x1000));
    put32(bytes, payload + 60u, 0u);
    put16(bytes, payload + 64u, 1u);
    put16(bytes, payload + 66u, 0x20u);

    put32(bytes, payload + 68u, 1u); /* dependency ordinal 1 */
    put32(bytes, payload + 72u, UINT32_MAX); /* import addend -1 */
    memcpy(bytes + payload + 76u, symbol_name, sizeof(symbol_name));

    /*
     * One chain contains both fixup kinds. First rebase DATA+0x20 to the
     * importer's own __TEXT+0x400; NEXT=2 advances eight bytes to the bind.
     */
    put64(bytes, 0x1020u,
          UINT64_C(0x400) | (UINT64_C(2) << 51u));
    /* Bind import 0 at DATA+0x28, import addend -1, inline addend +2. */
    put64(bytes, 0x1028u,
          (UINT64_C(1) << 63u) | (UINT64_C(2) << 24u));
    return FIXTURE_FILE_SIZE;
}

static int test_chained_bind_dependency(
    const xb_macho_runtime_ops *ops) {
    uint8_t target_bytes[FIXTURE_FILE_SIZE];
    uint8_t importer_bytes[FIXTURE_FILE_SIZE];
    xb_macho_dylib_runtime_image target_runtime;
    xb_macho_dylib_runtime_image importer_runtime;
    xb_macho_runtime_discovered_image discovered[2];
    xb_macho_classic_binding_image binding_images[2];
    xb_macho_classic_binding_context binding_context;
    xb_macho_runtime_image_spec specs[2];
    xb_dyld_graph_edge edge;
    xb_macho_runtime_result result;
    xb_macho_runtime_status status;
    const uint64_t target_base = UINT64_C(0x400000000);
    const uint64_t importer_base = UINT64_C(0x500000000);
    void *rebase_destination;
    void *bind_destination;
    void *own_target;
    void *target_symbol;
    uint64_t actual_rebase = 0u;
    uint64_t actual_bind = 0u;

    (void)build_chained_export_target(
        target_bytes, target_base, "@rpath/libChainedTarget.dylib");
    (void)build_chained_bind_importer(
        importer_bytes, importer_base,
        "@rpath/libChainedImporter.dylib",
        "@rpath/libChainedTarget.dylib");

    if (xb_macho_dylib_runtime_image_prepare(
            &target_runtime, target_bytes, sizeof(target_bytes)) !=
            XB_MACHO_DYLIB_MAP_OK ||
        xb_macho_dylib_runtime_image_prepare(
            &importer_runtime, importer_bytes, sizeof(importer_bytes)) !=
            XB_MACHO_DYLIB_MAP_OK ||
        importer_runtime.validated_plan.dependency_count != 1u ||
        importer_runtime.validated_plan.chained_pointer_count != 2u ||
        importer_runtime.validated_plan.chained_bind_count != 1u ||
        importer_runtime.validated_plan.chained_rebase_count != 1u)
        return 0;

    memset(discovered, 0, sizeof(discovered));
    memcpy(discovered[0].install_name,
           "@rpath/libChainedTarget.dylib",
           sizeof("@rpath/libChainedTarget.dylib"));
    memcpy(discovered[1].install_name,
           "@rpath/libChainedImporter.dylib",
           sizeof("@rpath/libChainedImporter.dylib"));
    discovered[0].dependency_count = 0u;
    discovered[1].dependency_count = 1u;
    memcpy(discovered[1].dependencies[0].install_name,
           "@rpath/libChainedTarget.dylib",
           sizeof("@rpath/libChainedTarget.dylib"));
    discovered[1].dependencies[0].load_command = LC_LOAD_DYLIB;
    discovered[1].dependencies[0].resolved_image_index = 1u;
    discovered[1].dependencies[0].state =
        XB_MACHO_RUNTIME_DEPENDENCY_RESOLVED;

    binding_images[0].discovery_image_index = 1u;
    binding_images[0].discovery_image = &discovered[0];
    binding_images[0].runtime_image = &target_runtime;
    binding_images[1].discovery_image_index = 2u;
    binding_images[1].discovery_image = &discovered[1];
    binding_images[1].runtime_image = &importer_runtime;
    binding_context.images = binding_images;
    binding_context.image_count = 2u;

    specs[0].install_name = "@rpath/libChainedTarget.dylib";
    specs[0].user_context = &target_runtime;
    specs[1].install_name = "@rpath/libChainedImporter.dylib";
    specs[1].user_context = &importer_runtime;
    edge.dependent_index = 1u;
    edge.dependency_index = 0u;

    status = xb_macho_run_load_transaction(
        specs, 2u, &edge, 1u, ops, &binding_context, &result);
    if (status != XB_MACHO_RUNTIME_OK ||
        result.bound_count != 2u ||
        result.dependency_order[0] != 0u ||
        result.dependency_order[1] != 1u ||
        target_runtime.chained_binds_applied == 0 ||
        importer_runtime.chained_binds_applied == 0)
        return 0;

    rebase_destination = xb_macho_dylib_vm_address_to_host(
        &importer_runtime.mapped_image, importer_base + UINT64_C(0x1020));
    bind_destination = xb_macho_dylib_vm_address_to_host(
        &importer_runtime.mapped_image, importer_base + UINT64_C(0x1028));
    own_target = xb_macho_dylib_vm_address_to_host(
        &importer_runtime.mapped_image, importer_base + UINT64_C(0x400));
    target_symbol = xb_macho_dylib_vm_address_to_host(
        &target_runtime.mapped_image, target_base + UINT64_C(0x400));
    if (rebase_destination == NULL || bind_destination == NULL ||
        own_target == NULL || target_symbol == NULL)
        return 0;
    memcpy(&actual_rebase, rebase_destination, sizeof(actual_rebase));
    memcpy(&actual_bind, bind_destination, sizeof(actual_bind));

    /* Rebase first, then (export address - 1 import addend) + 2 inline. */
    if (actual_rebase != (uint64_t)(uintptr_t)own_target ||
        actual_bind != (uint64_t)(uintptr_t)target_symbol + 1u)
        return 0;

    return xb_macho_dylib_runtime_image_release(&importer_runtime) &&
           xb_macho_dylib_runtime_image_release(&target_runtime);
}

static void add_unsupported_chained_fixups(uint8_t *bytes) {
    size_t command_end = FIXTURE_COMMAND_OFFSET +
        (size_t)(bytes[20u] | ((uint32_t)bytes[21u] << 8u) |
                 ((uint32_t)bytes[22u] << 16u) |
                 ((uint32_t)bytes[23u] << 24u));
    put32(bytes, command_end, LC_DYLD_CHAINED_FIXUPS);
    put32(bytes, command_end + 4u, 16u);
    put32(bytes, command_end + 8u, UINT32_C(0x2800));
    put32(bytes, command_end + 12u, 4u);
    put32(bytes, 16u, 4u);
    put32(bytes, 20u, (uint32_t)(command_end + 16u - FIXTURE_COMMAND_OFFSET));
}

int main(void) {
    uint8_t first_bytes[FIXTURE_FILE_SIZE];
    uint8_t second_bytes[FIXTURE_FILE_SIZE];
    xb_macho_dylib_runtime_image first_image;
    xb_macho_dylib_runtime_image second_image;
    xb_macho_runtime_image_spec images[2];
    xb_macho_runtime_result result;
    xb_macho_runtime_status status;
    const xb_macho_runtime_ops *ops =
        xb_macho_dylib_runtime_adapter_ops();

    if (!test_chained_rebase_apply(ops)) return 9;
    if (!test_chained_bind_dependency(ops)) return 10;

    /* A mapped image with pending chained fixups must never reach BOUND. */
    {
        xb_macho_dylib_runtime_image pending_image;
        xb_macho_runtime_image_spec pending_spec;
        memset(&pending_image, 0, sizeof(pending_image));
        pending_image.validated_plan.segment_count = 1u;
        pending_image.validated_plan.chained_fixups_size = 68u;
        pending_image.validated_plan.chained_bind_count = 1u;
        pending_image.mapped_image.allocation = &pending_image;
        pending_image.mapped_image.segment_count = 1u;
        pending_spec.install_name = "@rpath/pending.dylib";
        pending_spec.user_context = &pending_image;
        if (ops->bind(NULL, 0u, &pending_spec,
                      &pending_image.mapped_image) != 0)
            return 8;
    }

    build_fixture(first_bytes, FIXTURE_TEXT_VM,
                  "@rpath/libFirst.dylib", 0xA1u);
    build_fixture(second_bytes, UINT64_C(0x200000000),
                  "@rpath/libSecond.dylib", 0xB1u);

    if (xb_macho_dylib_runtime_image_prepare(
            &first_image, first_bytes, sizeof(first_bytes)) !=
            XB_MACHO_DYLIB_MAP_OK ||
        xb_macho_dylib_runtime_image_prepare(
            &second_image, second_bytes, sizeof(second_bytes)) !=
            XB_MACHO_DYLIB_MAP_OK)
        return 1;

    images[0].install_name = "@rpath/libFirst.dylib";
    images[0].user_context = &first_image;
    images[1].install_name = "@rpath/libSecond.dylib";
    images[1].user_context = &second_image;

    status = xb_macho_run_load_transaction(
        images, 2u, NULL, 0u, ops, NULL, &result);
    if (status != XB_MACHO_RUNTIME_OK ||
        result.validated_count != 2u || result.mapped_count != 2u ||
        result.partial_map_count != 0u || result.bound_count != 2u ||
        result.rollback_count != 0u || result.mapped_after_return_count != 2u ||
        first_image.mapped_image.allocation == NULL ||
        second_image.mapped_image.allocation == NULL ||
        result.images[0].image_handle != &first_image.mapped_image ||
        result.images[1].image_handle != &second_image.mapped_image ||
        result.images[0].last_lifecycle_state != XB_IMAGE_BOUND ||
        result.images[1].last_lifecycle_state != XB_IMAGE_BOUND)
        return 2;

    {
        const uint8_t *first_text = (const uint8_t *)
            xb_macho_dylib_vm_address_to_host(
                &first_image.mapped_image, FIXTURE_TEXT_VM + UINT64_C(0x400));
        const uint8_t *second_text = (const uint8_t *)
            xb_macho_dylib_vm_address_to_host(
                &second_image.mapped_image,
                UINT64_C(0x200000000) + UINT64_C(0x400));
        if (first_text == NULL || second_text == NULL ||
            *first_text != 0xA1u || *second_text != 0xB1u)
            return 3;
    }

    if (!xb_macho_dylib_runtime_image_release(&first_image) ||
        !xb_macho_dylib_runtime_image_release(&second_image) ||
        first_image.mapped_image.allocation != NULL ||
        second_image.mapped_image.allocation != NULL)
        return 4;

    /* Mutating one candidate after preparation must fail before any mapping. */
    if (xb_macho_dylib_runtime_image_prepare(
            &first_image, first_bytes, sizeof(first_bytes)) !=
            XB_MACHO_DYLIB_MAP_OK ||
        xb_macho_dylib_runtime_image_prepare(
            &second_image, second_bytes, sizeof(second_bytes)) !=
            XB_MACHO_DYLIB_MAP_OK)
        return 5;
    add_unsupported_chained_fixups(second_bytes);
    status = xb_macho_run_load_transaction(
        images, 2u, NULL, 0u, ops, NULL, &result);
    if (status != XB_MACHO_RUNTIME_VALIDATION_FAILED ||
        result.failure_stage != XB_MACHO_RUNTIME_STAGE_VALIDATE ||
        result.failed_image_index != 1u || result.validated_count != 1u ||
        result.mapped_count != 0u || result.partial_map_count != 0u ||
        result.mapped_after_return_count != 0u ||
        first_image.mapped_image.allocation != NULL ||
        second_image.mapped_image.allocation != NULL)
        return 6;

    if (!xb_macho_dylib_runtime_image_release(&first_image) ||
        !xb_macho_dylib_runtime_image_release(&second_image))
        return 7;

    puts("XB9_69_CHAINED_BIND_RUNTIME_OK");
    return 0;
}
