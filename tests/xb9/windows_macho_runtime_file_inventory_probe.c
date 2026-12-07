#include "macho_runtime_file_inventory.h"

#include <stdio.h>
#include <string.h>

#define FIXTURE_CAPACITY 4096u
#define MACH_HEADER_SIZE 32u
#define MACH_FILETYPE_DYLIB UINT32_C(6)
#define LC_LOAD_DYLIB UINT32_C(0x0000000C)
#define LC_ID_DYLIB UINT32_C(0x0000000D)
#define LC_RPATH UINT32_C(0x8000001C)

static xb_macho_runtime_file_inventory g_inventory;
static xb_macho_runtime_file_inventory g_before_failure;

static void put32le(uint8_t *bytes, size_t offset, uint32_t value) {
    bytes[offset] = (uint8_t)value;
    bytes[offset + 1u] = (uint8_t)(value >> 8u);
    bytes[offset + 2u] = (uint8_t)(value >> 16u);
    bytes[offset + 3u] = (uint8_t)(value >> 24u);
}

static size_t append_dylib_command(
    uint8_t *bytes,
    size_t cursor,
    uint32_t command,
    const char *install_name) {
    size_t name_size = strlen(install_name) + 1u;
    size_t command_size =
        (24u + name_size + 3u) & ~(size_t)3u;

    put32le(bytes, cursor, command);
    put32le(bytes, cursor + 4u, (uint32_t)command_size);
    put32le(bytes, cursor + 8u, 24u);
    put32le(bytes, cursor + 12u, 1u);
    put32le(bytes, cursor + 16u, UINT32_C(0x00010000));
    put32le(bytes, cursor + 20u, UINT32_C(0x00010000));
    memcpy(bytes + cursor + 24u, install_name, name_size);
    return cursor + command_size;
}

static size_t append_rpath_command(
    uint8_t *bytes,
    size_t cursor,
    const char *runpath) {
    size_t path_size = strlen(runpath) + 1u;
    size_t command_size =
        (12u + path_size + 3u) & ~(size_t)3u;

    put32le(bytes, cursor, LC_RPATH);
    put32le(bytes, cursor + 4u, (uint32_t)command_size);
    put32le(bytes, cursor + 8u, 12u);
    memcpy(bytes + cursor + 12u, runpath, path_size);
    return cursor + command_size;
}

static size_t build_fixture(
    uint8_t *bytes,
    uint32_t cpu_type,
    const char *install_name,
    const char *const *dependencies,
    size_t dependency_count,
    const char *runpath) {
    size_t cursor = MACH_HEADER_SIZE;
    size_t i;
    uint32_t command_count = 1u + (uint32_t)dependency_count;

    memset(bytes, 0, FIXTURE_CAPACITY);
    cursor = append_dylib_command(bytes, cursor, LC_ID_DYLIB, install_name);

    for (i = 0u; i < dependency_count; ++i) {
        cursor = append_dylib_command(
            bytes, cursor, LC_LOAD_DYLIB, dependencies[i]);
    }
    if (runpath != NULL) {
        cursor = append_rpath_command(bytes, cursor, runpath);
        ++command_count;
    }

    put32le(bytes, 0u, UINT32_C(0xFEEDFACF));
    put32le(bytes, 4u, cpu_type);
    put32le(bytes, 8u, 0u);
    put32le(bytes, 12u, MACH_FILETYPE_DYLIB);
    put32le(bytes, 16u, command_count);
    put32le(bytes, 20u, (uint32_t)(cursor - MACH_HEADER_SIZE));
    return cursor;
}

static int write_fixture(
    const char *path,
    const uint8_t *bytes,
    size_t size) {
    FILE *file = NULL;
    if (path == NULL || bytes == NULL ||
        fopen_s(&file, path, "wb") != 0 || file == NULL)
        return 0;
    if (fwrite(bytes, 1u, size, file) != size) {
        (void)fclose(file);
        return 0;
    }
    return fclose(file) == 0;
}

static int build_and_write(
    const char *path,
    uint32_t cpu_type,
    const char *install_name,
    const char *const *dependencies,
    size_t dependency_count,
    const char *runpath) {
    uint8_t bytes[FIXTURE_CAPACITY];
    size_t size = build_fixture(
        bytes, cpu_type, install_name,
        dependencies, dependency_count, runpath);
    return write_fixture(path, bytes, size);
}

