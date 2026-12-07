#include "macho_runtime_dependency_discovery.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FIXTURE_CAPACITY 4096u
#define MACH_HEADER_SIZE 32u
#define MACH_FILETYPE_EXECUTE UINT32_C(2)
#define MACH_FILETYPE_DYLIB UINT32_C(6)
#define LC_LOAD_DYLIB UINT32_C(0x0000000C)
#define LC_ID_DYLIB UINT32_C(0x0000000D)
#define LC_LOAD_WEAK_DYLIB UINT32_C(0x80000018)
#define LC_LAZY_LOAD_DYLIB UINT32_C(0x00000020)
#define LC_RPATH UINT32_C(0x8000001C)

typedef struct fixture_dependency {
    uint32_t command;
    const char *name;
} fixture_dependency;

static xb_macho_runtime_discovery_result g_result;
static xb_macho_runtime_discovery_result g_before_failure;

static void put32le(uint8_t *bytes, size_t offset, uint32_t value) {
    bytes[offset] = (uint8_t)value;
    bytes[offset + 1u] = (uint8_t)(value >> 8u);
    bytes[offset + 2u] = (uint8_t)(value >> 16u);
    bytes[offset + 3u] = (uint8_t)(value >> 24u);
}

static int make_path(
    char *output,
    size_t capacity,
    const char *root,
    const char *suffix) {
    size_t root_length;
    size_t suffix_length;

    if (output == NULL || root == NULL || suffix == NULL) return 0;
    root_length = strlen(root);
    suffix_length = strlen(suffix);
    if (root_length == 0u ||
        root_length + suffix_length + 2u > capacity)
        return 0;
    memcpy(output, root, root_length);
    output[root_length] = '\\';
    memcpy(output + root_length + 1u, suffix, suffix_length + 1u);
    return 1;
}

static size_t append_dylib_command(
    uint8_t *bytes,
    size_t cursor,
    uint32_t command,
    const char *install_name) {
    size_t name_size = strlen(install_name) + 1u;
    size_t command_size = (24u + name_size + 3u) & ~(size_t)3u;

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
    size_t command_size = (12u + path_size + 3u) & ~(size_t)3u;

    put32le(bytes, cursor, LC_RPATH);
    put32le(bytes, cursor + 4u, (uint32_t)command_size);
    put32le(bytes, cursor + 8u, 12u);
    memcpy(bytes + cursor + 12u, runpath, path_size);
    return cursor + command_size;
}

static size_t build_fixture(
    uint8_t *bytes,
    uint32_t file_type,
    const char *image_id,
    const fixture_dependency *dependencies,
    size_t dependency_count,
    const char *runpath) {
    size_t cursor = MACH_HEADER_SIZE;
    size_t i;
    uint32_t command_count = 0u;

    memset(bytes, 0, FIXTURE_CAPACITY);
    if (image_id != NULL) {
        cursor = append_dylib_command(
            bytes, cursor, LC_ID_DYLIB, image_id);
        ++command_count;
    }
    for (i = 0u; i < dependency_count; ++i) {
        cursor = append_dylib_command(
            bytes, cursor, dependencies[i].command,
            dependencies[i].name);
        ++command_count;
    }
    if (runpath != NULL) {
        cursor = append_rpath_command(bytes, cursor, runpath);
        ++command_count;
    }

    put32le(bytes, 0u, UINT32_C(0xFEEDFACF));
    put32le(bytes, 4u, XB_MACHO_CPU_TYPE_X86_64);
    put32le(bytes, 8u, 0u);
    put32le(bytes, 12u, file_type);
    put32le(bytes, 16u, command_count);
    put32le(bytes, 20u, (uint32_t)(cursor - MACH_HEADER_SIZE));
    return cursor;
}

static int write_fixture(
    const char *path,
    uint32_t file_type,
    const char *image_id,
    const fixture_dependency *dependencies,
    size_t dependency_count,
    const char *runpath) {
    uint8_t bytes[FIXTURE_CAPACITY];
    size_t size = build_fixture(
        bytes, file_type, image_id,
        dependencies, dependency_count, runpath);
    FILE *file = NULL;

    if (fopen_s(&file, path, "wb") != 0 || file == NULL) return 0;
    if (fwrite(bytes, 1u, size, file) != size) {
        (void)fclose(file);
        return 0;
    }
    return fclose(file) == 0;
}

