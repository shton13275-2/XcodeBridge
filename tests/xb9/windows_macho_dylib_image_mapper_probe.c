#include "macho_dylib_image_mapper.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FIXTURE_FILE_SIZE 0x3000u
#define FIXTURE_TEXT_VM UINT64_C(0x100000000)
#define FIXTURE_DATA_VM (FIXTURE_TEXT_VM + UINT64_C(0x2000))
#define FIXTURE_LINKEDIT_VM (FIXTURE_TEXT_VM + UINT64_C(0x3000))
#define LC_SEGMENT_64 UINT32_C(0x19)
#define LC_ID_DYLIB UINT32_C(0x0D)
#define LC_DYLD_CHAINED_FIXUPS UINT32_C(0x80000034)
#define LC_LOAD_DYLIB UINT32_C(0x0000000C)
#define LC_RPATH UINT32_C(0x8000001C)

typedef enum fixture_variant {
    FIXTURE_VALID = 0,
    FIXTURE_WRONG_FILETYPE,
    FIXTURE_WRONG_CPU,
    FIXTURE_WITH_CHAINED_FIXUPS,
    FIXTURE_WITH_BAD_CHAINED_FIXUPS,
    FIXTURE_WITH_UNSUPPORTED_CHAINED_FORMAT,
    FIXTURE_DUPLICATE_ID,
    FIXTURE_MISSING_ID,
    FIXTURE_OVERLAPPING_VM,
    FIXTURE_WRITABLE_EXECUTABLE_TEXT,
    FIXTURE_BAD_FILE_RANGE,
    FIXTURE_WITH_DEPENDENCIES
} fixture_variant;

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
                          uint64_t vm_address, uint64_t vm_size,
                          uint64_t file_offset, uint64_t file_size,
                          int32_t max_protection,
                          int32_t initial_protection) {
    size_t i;
    put32(bytes, cursor, LC_SEGMENT_64);
    put32(bytes, cursor + 4u, 72u);
    for (i = 0u; i < strlen(name) && i < 16u; ++i)
        bytes[cursor + 8u + i] = (uint8_t)name[i];
    put64(bytes, cursor + 24u, vm_address);
    put64(bytes, cursor + 32u, vm_size);
    put64(bytes, cursor + 40u, file_offset);
    put64(bytes, cursor + 48u, file_size);
    put32(bytes, cursor + 56u, (uint32_t)max_protection);
    put32(bytes, cursor + 60u, (uint32_t)initial_protection);
    put32(bytes, cursor + 64u, 0u);
    put32(bytes, cursor + 68u, 0u);
    return cursor + 72u;
}

static size_t add_install_name(uint8_t *bytes, size_t cursor) {
    static const char install_name[] = "@rpath/libFixture.dylib";
    const size_t command_size = 24u + sizeof(install_name);
    put32(bytes, cursor, LC_ID_DYLIB);
    put32(bytes, cursor + 4u, (uint32_t)((command_size + 3u) & ~(size_t)3u));
    put32(bytes, cursor + 8u, 24u);
    put32(bytes, cursor + 12u, 1u);
    put32(bytes, cursor + 16u, UINT32_C(0x10000));
    put32(bytes, cursor + 20u, UINT32_C(0x10000));
    memcpy(bytes + cursor + 24u, install_name, sizeof(install_name));
    return cursor + ((command_size + 3u) & ~(size_t)3u);
}

static size_t add_dependency(uint8_t *bytes, size_t cursor) {
    static const char dependency[] = "@rpath/libDependency.dylib";
    size_t raw_size = 24u + sizeof(dependency);
    size_t command_size = (raw_size + 3u) & ~(size_t)3u;
    put32(bytes, cursor, LC_LOAD_DYLIB);
    put32(bytes, cursor + 4u, (uint32_t)command_size);
    put32(bytes, cursor + 8u, 24u);
    put32(bytes, cursor + 12u, 1u);
    put32(bytes, cursor + 16u, UINT32_C(0x10000));
    put32(bytes, cursor + 20u, UINT32_C(0x10000));
    memcpy(bytes + cursor + 24u, dependency, sizeof(dependency));
    return cursor + command_size;
}

