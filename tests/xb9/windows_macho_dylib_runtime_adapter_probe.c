#include "macho_dylib_runtime_adapter.h"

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

    {
        xb_macho_dylib_image_plan check_plan;
        xb_macho_dylib_map_status check_status =
            xb_macho_validate_dylib_image(
                first_bytes, sizeof(first_bytes), &check_plan);
        printf("plan diagnostic: validate=%d versions=%u/%u counts=%zu/%zu min=%llx/%llx max=%llx/%llx sizes=%zu/%zu names=[%s]/[%s] namecmp=%d segcmp=%d speccmp=%d\\n",
            (int)check_status,
            first_image.validated_plan.format_version,
            check_plan.format_version,
            first_image.validated_plan.segment_count,
            check_plan.segment_count,
            (unsigned long long)first_image.validated_plan.minimum_vm_address,
            (unsigned long long)check_plan.minimum_vm_address,
            (unsigned long long)first_image.validated_plan.maximum_vm_address,
            (unsigned long long)check_plan.maximum_vm_address,
            first_image.validated_plan.allocation_size,
            check_plan.allocation_size,
            first_image.validated_plan.install_name,
            check_plan.install_name,
            memcmp(first_image.validated_plan.install_name,
                   check_plan.install_name,
                   sizeof(check_plan.install_name)),
            memcmp(first_image.validated_plan.segments,
                   check_plan.segments,
                   check_plan.segment_count * sizeof(check_plan.segments[0])),
            strcmp(images[0].install_name,
                   first_image.validated_plan.install_name));
    }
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
        result.images[1].last_lifecycle_state != XB_IMAGE_BOUND) {
        printf("adapter success diagnostic: status=%d stage=%d failed=%u valid=%zu mapped=%zu partial=%zu bound=%zu rollback=%zu remaining=%zu alloc1=%p alloc2=%p handle1=%p handle2=%p state1=%d state2=%d\\n",
            (int)status, (int)result.failure_stage,
            (unsigned)result.failed_image_index,
            result.validated_count, result.mapped_count,
            result.partial_map_count, result.bound_count,
            result.rollback_count, result.mapped_after_return_count,
            first_image.mapped_image.allocation,
            second_image.mapped_image.allocation,
            result.images[0].image_handle, result.images[1].image_handle,
            (int)result.images[0].last_lifecycle_state,
            (int)result.images[1].last_lifecycle_state);
        return 2;
    }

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

    puts("XB9_60_DYLIB_RUNTIME_ADAPTER_OK");
    return 0;
}