static int write_success_fixtures(
    const char *root_path,
    const char *widget_path,
    const char *core_path) {
    static const fixture_dependency root_dependencies[] = {
        { LC_LOAD_DYLIB, "@rpath/libWidget.dylib" },
        { LC_LOAD_DYLIB, "@rpath/libCore.dylib" },
        { LC_LOAD_WEAK_DYLIB, "@rpath/libOptional.dylib" },
        { LC_LAZY_LOAD_DYLIB, "@rpath/libDeferred.dylib" }
    };
    static const fixture_dependency widget_dependencies[] = {
        { LC_LOAD_DYLIB, "@loader_path/libCore.dylib" }
    };

    return write_fixture(
            root_path, MACH_FILETYPE_EXECUTE, NULL,
            root_dependencies,
            sizeof(root_dependencies) / sizeof(root_dependencies[0]),
            "@executable_path/../Frameworks") &&
        write_fixture(
            widget_path, MACH_FILETYPE_DYLIB, "@rpath/libWidget.dylib",
            widget_dependencies,
            sizeof(widget_dependencies) / sizeof(widget_dependencies[0]),
            NULL) &&
        write_fixture(
            core_path, MACH_FILETYPE_DYLIB, "@rpath/libCore.dylib",
            NULL, 0u, NULL);
}

static void initialize_options(
    xb_macho_runtime_discovery_options *options,
    xb_macho_path_mapping *mapping,
    const char *root_host_path,
    const char *host_root) {
    static const char root_macho_path[] =
        "/MacRoot/Contents/MacOS/App";
    mapping->macho_prefix = "/MacRoot";
    mapping->host_prefix = host_root;

    memset(options, 0, sizeof(*options));
    options->root_macho_path = root_macho_path;
    options->root_host_path = root_host_path;
    options->executable_macho_path = root_macho_path;
    options->requested_cpu_type = XB_MACHO_CPU_TYPE_X86_64;
    options->path_mappings = mapping;
    options->path_mapping_count = 1u;
}

static int test_successful_recursive_discovery(
    const xb_macho_runtime_discovery_options *options) {
    xb_macho_runtime_discovery_diagnostic diagnostic;
    xb_macho_runtime_discovery_status status;

    status = xb_macho_discover_runtime_dependencies(
        options, &g_result, &diagnostic);
    if (status != XB_MACHO_RUNTIME_DISCOVERY_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_DISCOVERY_OK ||
        g_result.image_count != 3u ||
        g_result.edge_count != 3u ||
        g_result.order_count != 3u ||
        g_result.missing_weak_dependency_count != 1u ||
        g_result.deferred_lazy_dependency_count != 1u)
        return 0;

    if (g_result.images[0].is_root == 0u ||
        strcmp(g_result.images[0].install_name,
               "@xcodebridge-root-0") != 0 ||
        strcmp(g_result.images[1].install_name,
               "@rpath/libWidget.dylib") != 0 ||
        strcmp(g_result.images[2].install_name,
               "@rpath/libCore.dylib") != 0)
        return 0;

    if (strcmp(g_result.images[1].macho_path,
            "/MacRoot/Contents/Frameworks/libWidget.dylib") != 0 ||
        strcmp(g_result.images[2].macho_path,
            "/MacRoot/Contents/Frameworks/libCore.dylib") != 0)
        return 0;

    if (g_result.images[0].dependency_count != 4u ||
        g_result.images[0].dependencies[0].resolved_image_index != 1u ||
        g_result.images[0].dependencies[1].resolved_image_index != 2u ||
        g_result.images[0].dependencies[2].state !=
            XB_MACHO_RUNTIME_DEPENDENCY_MISSING_WEAK ||
        g_result.images[0].dependencies[3].state !=
            XB_MACHO_RUNTIME_DEPENDENCY_DEFERRED_LAZY)
        return 0;

    if (g_result.images[1].dependency_count != 1u ||
        g_result.images[1].dependencies[0].resolved_image_index != 2u ||
        g_result.images[0].runpath_count != 1u ||
        strcmp(g_result.images[0].runpaths[0],
               "@executable_path/../Frameworks") != 0)
        return 0;

    return g_result.dependency_order[0] == 2u &&
           g_result.dependency_order[1] == 1u &&
           g_result.dependency_order[2] == 0u;
}

static int output_unchanged_after_failure(void) {
    return memcmp(&g_result, &g_before_failure, sizeof(g_result)) == 0;
}

static int test_missing_required_dependency(
    const char *root_path,
    const char *widget_path,
    const char *core_path,
    const xb_macho_runtime_discovery_options *options) {
    static const fixture_dependency missing[] = {
        { LC_LOAD_DYLIB, "@rpath/libRequiredMissing.dylib" }
    };
    xb_macho_runtime_discovery_diagnostic diagnostic;
    xb_macho_runtime_discovery_status status;

    if (!write_fixture(root_path, MACH_FILETYPE_EXECUTE, NULL,
            missing, 1u, "@executable_path/../Frameworks") ||
        !write_fixture(widget_path, MACH_FILETYPE_DYLIB,
            "@rpath/libWidget.dylib", NULL, 0u, NULL) ||
        !write_fixture(core_path, MACH_FILETYPE_DYLIB,
            "@rpath/libCore.dylib", NULL, 0u, NULL))
        return 0;

    g_before_failure = g_result;
    status = xb_macho_discover_runtime_dependencies(
        options, &g_result, &diagnostic);
    return status == XB_MACHO_RUNTIME_DISCOVERY_DEPENDENCY_NOT_FOUND &&
        diagnostic.failed_image_index == 0u &&
        diagnostic.failed_dependency_index == 0u &&
        output_unchanged_after_failure();
}