static size_t add_rpath(uint8_t *bytes, size_t cursor) {
    static const char runpath[] = "@loader_path/Frameworks";
    size_t raw_size = 12u + sizeof(runpath);
    size_t command_size = (raw_size + 3u) & ~(size_t)3u;
    put32(bytes, cursor, LC_RPATH);
    put32(bytes, cursor + 4u, (uint32_t)command_size);
    put32(bytes, cursor + 8u, 12u);
    memcpy(bytes + cursor + 12u, runpath, sizeof(runpath));
    return cursor + command_size;
}

static void add_chained_fixups_payload(
    uint8_t *bytes,
    uint16_t pointer_format,
    uint64_t target_offset) {
    const size_t payload = 0x2080u;

    put32(bytes, payload, 0u);       /* version */
    put32(bytes, payload + 4u, 28u); /* starts_offset */
    put32(bytes, payload + 8u, 0u);  /* imports_offset */
    put32(bytes, payload + 12u, 0u); /* symbols_offset */
    put32(bytes, payload + 16u, 0u); /* imports_count */
    put32(bytes, payload + 20u, 1u); /* imports_format */
    put32(bytes, payload + 24u, 0u); /* uncompressed symbols */

    put32(bytes, payload + 28u, 3u);  /* starts segment_count */
    put32(bytes, payload + 32u, 0u);
    put32(bytes, payload + 36u, 16u); /* DATA starts record */
    put32(bytes, payload + 40u, 0u);

    put32(bytes, payload + 44u, 24u); /* starts_in_segment size */
    put16(bytes, payload + 48u, 4096u);
    put16(bytes, payload + 50u, pointer_format);
    put64(bytes, payload + 52u, UINT64_C(0x2000));
    put32(bytes, payload + 60u, 0u);
    put16(bytes, payload + 64u, 1u);
    put16(bytes, payload + 66u, 0x20u);

    /* DATA[0x20] is a format-6 rebase to __TEXT + 0x20. */
    put64(bytes, 0x1020u, target_offset);
}

static size_t build_fixture(uint8_t *bytes, fixture_variant variant) {
    size_t cursor = 32u;
    uint32_t command_count = 3u;
    uint32_t file_type = variant == FIXTURE_WRONG_FILETYPE ? 2u : 6u;
    uint32_t cpu_type = variant == FIXTURE_WRONG_CPU
        ? UINT32_C(0x0100000C) : UINT32_C(0x01000007);

    memset(bytes, 0, FIXTURE_FILE_SIZE);
    put32(bytes, 0u, UINT32_C(0xFEEDFACF));
    put32(bytes, 4u, cpu_type);
    put32(bytes, 8u, 3u);
    put32(bytes, 12u, file_type);

    cursor = add_segment(bytes, cursor, "__TEXT", FIXTURE_TEXT_VM,
        UINT64_C(0x1000), 0u, UINT64_C(0x1000),
        variant == FIXTURE_WRITABLE_EXECUTABLE_TEXT ? 7 : 5,
        variant == FIXTURE_WRITABLE_EXECUTABLE_TEXT ? 7 : 5);

    cursor = add_segment(bytes, cursor, "__DATA",
        variant == FIXTURE_OVERLAPPING_VM
            ? FIXTURE_TEXT_VM : FIXTURE_DATA_VM,
        UINT64_C(0x1000),
        variant == FIXTURE_BAD_FILE_RANGE ? UINT64_C(0x3000) : UINT64_C(0x1000),
        UINT64_C(0x300),
        3, 3);

    cursor = add_segment(bytes, cursor, "__LINKEDIT", FIXTURE_LINKEDIT_VM,
        UINT64_C(0x1000), UINT64_C(0x2000), UINT64_C(0x200),
        1, 1);

    if (variant != FIXTURE_MISSING_ID) {
        cursor = add_install_name(bytes, cursor);
        ++command_count;
    }
    if (variant == FIXTURE_DUPLICATE_ID) {
        cursor = add_install_name(bytes, cursor);
        ++command_count;
    }
    if (variant == FIXTURE_WITH_DEPENDENCIES) {
        cursor = add_dependency(bytes, cursor);
        ++command_count;
        cursor = add_rpath(bytes, cursor);
        ++command_count;
    }
    if (variant == FIXTURE_WITH_CHAINED_FIXUPS ||
        variant == FIXTURE_WITH_BAD_CHAINED_FIXUPS ||
        variant == FIXTURE_WITH_UNSUPPORTED_CHAINED_FORMAT) {
        uint16_t pointer_format =
            variant == FIXTURE_WITH_UNSUPPORTED_CHAINED_FORMAT ? 2u : 6u;
        uint64_t target_offset =
            variant == FIXTURE_WITH_BAD_CHAINED_FIXUPS
                ? UINT64_C(0x5000) : UINT64_C(0x20);
        put32(bytes, cursor, LC_DYLD_CHAINED_FIXUPS);
        put32(bytes, cursor + 4u, 16u);
        put32(bytes, cursor + 8u, UINT32_C(0x2080));
        put32(bytes, cursor + 12u, 68u);
        cursor += 16u;
        ++command_count;
        add_chained_fixups_payload(bytes, pointer_format, target_offset);
    }

    put32(bytes, 16u, command_count);
    put32(bytes, 20u, (uint32_t)(cursor - 32u));

    bytes[0x400u] = 0xA1u;
    bytes[0x401u] = 0xA2u;
    bytes[0x1100u] = 0xB1u;
    bytes[0x1101u] = 0xB2u;
    bytes[0x2020u] = 0xC1u;
    bytes[0x2021u] = 0xC2u;
    return FIXTURE_FILE_SIZE;
}