static int test_successful_inventory(
    const xb_macho_runtime_file_input *inputs) {
    xb_macho_runtime_file_inventory_diagnostic diagnostic;
    xb_macho_runtime_file_inventory_status status;

    status = xb_macho_build_runtime_file_inventory(
        inputs, 3u, XB_MACHO_CPU_TYPE_X86_64,
        &g_inventory, &diagnostic);
    if (status != XB_MACHO_RUNTIME_FILE_INVENTORY_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_FILE_INVENTORY_OK ||
        g_inventory.image_count != 3u ||
        g_inventory.edge_count != 3u ||
        g_inventory.order_count != 3u)
        return 0;

    if (strcmp(g_inventory.images[0].install_name,
               "@rpath/libApp.dylib") != 0 ||
        strcmp(g_inventory.images[1].install_name,
               "@rpath/libWidget.dylib") != 0 ||
        strcmp(g_inventory.images[2].install_name,
               "@rpath/libCore.dylib") != 0)
        return 0;

    if (g_inventory.images[0].dependency_count != 2u ||
        g_inventory.images[1].dependency_count != 1u ||
        g_inventory.images[2].dependency_count != 0u ||
        g_inventory.images[0].runpath_count != 1u ||
        strcmp(g_inventory.images[0].runpaths[0],
               "@loader_path/Frameworks") != 0)
        return 0;

    if (g_inventory.dependency_order[0] != 2u ||
        g_inventory.dependency_order[1] != 1u ||
        g_inventory.dependency_order[2] != 0u)
        return 0;

    if (g_inventory.images[0].cpu_type != XB_MACHO_CPU_TYPE_X86_64 ||
        g_inventory.images[0].selected_slice_offset != 0u ||
        g_inventory.images[0].selected_slice_size == 0u ||
        g_inventory.images[1].selected_slice_size == 0u ||
        g_inventory.images[2].selected_slice_size == 0u)
        return 0;

    return 1;
}

static int test_missing_dependency(
    const char *app_path,
    const char *widget_path,
    const char *core_path,
    const xb_macho_runtime_file_input *inputs) {
    static const char *app_dependencies[] = {
        "@rpath/libMissing.dylib"
    };
    static const char *widget_dependencies[] = {
        "@rpath/libCore.dylib"
    };
    xb_macho_runtime_file_inventory_diagnostic diagnostic;
    xb_macho_runtime_file_inventory_status status;

    if (!build_and_write(app_path, XB_MACHO_CPU_TYPE_X86_64,
            "@rpath/libApp.dylib", app_dependencies, 1u, NULL) ||
        !build_and_write(widget_path, XB_MACHO_CPU_TYPE_X86_64,
            "@rpath/libWidget.dylib", widget_dependencies, 1u, NULL) ||
        !build_and_write(core_path, XB_MACHO_CPU_TYPE_X86_64,
            "@rpath/libCore.dylib", NULL, 0u, NULL))
        return 0;

    g_before_failure = g_inventory;
    status = xb_macho_build_runtime_file_inventory(
        inputs, 3u, XB_MACHO_CPU_TYPE_X86_64,
        &g_inventory, &diagnostic);
    return status == XB_MACHO_RUNTIME_FILE_INVENTORY_DEPENDENCY_FAILED &&
        diagnostic.dependency_status ==
            XB_MACHO_INVENTORY_MISSING_DEPENDENCY &&
        diagnostic.failed_image_index == UINT32_MAX &&
        memcmp(&g_inventory, &g_before_failure,
               sizeof(g_inventory)) == 0;
}

static int test_dependency_cycle(
    const char *app_path,
    const char *widget_path,
    const char *core_path,
    const xb_macho_runtime_file_input *inputs) {
    static const char *app_dependencies[] = {
        "@rpath/libWidget.dylib"
    };
    static const char *widget_dependencies[] = {
        "@rpath/libApp.dylib"
    };
    xb_macho_runtime_file_inventory_diagnostic diagnostic;
    xb_macho_runtime_file_inventory_status status;

    if (!build_and_write(app_path, XB_MACHO_CPU_TYPE_X86_64,
            "@rpath/libApp.dylib", app_dependencies, 1u, NULL) ||
        !build_and_write(widget_path, XB_MACHO_CPU_TYPE_X86_64,
            "@rpath/libWidget.dylib", widget_dependencies, 1u, NULL) ||
        !build_and_write(core_path, XB_MACHO_CPU_TYPE_X86_64,
            "@rpath/libCore.dylib", NULL, 0u, NULL))
        return 0;

    g_before_failure = g_inventory;
    status = xb_macho_build_runtime_file_inventory(
        inputs, 3u, XB_MACHO_CPU_TYPE_X86_64,
        &g_inventory, &diagnostic);
    return status == XB_MACHO_RUNTIME_FILE_INVENTORY_GRAPH_FAILED &&
        diagnostic.graph_status == XB_DYLD_GRAPH_CYCLE &&
        diagnostic.failed_image_index == UINT32_MAX &&
        memcmp(&g_inventory, &g_before_failure,
               sizeof(g_inventory)) == 0;
}