static int test_cycle_detection(
    const char *root_path,
    const char *widget_path,
    const char *core_path,
    const xb_macho_runtime_discovery_options *options) {
    static const fixture_dependency root_dependencies[] = {
        { LC_LOAD_DYLIB, "@rpath/libWidget.dylib" }
    };
    static const fixture_dependency widget_dependencies[] = {
        { LC_LOAD_DYLIB, "@loader_path/../MacOS/App" }
    };
    xb_macho_runtime_discovery_diagnostic diagnostic;
    xb_macho_runtime_discovery_status status;

    if (!write_fixture(root_path, MACH_FILETYPE_EXECUTE, NULL,
            root_dependencies, 1u,
            "@executable_path/../Frameworks") ||
        !write_fixture(widget_path, MACH_FILETYPE_DYLIB,
            "@rpath/libWidget.dylib", widget_dependencies, 1u, NULL) ||
        !write_fixture(core_path, MACH_FILETYPE_DYLIB,
            "@rpath/libCore.dylib", NULL, 0u, NULL))
        return 0;

    g_before_failure = g_result;
    status = xb_macho_discover_runtime_dependencies(
        options, &g_result, &diagnostic);
    return status == XB_MACHO_RUNTIME_DISCOVERY_GRAPH_FAILED &&
        diagnostic.graph_status == XB_DYLD_GRAPH_CYCLE &&
        output_unchanged_after_failure();
}

static int test_path_traversal_rejection(
    const char *root_path,
    const char *widget_path,
    const char *core_path,
    const xb_macho_runtime_discovery_options *options) {
    static const fixture_dependency root_dependencies[] = {
        { LC_LOAD_DYLIB, "@rpath/libWidget.dylib" }
    };
    static const fixture_dependency widget_dependencies[] = {
        { LC_LOAD_DYLIB, "@loader_path/../../../../outside.dylib" }
    };
    xb_macho_runtime_discovery_diagnostic diagnostic;
    xb_macho_runtime_discovery_status status;

    if (!write_fixture(root_path, MACH_FILETYPE_EXECUTE, NULL,
            root_dependencies, 1u,
            "@executable_path/../Frameworks") ||
        !write_fixture(widget_path, MACH_FILETYPE_DYLIB,
            "@rpath/libWidget.dylib", widget_dependencies, 1u, NULL) ||
        !write_fixture(core_path, MACH_FILETYPE_DYLIB,
            "@rpath/libCore.dylib", NULL, 0u, NULL))
        return 0;

    g_before_failure = g_result;
    status = xb_macho_discover_runtime_dependencies(
        options, &g_result, &diagnostic);
    return status == XB_MACHO_RUNTIME_DISCOVERY_PATH_TRAVERSAL &&
        diagnostic.namespace_status == XB_MACHO_NAMESPACE_PATH_TRAVERSAL &&
        output_unchanged_after_failure();
}

int main(int argc, char **argv) {
    xb_macho_runtime_discovery_options options;
    xb_macho_path_mapping mapping;
    char root_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];
    char widget_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];
    char core_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];

    if (argc != 2) return 10;
    if (!make_path(root_path, sizeof(root_path), argv[1],
            "Contents\\MacOS\\App") ||
        !make_path(widget_path, sizeof(widget_path), argv[1],
            "Contents\\Frameworks\\libWidget.dylib") ||
        !make_path(core_path, sizeof(core_path), argv[1],
            "Contents\\Frameworks\\libCore.dylib"))
        return 11;

    initialize_options(&options, &mapping, root_path, argv[1]);

    if (!write_success_fixtures(root_path, widget_path, core_path))
        return 12;
    if (!test_successful_recursive_discovery(&options)) return 1;
    if (!test_missing_required_dependency(
            root_path, widget_path, core_path, &options))
        return 2;
    if (!test_cycle_detection(
            root_path, widget_path, core_path, &options))
        return 3;
    if (!test_path_traversal_rejection(
            root_path, widget_path, core_path, &options))
        return 4;

    puts("XB9_62_RECURSIVE_MACHO_DEPENDENCY_DISCOVERY_OK");
    return 0;
}