static int test_dependency_metadata_mapping(void) {
    uint8_t bytes[FIXTURE_FILE_SIZE];
    xb_macho_dylib_image_plan plan;
    xb_macho_mapped_dylib image;
    size_t size = build_fixture(bytes, FIXTURE_WITH_DEPENDENCIES);
    if (xb_macho_validate_dylib_image(bytes, size, &plan) !=
            XB_MACHO_DYLIB_MAP_OK ||
        strcmp(plan.install_name, "@rpath/libFixture.dylib") != 0)
        return 0;
    if (xb_macho_map_validated_dylib_image(
            bytes, size, &plan, &image) != XB_MACHO_DYLIB_MAP_OK ||
        image.allocation == NULL)
        return 0;
    return xb_macho_unmap_dylib_image(&image);
}

static int expect_rejected(fixture_variant variant,
                           xb_macho_dylib_map_status expected) {
    uint8_t bytes[FIXTURE_FILE_SIZE];
    xb_macho_mapped_dylib image;
    size_t size = build_fixture(bytes, variant);
    xb_macho_dylib_map_status status =
        xb_macho_map_dylib_image(bytes, size, &image);
    if (status != expected || image.allocation != NULL ||
        image.allocation_attempted != 0)
        return 0;
    return 1;
}

static int expect_protection(const void *address, DWORD expected) {
    MEMORY_BASIC_INFORMATION information;
    SIZE_T size = VirtualQuery(address, &information, sizeof(information));
    return size == sizeof(information) &&
           information.State == MEM_COMMIT &&
           information.Protect == expected;
}

static int expect_validation_rejected(fixture_variant variant,
                                      xb_macho_dylib_map_status expected) {
    uint8_t bytes[FIXTURE_FILE_SIZE];
    xb_macho_dylib_image_plan plan;
    size_t size = build_fixture(bytes, variant);
    memset(&plan, 0xA5, sizeof(plan));
    if (xb_macho_validate_dylib_image(bytes, size, &plan) != expected)
        return 0;
    return plan.format_version == 0u && plan.segment_count == 0u &&
           plan.allocation_size == 0u && plan.install_name[0] == '\0';
}