static int test_duplicate_image_id(
    const char *app_path,
    const char *widget_path,
    const char *core_path,
    const xb_macho_runtime_file_input *inputs) {
    xb_macho_runtime_file_inventory_diagnostic diagnostic;
    xb_macho_runtime_file_inventory_status status;

    if (!build_and_write(app_path, XB_MACHO_CPU_TYPE_X86_64,
            "@rpath/libSame.dylib", NULL, 0u, NULL) ||
        !build_and_write(widget_path, XB_MACHO_CPU_TYPE_X86_64,
            "@rpath/libSame.dylib", NULL, 0u, NULL) ||
        !build_and_write(core_path, XB_MACHO_CPU_TYPE_X86_64,
            "@rpath/libCore.dylib", NULL, 0u, NULL))
        return 0;

    g_before_failure = g_inventory;
    status = xb_macho_build_runtime_file_inventory(
        inputs, 3u, XB_MACHO_CPU_TYPE_X86_64,
        &g_inventory, &diagnostic);
    return status == XB_MACHO_RUNTIME_FILE_INVENTORY_DEPENDENCY_FAILED &&
        diagnostic.dependency_status ==
            XB_MACHO_INVENTORY_DUPLICATE_IMAGE &&
        diagnostic.failed_image_index == UINT32_MAX &&
        memcmp(&g_inventory, &g_before_failure,
               sizeof(g_inventory)) == 0;
}

static int test_arm64_file(
    const char *arm64_path) {
    xb_macho_runtime_file_input input;
    xb_macho_runtime_file_inventory_diagnostic diagnostic;
    xb_macho_runtime_file_inventory_status status;

    if (!build_and_write(arm64_path, XB_MACHO_CPU_TYPE_ARM64,
            "@rpath/libArm64.dylib", NULL, 0u, NULL))
        return 0;

    input.utf8_path = arm64_path;
    status = xb_macho_build_runtime_file_inventory(
        &input, 1u, XB_MACHO_CPU_TYPE_ARM64,
        &g_inventory, &diagnostic);
    return status == XB_MACHO_RUNTIME_FILE_INVENTORY_OK &&
        g_inventory.image_count == 1u &&
        g_inventory.images[0].cpu_type == XB_MACHO_CPU_TYPE_ARM64 &&
        strcmp(g_inventory.images[0].install_name,
               "@rpath/libArm64.dylib") == 0;
}

int main(int argc, char **argv) {
    static const char *app_dependencies[] = {
        "@rpath/libWidget.dylib",
        "@rpath/libCore.dylib"
    };
    static const char *widget_dependencies[] = {
        "@rpath/libCore.dylib"
    };
    xb_macho_runtime_file_input inputs[3];

    if (argc != 5) return 10;

    if (!build_and_write(argv[1], XB_MACHO_CPU_TYPE_X86_64,
            "@rpath/libApp.dylib", app_dependencies, 2u,
            "@loader_path/Frameworks") ||
        !build_and_write(argv[2], XB_MACHO_CPU_TYPE_X86_64,
            "@rpath/libWidget.dylib", widget_dependencies, 1u, NULL) ||
        !build_and_write(argv[3], XB_MACHO_CPU_TYPE_X86_64,
            "@rpath/libCore.dylib", NULL, 0u, NULL))
        return 11;

    inputs[0].utf8_path = argv[1];
    inputs[1].utf8_path = argv[2];
    inputs[2].utf8_path = argv[3];

    if (!test_successful_inventory(inputs)) return 1;
    if (!test_missing_dependency(
            argv[1], argv[2], argv[3], inputs))
        return 2;
    if (!test_dependency_cycle(
            argv[1], argv[2], argv[3], inputs))
        return 3;
    if (!test_duplicate_image_id(
            argv[1], argv[2], argv[3], inputs))
        return 4;
    if (!test_arm64_file(argv[4])) return 5;

    puts("XB9_61_REAL_MACHO_RUNTIME_FILE_INVENTORY_OK");
    return 0;
}