int main(void) {
    uint8_t bytes[FIXTURE_FILE_SIZE];
    xb_macho_mapped_dylib image;
    xb_macho_dylib_image_plan plan;
    xb_macho_dylib_map_status status;
    size_t size;
    uint8_t *text_address, *data_address, *linkedit_address;
    uint64_t gap_vm = FIXTURE_TEXT_VM + UINT64_C(0x1000);

    size = build_fixture(bytes, FIXTURE_WITH_CHAINED_FIXUPS);
    status = xb_macho_validate_dylib_image(bytes, size, &plan);
    if (status != XB_MACHO_DYLIB_MAP_OK ||
        plan.format_version != XB_MACHO_DYLIB_PLAN_VERSION ||
        plan.chained_fixups_offset != UINT32_C(0x2080) ||
        plan.chained_fixups_size != 68u)
        return 18;
    {
        xb_macho_dylib_image_plan tampered = plan;
        tampered.chained_fixups_offset += 1u;
        status = xb_macho_map_validated_dylib_image(
            bytes, size, &tampered, &image);
        if (status != XB_MACHO_DYLIB_MAP_MALFORMED ||
            image.allocation != NULL || image.allocation_attempted != 0)
            return 19;
    }

    size = build_fixture(bytes, FIXTURE_VALID);
    status = xb_macho_validate_dylib_image(bytes, size, &plan);
    if (status != XB_MACHO_DYLIB_MAP_OK ||
        plan.format_version != XB_MACHO_DYLIB_PLAN_VERSION ||
        plan.allocation_size != 0x4000u ||
        plan.minimum_vm_address != FIXTURE_TEXT_VM ||
        plan.maximum_vm_address != FIXTURE_TEXT_VM + UINT64_C(0x4000) ||
        plan.segment_count != 3u ||
        strcmp(plan.install_name, "@rpath/libFixture.dylib") != 0)
        return 1;

    {
        xb_macho_dylib_image_plan tampered = plan;
        tampered.allocation_size += 0x1000u;
        status = xb_macho_map_validated_dylib_image(
            bytes, size, &tampered, &image);
        if (status != XB_MACHO_DYLIB_MAP_MALFORMED ||
            image.allocation != NULL || image.allocation_attempted != 0)
            return 2;
    }

    status = xb_macho_map_validated_dylib_image(bytes, size, &plan, &image);
    if (status != XB_MACHO_DYLIB_MAP_OK ||
        image.allocation == NULL ||
        image.allocation_size != 0x4000u ||
        image.preferred_base != FIXTURE_TEXT_VM ||
        image.minimum_vm_address != FIXTURE_TEXT_VM ||
        image.segment_count != 3u ||
        strcmp(image.install_name, "@rpath/libFixture.dylib") != 0)
        return 3;

    text_address = (uint8_t *)xb_macho_dylib_vm_address_to_host(
        &image, FIXTURE_TEXT_VM + UINT64_C(0x400));
    data_address = (uint8_t *)xb_macho_dylib_vm_address_to_host(
        &image, FIXTURE_DATA_VM + UINT64_C(0x100));
    linkedit_address = (uint8_t *)xb_macho_dylib_vm_address_to_host(
        &image, FIXTURE_LINKEDIT_VM + UINT64_C(0x20));
    if (text_address == NULL || data_address == NULL ||
        linkedit_address == NULL ||
        text_address[0] != 0xA1u || text_address[1] != 0xA2u ||
        data_address[0] != 0xB1u || data_address[1] != 0xB2u ||
        data_address[0x200u] != 0u ||
        linkedit_address[0] != 0xC1u || linkedit_address[1] != 0xC2u)
        return 2;

    if (xb_macho_dylib_vm_address_to_host(&image, gap_vm) != NULL ||
        xb_macho_dylib_vm_address_to_host(
            &image, FIXTURE_LINKEDIT_VM + UINT64_C(0x1000)) != NULL)
        return 3;
    if (!expect_protection(text_address, PAGE_EXECUTE_READ) ||
        !expect_protection(data_address, PAGE_READWRITE) ||
        !expect_protection(linkedit_address, PAGE_READONLY) ||
        !expect_protection((uint8_t *)image.allocation + 0x1000u,
                           PAGE_NOACCESS))
        return 4;

    if (!xb_macho_unmap_dylib_image(&image) ||
        image.allocation != NULL || image.allocation_size != 0u ||
        image.segment_count != 0u || image.install_name[0] != '\0' ||
        !xb_macho_unmap_dylib_image(&image))
        return 5;

    status = xb_macho_map_dylib_image(bytes, size, &image);
    if (status != XB_MACHO_DYLIB_MAP_OK || image.allocation == NULL)
        return 16;
    if (!xb_macho_unmap_dylib_image(&image))
        return 17;

    if (!expect_validation_rejected(FIXTURE_WRONG_FILETYPE,
                                     XB_MACHO_DYLIB_MAP_UNSUPPORTED_IMAGE) ||
        !expect_validation_rejected(FIXTURE_WRONG_CPU,
                                     XB_MACHO_DYLIB_MAP_UNSUPPORTED_IMAGE) ||
        !expect_validation_rejected(FIXTURE_WITH_BAD_CHAINED_FIXUPS,
                                     XB_MACHO_DYLIB_MAP_MALFORMED) ||
        !expect_validation_rejected(FIXTURE_WITH_UNSUPPORTED_CHAINED_FORMAT,
                                     XB_MACHO_DYLIB_MAP_MALFORMED) ||
        !expect_validation_rejected(FIXTURE_DUPLICATE_ID,
                                     XB_MACHO_DYLIB_MAP_MALFORMED) ||
        !expect_validation_rejected(FIXTURE_MISSING_ID,
                                     XB_MACHO_DYLIB_MAP_MALFORMED) ||
        !expect_validation_rejected(FIXTURE_OVERLAPPING_VM,
                                     XB_MACHO_DYLIB_MAP_MALFORMED) ||
        !expect_validation_rejected(FIXTURE_WRITABLE_EXECUTABLE_TEXT,
                                     XB_MACHO_DYLIB_MAP_MALFORMED) ||
        !expect_validation_rejected(FIXTURE_BAD_FILE_RANGE,
                                     XB_MACHO_DYLIB_MAP_MALFORMED))
        return 100;

    if (!expect_rejected(FIXTURE_WRONG_FILETYPE,
                         XB_MACHO_DYLIB_MAP_UNSUPPORTED_IMAGE))
        return 6;
    if (!expect_rejected(FIXTURE_WRONG_CPU,
                         XB_MACHO_DYLIB_MAP_UNSUPPORTED_IMAGE))
        return 7;
    if (!expect_rejected(FIXTURE_WITH_BAD_CHAINED_FIXUPS,
                         XB_MACHO_DYLIB_MAP_MALFORMED))
        return 8;
    if (!expect_rejected(FIXTURE_WITH_UNSUPPORTED_CHAINED_FORMAT,
                         XB_MACHO_DYLIB_MAP_MALFORMED))
        return 20;
    if (!expect_rejected(FIXTURE_DUPLICATE_ID,
                         XB_MACHO_DYLIB_MAP_MALFORMED))
        return 9;
    if (!expect_rejected(FIXTURE_MISSING_ID,
                         XB_MACHO_DYLIB_MAP_MALFORMED))
        return 10;
    if (!expect_rejected(FIXTURE_OVERLAPPING_VM,
                         XB_MACHO_DYLIB_MAP_MALFORMED))
        return 11;
    if (!expect_rejected(FIXTURE_WRITABLE_EXECUTABLE_TEXT,
                         XB_MACHO_DYLIB_MAP_MALFORMED))
        return 12;
    if (!expect_rejected(FIXTURE_BAD_FILE_RANGE,
                         XB_MACHO_DYLIB_MAP_MALFORMED))
        return 13;

    if (xb_macho_validate_dylib_image(NULL, size, &plan) !=
            XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT ||
        xb_macho_validate_dylib_image(bytes, 0u, &plan) !=
            XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT ||
        xb_macho_validate_dylib_image(bytes, size, NULL) !=
            XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT ||
        xb_macho_map_dylib_image(NULL, size, &image) !=
            XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT ||
        xb_macho_map_dylib_image(bytes, 0u, &image) !=
            XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT ||
        xb_macho_map_dylib_image(bytes, size, NULL) !=
            XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT ||
        xb_macho_map_validated_dylib_image(bytes, size, NULL, &image) !=
            XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT)
        return 14;

    if (!test_dependency_metadata_mapping()) return 101;
    puts("XB9_63_DYLIB_DEPENDENCY_METADATA_MAPPER_OK");
    puts("XB9_58_DYLIB_VALIDATION_PLAN_OK");
    return 0;
}
