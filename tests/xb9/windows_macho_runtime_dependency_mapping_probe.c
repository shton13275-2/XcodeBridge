#include "macho_runtime_dependency_mapping.h"
#include "macho_chained_fixups.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FIXTURE_FILE_SIZE 0x3000u
#define MACH_HEADER_SIZE 32u
#define LC_SEGMENT_64 UINT32_C(0x19)
#define LC_LOAD_DYLIB UINT32_C(0x0000000C)
#define LC_ID_DYLIB UINT32_C(0x0000000D)
#define LC_RPATH UINT32_C(0x8000001C)
#define LC_SYMTAB UINT32_C(0x02)
#define LC_DYLD_INFO_ONLY UINT32_C(0x80000022)
#define LC_DYLD_EXPORTS_TRIE UINT32_C(0x80000033)
#define LC_DYLD_CHAINED_FIXUPS UINT32_C(0x80000034)
#define MH_EXECUTE UINT32_C(2)
#define MH_DYLIB UINT32_C(6)
#define TEXT_VM UINT64_C(0x100000000)

static xb_macho_runtime_discovery_result g_discovery;
static xb_macho_runtime_dependency_mapping_result g_mapping;
static xb_macho_runtime_dependency_mapping_result g_unchanged;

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

static int append_host_path(
    char *output,
    size_t capacity,
    const char *root,
    const char *suffix) {
    if (strcpy_s(output, capacity, root) != 0 ||
        strcat_s(output, capacity, "\\") != 0 ||
        strcat_s(output, capacity, suffix) != 0)
        return 0;
    return 1;
}

static size_t add_segment(
    uint8_t *bytes,
    size_t cursor,
    const char *name,
    uint64_t vm_address,
    uint64_t file_offset,
    int32_t protection) {
    size_t i;
    put32(bytes, cursor, LC_SEGMENT_64);
    put32(bytes, cursor + 4u, 72u);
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
    return cursor + 72u;
}

static size_t add_dylib_command(
    uint8_t *bytes,
    size_t cursor,
    uint32_t command,
    const char *name) {
    size_t name_size = strlen(name) + 1u;
    size_t raw_size = 24u + name_size;
    size_t command_size = (raw_size + 3u) & ~(size_t)3u;

    put32(bytes, cursor, command);
    put32(bytes, cursor + 4u, (uint32_t)command_size);
    put32(bytes, cursor + 8u, 24u);
    put32(bytes, cursor + 12u, 1u);
    put32(bytes, cursor + 16u, UINT32_C(0x00010000));
    put32(bytes, cursor + 20u, UINT32_C(0x00010000));
    memcpy(bytes + cursor + 24u, name, name_size);
    return cursor + command_size;
}

static size_t add_rpath(
    uint8_t *bytes,
    size_t cursor,
    const char *runpath) {
    size_t path_size = strlen(runpath) + 1u;
    size_t raw_size = 12u + path_size;
    size_t command_size = (raw_size + 3u) & ~(size_t)3u;

    put32(bytes, cursor, LC_RPATH);
    put32(bytes, cursor + 4u, (uint32_t)command_size);
    put32(bytes, cursor + 8u, 12u);
    memcpy(bytes + cursor + 12u, runpath, path_size);
    return cursor + command_size;
}


static size_t add_dyld_info(
    uint8_t *bytes,
    size_t cursor,
    uint32_t rebase_offset,
    uint32_t rebase_size,
    uint32_t bind_offset,
    uint32_t bind_size) {
    put32(bytes, cursor, LC_DYLD_INFO_ONLY);
    put32(bytes, cursor + 4u, 48u);
    put32(bytes, cursor + 8u, rebase_offset);
    put32(bytes, cursor + 12u, rebase_size);
    put32(bytes, cursor + 16u, bind_offset);
    put32(bytes, cursor + 20u, bind_size);
    return cursor + 48u;
}

static size_t add_dyld_info_with_exports_trie(uint8_t *bytes, size_t cursor) {
    put32(bytes, cursor, LC_DYLD_INFO_ONLY);
    put32(bytes, cursor + 4u, 48u);
    put32(bytes, cursor + 40u, UINT32_C(0x2600));
    put32(bytes, cursor + 44u, 20u);
    return cursor + 48u;
}

static size_t add_symtab(uint8_t *bytes, size_t cursor) {
    put32(bytes, cursor, LC_SYMTAB);
    put32(bytes, cursor + 4u, 24u);
    put32(bytes, cursor + 8u, UINT32_C(0x2500));
    put32(bytes, cursor + 12u, 1u);
    put32(bytes, cursor + 16u, UINT32_C(0x2510));
    put32(bytes, cursor + 20u, 13u);
    return cursor + 24u;
}

static size_t add_exports_trie_command(uint8_t *bytes, size_t cursor) {
    put32(bytes, cursor, LC_DYLD_EXPORTS_TRIE);
    put32(bytes, cursor + 4u, 16u);
    put32(bytes, cursor + 8u, UINT32_C(0x2600));
    put32(bytes, cursor + 12u, 20u);
    return cursor + 16u;
}

static void write_export_trie(uint8_t *bytes) {
    static const uint8_t trie[] = {
        0x00u, 0x01u,
        '_','c','o','r','e','_','e','n','t','r','y',0x00u,
        0x0Fu, 0x03u, 0x00u, 0x80u, 0x08u, 0x00u
    };
    memcpy(bytes + 0x2600u, trie, sizeof(trie));
}
static size_t build_root(uint8_t *bytes) {
    size_t cursor = MACH_HEADER_SIZE;
    uint32_t command_count = 2u;

    memset(bytes, 0, 0x1000u);
    cursor = add_dylib_command(
        bytes, cursor, LC_LOAD_DYLIB, "@rpath/libWidget.dylib");
    cursor = add_rpath(
        bytes, cursor, "@executable_path/../Frameworks");

    put32(bytes, 0u, UINT32_C(0xFEEDFACF));
    put32(bytes, 4u, XB_MACHO_CPU_TYPE_X86_64);
    put32(bytes, 8u, 3u);
    put32(bytes, 12u, MH_EXECUTE);
    put32(bytes, 16u, command_count);
    put32(bytes, 20u, (uint32_t)(cursor - MACH_HEADER_SIZE));
    return 0x1000u;
}

static void build_widget_chained_import_payload(uint8_t *payload) {
    static const char symbol[] = "_core_entry";
    memset(payload, 0, 84u);
    put32(payload, 0u, 0u);       /* fixups version */
    put32(payload, 4u, 28u);      /* starts_offset */
    put32(payload, 8u, 68u);      /* imports_offset */
    put32(payload, 12u, 72u);     /* symbols_offset */
    put32(payload, 16u, 1u);      /* imports_count */
    put32(payload, 20u, 1u);      /* DYLD_CHAINED_IMPORT */
    put32(payload, 24u, 0u);      /* uncompressed symbols */
    put32(payload, 28u, 3u);      /* three segment starts records */
    put32(payload, 32u, 0u);
    put32(payload, 36u, 16u);     /* __DATA starts-in-segment record */
    put32(payload, 40u, 0u);
    put32(payload, 44u, 24u);     /* starts-in-segment size */
    put16(payload, 48u, 4096u);
    put16(payload, 50u, 6u);      /* DYLD_CHAINED_PTR_64_OFFSET */
    put64(payload, 52u, UINT64_C(0x1000));
    put32(payload, 60u, 0u);
    put16(payload, 64u, 1u);      /* one page */
    put16(payload, 66u, UINT16_C(0x80)); /* rebase at +0x80, bind at +0x88 */
    put32(payload, 68u, 1u);      /* library ordinal 1, import addend 0 */
    memcpy(payload + 72u, symbol, sizeof(symbol));
}

static size_t build_dylib(
    uint8_t *bytes,
    const char *install_name,
    const char *dependency_name,
    int add_chained_fixups,
    int change_dependency,
    int add_bind_stream,
    int add_rebase_stream,
    int add_export_symbol,
    int add_export_trie,
    int add_export_trie_via_dyld_info,
    int malformed_rebase_target) {
    static const uint8_t bind_stream[] = {
        0x11u, 0x40u,
        '_','c','o','r','e','_','e','n','t','r','y',0x00u,
        0x51u, 0x71u, 0x80u, 0x02u, 0x90u, 0x00u
    };
    static const uint8_t rebase_stream[] = {
        0x11u, 0x21u, 0x80u, 0x04u, 0x51u, 0x00u
    };
    static const char export_strings[] = "\0_core_entry";
    size_t cursor = MACH_HEADER_SIZE;
    uint32_t command_count = 3u;

    memset(bytes, 0, FIXTURE_FILE_SIZE);
    cursor = add_segment(bytes, cursor, "__TEXT", TEXT_VM, 0u, 5);
    cursor = add_segment(bytes, cursor, "__DATA",
        TEXT_VM + UINT64_C(0x1000), UINT64_C(0x1000), 3);
    cursor = add_segment(bytes, cursor, "__LINKEDIT",
        TEXT_VM + UINT64_C(0x2000), UINT64_C(0x2000), 1);

    cursor = add_dylib_command(
        bytes, cursor, LC_ID_DYLIB, install_name);
    ++command_count;
    if (dependency_name != NULL) {
        cursor = add_dylib_command(
            bytes, cursor, LC_LOAD_DYLIB,
            change_dependency ? "@loader_path/libDifferent.dylib"
                              : dependency_name);
        ++command_count;
    }
    if (strcmp(install_name, "@rpath/libWidget.dylib") == 0) {
        cursor = add_rpath(bytes, cursor, "@loader_path/Frameworks");
        ++command_count;
    }
    if (add_bind_stream || add_rebase_stream) {
        cursor = add_dyld_info(
            bytes, cursor,
            add_rebase_stream ? UINT32_C(0x2300) : 0u,
            add_rebase_stream ? (uint32_t)sizeof(rebase_stream) : 0u,
            add_bind_stream ? UINT32_C(0x2400) : 0u,
            add_bind_stream ? (uint32_t)sizeof(bind_stream) : 0u);
        ++command_count;
    }
    if (add_export_symbol) {
        cursor = add_symtab(bytes, cursor);
        ++command_count;
    }
    if (add_export_trie) {
        cursor = add_exports_trie_command(bytes, cursor);
        ++command_count;
    }
    if (add_export_trie_via_dyld_info) {
        cursor = add_dyld_info_with_exports_trie(bytes, cursor);
        ++command_count;
    }
    if (add_chained_fixups) {
        put32(bytes, cursor, LC_DYLD_CHAINED_FIXUPS);
        put32(bytes, cursor + 4u, 16u);
        put32(bytes, cursor + 8u, UINT32_C(0x2800));
        put32(bytes, cursor + 12u,
              add_chained_fixups == 2 ? 84u : 4u);
        cursor += 16u;
        ++command_count;
    }

    put32(bytes, 0u, UINT32_C(0xFEEDFACF));
    put32(bytes, 4u, XB_MACHO_CPU_TYPE_X86_64);
    put32(bytes, 8u, 3u);
    put32(bytes, 12u, MH_DYLIB);
    put32(bytes, 16u, command_count);
    put32(bytes, 20u, (uint32_t)(cursor - MACH_HEADER_SIZE));

    bytes[0x400u] = (uint8_t)install_name[10];
    bytes[0x401u] = 0xA2u;
    bytes[0x1200u] = 0xB1u;
    bytes[0x1201u] = 0xB2u;
    bytes[0x2200u] = 0xC1u;
    bytes[0x2201u] = 0xC2u;
    if (add_bind_stream) {
        memcpy(bytes + 0x2400u, bind_stream, sizeof(bind_stream));
    }
    if (add_rebase_stream) {
        memcpy(bytes + 0x2300u, rebase_stream, sizeof(rebase_stream));
        put64(bytes, 0x1200u, malformed_rebase_target
            ? TEXT_VM + UINT64_C(0x9000)
            : TEXT_VM + UINT64_C(0x450));
    }
    if (add_export_symbol) {
        put32(bytes, 0x2500u, 1u);
        bytes[0x2504u] = 0x0Fu; /* N_SECT | N_EXT */
        bytes[0x2505u] = 1u;
        put64(bytes, 0x2508u, TEXT_VM + UINT64_C(0x400));
        memcpy(bytes + 0x2510u, export_strings, sizeof(export_strings));
    }
    if (add_export_trie || add_export_trie_via_dyld_info)
        write_export_trie(bytes);
    if (add_chained_fixups == 2) {
        build_widget_chained_import_payload(bytes + 0x2800u);
        /* Match the root fixture: next=2 * 4-byte stride reaches +8. */
        put64(bytes, 0x1080u,
              (UINT64_C(2) << 51u) | UINT64_C(0x20));
        put64(bytes, 0x1088u,
              (UINT64_C(1) << 63u) | (UINT64_C(3) << 24u));
    }
    return FIXTURE_FILE_SIZE;
}

static int write_bytes(
    const char *path,
    const uint8_t *bytes,
    size_t size) {
    FILE *file = NULL;
    if (fopen_s(&file, path, "wb") != 0 || file == NULL) return 0;
    if (fwrite(bytes, 1u, size, file) != size) {
        (void)fclose(file);
        return 0;
    }
    return fclose(file) == 0;
}

static int write_root(const char *path) {
    uint8_t bytes[0x1000u];
    return write_bytes(path, bytes, build_root(bytes));
}

static int write_widget(
    const char *path,
    int chained,
    int change_dependency) {
    uint8_t bytes[FIXTURE_FILE_SIZE];
    size_t size = build_dylib(
        bytes, "@rpath/libWidget.dylib",
        "@loader_path/libCore.dylib", chained, change_dependency,
        1, 1, 0, 0, 0, 0);
    return write_bytes(path, bytes, size);
}


static int write_widget_with_bad_rebase_target(const char *path) {
    uint8_t bytes[FIXTURE_FILE_SIZE];
    size_t size = build_dylib(
        bytes, "@rpath/libWidget.dylib",
        "@loader_path/libCore.dylib", 0, 0, 1, 1, 0, 0, 0, 1);
    return write_bytes(path, bytes, size);
}

static int write_core_without_export(const char *path) {
    uint8_t bytes[FIXTURE_FILE_SIZE];
    size_t size = build_dylib(
        bytes, "@rpath/libCore.dylib", NULL, 0, 0,
        0, 0, 0, 0, 0, 0);
    return write_bytes(path, bytes, size);
}

static int write_core(const char *path) {
    uint8_t bytes[FIXTURE_FILE_SIZE];
    size_t size = build_dylib(
        bytes, "@rpath/libCore.dylib", NULL, 0, 0,
        0, 0, 1, 0, 0, 0);
    return write_bytes(path, bytes, size);
}

static int write_core_with_export_trie(const char *path) {
    uint8_t bytes[FIXTURE_FILE_SIZE];
    size_t size = build_dylib(
        bytes, "@rpath/libCore.dylib", NULL, 0, 0,
        0, 0, 0, 1, 0, 0);
    return write_bytes(path, bytes, size);
}

static int write_core_with_dyld_info_export_trie(const char *path) {
    uint8_t bytes[FIXTURE_FILE_SIZE];
    size_t size = build_dylib(
        bytes, "@rpath/libCore.dylib", NULL, 0, 0,
        0, 0, 0, 0, 1, 0);
    return write_bytes(path, bytes, size);
}

static void initialize_options(
    xb_macho_runtime_discovery_options *options,
    xb_macho_path_mapping *mapping,
    const char *root_host_path,
    const char *host_root) {
    mapping->macho_prefix = "/MacRoot";
    mapping->host_prefix = host_root;
    memset(options, 0, sizeof(*options));
    options->root_macho_path = "/MacRoot/Contents/MacOS/App";
    options->root_host_path = root_host_path;
    options->executable_macho_path = options->root_macho_path;
    options->requested_cpu_type = XB_MACHO_CPU_TYPE_X86_64;
    options->path_mappings = mapping;
    options->path_mapping_count = 1u;
}

static int build_discovery(
    const char *root_path,
    const char *widget_path,
    const char *core_path,
    const char *host_root) {
    xb_macho_runtime_discovery_options options;
    xb_macho_path_mapping mapping;
    xb_macho_runtime_discovery_diagnostic diagnostic;

    if (!write_root(root_path) ||
        !write_widget(widget_path, 0, 0) ||
        !write_core(core_path))
        return 0;

    initialize_options(&options, &mapping, root_path, host_root);
    return xb_macho_discover_runtime_dependencies(
        &options, &g_discovery, &diagnostic) ==
            XB_MACHO_RUNTIME_DISCOVERY_OK &&
        g_discovery.image_count == 3u &&
        g_discovery.edge_count == 2u &&
        g_discovery.order_count == 3u;
}

static int test_mapping_success(void) {
    xb_macho_runtime_dependency_mapping_diagnostic diagnostic;
    xb_macho_runtime_dependency_mapping_status status;
    const uint8_t *widget_text;
    const uint8_t *core_data;
    const uint8_t *widget_bind_slot;
    const uint8_t *core_symbol;
    const uint8_t *widget_rebase_slot;
    const uint8_t *widget_rebase_target;
    uint64_t bound_pointer = 0u;
    uint64_t rebased_pointer = 0u;

    status = xb_macho_map_discovered_dylib_images(
        &g_discovery, &g_mapping, &diagnostic);
    if (status != XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_OK ||
        g_mapping.image_count != 2u ||
        g_mapping.edge_count != 1u ||
        g_mapping.discovery_image_indices[0] != 1u ||
        g_mapping.discovery_image_indices[1] != 2u ||
        g_mapping.transaction.status != XB_MACHO_RUNTIME_OK ||
        g_mapping.transaction.mapped_count != 2u ||
        g_mapping.transaction.bound_count != 2u ||
        g_mapping.transaction.order_count != 2u ||
        g_mapping.transaction.dependency_order[0] != 1u ||
        g_mapping.transaction.dependency_order[1] != 0u)
        return 0;

    if (g_mapping.images[0].runtime_image.mapped_image.allocation == NULL ||
        g_mapping.images[1].runtime_image.mapped_image.allocation == NULL ||
        strcmp(g_mapping.images[0].runtime_image.mapped_image.install_name,
               "@rpath/libWidget.dylib") != 0 ||
        strcmp(g_mapping.images[1].runtime_image.mapped_image.install_name,
               "@rpath/libCore.dylib") != 0)
        return 0;

    widget_text = (const uint8_t *)xb_macho_dylib_vm_address_to_host(
        &g_mapping.images[0].runtime_image.mapped_image,
        TEXT_VM + UINT64_C(0x400));
    core_data = (const uint8_t *)xb_macho_dylib_vm_address_to_host(
        &g_mapping.images[1].runtime_image.mapped_image,
        TEXT_VM + UINT64_C(0x1000) + UINT64_C(0x200));
    widget_bind_slot = (const uint8_t *)xb_macho_dylib_vm_address_to_host(
        &g_mapping.images[0].runtime_image.mapped_image,
        TEXT_VM + UINT64_C(0x1000) + UINT64_C(0x100));
    core_symbol = (const uint8_t *)xb_macho_dylib_vm_address_to_host(
        &g_mapping.images[1].runtime_image.mapped_image,
        TEXT_VM + UINT64_C(0x400));
    widget_rebase_slot = (const uint8_t *)xb_macho_dylib_vm_address_to_host(
        &g_mapping.images[0].runtime_image.mapped_image,
        TEXT_VM + UINT64_C(0x1200));
    widget_rebase_target = (const uint8_t *)xb_macho_dylib_vm_address_to_host(
        &g_mapping.images[0].runtime_image.mapped_image,
        TEXT_VM + UINT64_C(0x450));
    if (widget_text == NULL || core_data == NULL ||
        widget_bind_slot == NULL || core_symbol == NULL ||
        widget_rebase_slot == NULL || widget_rebase_target == NULL ||
        widget_text[1] != 0xA2u || core_data[0] != 0xB1u)
        return 0;
    memcpy(&bound_pointer, widget_bind_slot, sizeof(bound_pointer));
    memcpy(&rebased_pointer, widget_rebase_slot, sizeof(rebased_pointer));
    if (bound_pointer != (uint64_t)(uintptr_t)core_symbol ||
        rebased_pointer != (uint64_t)(uintptr_t)widget_rebase_target)
        return 0;

    if (!xb_macho_release_discovered_dylib_images(&g_mapping) ||
        g_mapping.image_count != 0u)
        return 0;
    return 1;
}

static int test_dependency_import_bridge_override(
    const char *widget_path,
    const char *core_path) {
    static const xb_macho_import_bridge_entry bridge_entry = {
        "_core_entry",
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_EXT80_UNARY_TO_BINARY64_UNARY,
        XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64,
        XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64,
        UINT64_C(0x12345000)
    };
    const xb_macho_import_bridge_registry registry = { &bridge_entry, 1u };
    xb_macho_runtime_dependency_mapping_diagnostic diagnostic;
    xb_macho_runtime_dependency_mapping_status status;
    const uint8_t *classic_slot;
    const uint8_t *chained_slot;
    uint64_t classic_value = 0u, chained_value = 0u;

    {
        uint8_t validation_bytes[FIXTURE_FILE_SIZE];
        xb_chained_segment_layout layouts[3];
        xb_chained_fixups_summary summary;
        xb_chained_fixups_status chain_status;
        xb_macho_dylib_image_plan image_plan;
        xb_macho_dylib_map_status image_status;
        (void)build_dylib(
            validation_bytes, "@rpath/libWidget.dylib",
            "@loader_path/libCore.dylib", 2, 0, 1, 0, 0, 0, 0, 0);
        memset(layouts, 0, sizeof(layouts));
        layouts[0].vm_address = TEXT_VM;
        layouts[0].vm_size = UINT64_C(0x1000);
        layouts[0].file_offset = 0u;
        layouts[0].file_size = UINT64_C(0x1000);
        layouts[1].vm_address = TEXT_VM + UINT64_C(0x1000);
        layouts[1].vm_size = UINT64_C(0x1000);
        layouts[1].file_offset = UINT64_C(0x1000);
        layouts[1].file_size = UINT64_C(0x1000);
        layouts[2].vm_address = TEXT_VM + UINT64_C(0x2000);
        layouts[2].vm_size = UINT64_C(0x1000);
        layouts[2].file_offset = UINT64_C(0x2000);
        layouts[2].file_size = UINT64_C(0x1000);
        chain_status = xb_macho_validate_chained_fixups(
            validation_bytes, sizeof(validation_bytes), UINT32_C(0x2800),
            84u, layouts, 3u, TEXT_VM, 1u, &summary);
        image_status = xb_macho_validate_dylib_image(
            validation_bytes, sizeof(validation_bytes), &image_plan);
        printf("XB9_85_DEBUG_CHAIN_STATUS=%d IMAGE_STATUS=%d\\n",
            (int)chain_status, (int)image_status);
    }

    {
        uint8_t widget_bytes[FIXTURE_FILE_SIZE];
        size_t widget_size = build_dylib(
            widget_bytes, "@rpath/libWidget.dylib",
            "@loader_path/libCore.dylib", 2, 0, 1, 0, 0, 0, 0, 0);
        if (!write_bytes(widget_path, widget_bytes, widget_size) ||
            !write_core(core_path)) {
            puts("XB9_85_DEBUG_FIXTURE_WRITE_FAILED");
            return 0;
        }
    }
    status = xb_macho_map_discovered_dylib_images_with_import_bridges(
        &g_discovery, &registry, &g_mapping, &diagnostic);
    if (status != XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_OK ||
        g_mapping.image_count != 2u ||
        g_mapping.transaction.status != XB_MACHO_RUNTIME_OK ||
        g_mapping.transaction.bound_count != 2u) {
        printf("XB9_85_DEBUG_MAP_FAILED status=%d diagnostic=%d transaction=%d images=%llu bound=%llu\\n",
            (int)status, (int)diagnostic.status,
            (int)g_mapping.transaction.status,
            (unsigned long long)g_mapping.image_count,
            (unsigned long long)g_mapping.transaction.bound_count);
        printf("XB9_85_DEBUG_MAPPER_STATUS=%d FAILED_IMAGE=%lu\\n",
            (int)diagnostic.mapper_status,
            (unsigned long)diagnostic.failed_discovery_image_index);
        return 0;
    }

    classic_slot = (const uint8_t *)xb_macho_dylib_vm_address_to_host(
        &g_mapping.images[0].runtime_image.mapped_image,
        TEXT_VM + UINT64_C(0x1100));
    chained_slot = (const uint8_t *)xb_macho_dylib_vm_address_to_host(
        &g_mapping.images[0].runtime_image.mapped_image,
        TEXT_VM + UINT64_C(0x1088));
    if (classic_slot == NULL || chained_slot == NULL) {
        puts("XB9_85_DEBUG_SLOT_LOOKUP_FAILED");
        (void)xb_macho_release_discovered_dylib_images(&g_mapping);
        return 0;
    }
    memcpy(&classic_value, classic_slot, sizeof(classic_value));
    memcpy(&chained_value, chained_slot, sizeof(chained_value));

    /* The same exact-symbol override is selected by both bind formats.
     * Chained imports retain the format-6 inline pointer addend (+3). */
    if (classic_value != bridge_entry.bridge_address ||
        chained_value != bridge_entry.bridge_address + UINT64_C(3)) {
        printf("XB9_85_DEBUG_POINTERS classic=%llx chained=%llx expected=%llx\\n",
            (unsigned long long)classic_value,
            (unsigned long long)chained_value,
            (unsigned long long)bridge_entry.bridge_address);
        (void)xb_macho_release_discovered_dylib_images(&g_mapping);
        return 0;
    }

    return xb_macho_release_discovered_dylib_images(&g_mapping);
}

static int test_stale_dependency_metadata(
    const char *widget_path,
    const char *core_path) {
    xb_macho_runtime_dependency_mapping_result untouched;
    xb_macho_runtime_dependency_mapping_diagnostic diagnostic;
    xb_macho_runtime_dependency_mapping_status status;

    memset(&untouched, 0, sizeof(untouched));
    g_unchanged = untouched;
    if (!write_widget(widget_path, 0, 1) || !write_core(core_path))
        return 0;
    status = xb_macho_map_discovered_dylib_images(
        &g_discovery, &untouched, &diagnostic);
    return status ==
            XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_METADATA_MISMATCH &&
        memcmp(&untouched, &g_unchanged, sizeof(untouched)) == 0;
}


static int test_missing_export_rolls_back(
    const char *widget_path,
    const char *core_path) {
    xb_macho_runtime_dependency_mapping_result untouched;
    xb_macho_runtime_dependency_mapping_diagnostic diagnostic;
    xb_macho_runtime_dependency_mapping_status status;

    memset(&untouched, 0, sizeof(untouched));
    g_unchanged = untouched;
    if (!write_widget(widget_path, 0, 0) ||
        !write_core_without_export(core_path))
        return 0;
    status = xb_macho_map_discovered_dylib_images(
        &g_discovery, &untouched, &diagnostic);
    return status ==
            XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_TRANSACTION_FAILED &&
        diagnostic.transaction_status == XB_MACHO_RUNTIME_BIND_FAILED &&
        memcmp(&untouched, &g_unchanged, sizeof(untouched)) == 0;
}

static int test_mapper_rejects_bad_rebase_target(
    const char *widget_path,
    const char *core_path) {
    xb_macho_runtime_dependency_mapping_result untouched;
    xb_macho_runtime_dependency_mapping_diagnostic diagnostic;
    xb_macho_runtime_dependency_mapping_status status;

    memset(&untouched, 0, sizeof(untouched));
    g_unchanged = untouched;
    if (!write_widget_with_bad_rebase_target(widget_path) ||
        !write_core(core_path))
        return 0;
    status = xb_macho_map_discovered_dylib_images(
        &g_discovery, &untouched, &diagnostic);
    return status ==
            XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAPPER_REJECTED &&
        diagnostic.mapper_status == XB_MACHO_DYLIB_MAP_MALFORMED &&
        memcmp(&untouched, &g_unchanged, sizeof(untouched)) == 0;
}
static int test_mapper_rejects_unhandled_fixups(
    const char *widget_path,
    const char *core_path) {
    xb_macho_runtime_dependency_mapping_result untouched;
    xb_macho_runtime_dependency_mapping_diagnostic diagnostic;
    xb_macho_runtime_dependency_mapping_status status;

    memset(&untouched, 0, sizeof(untouched));
    g_unchanged = untouched;
    if (!write_widget(widget_path, 1, 0) || !write_core(core_path))
        return 0;
    status = xb_macho_map_discovered_dylib_images(
        &g_discovery, &untouched, &diagnostic);
    return status == XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAPPER_REJECTED &&
        diagnostic.mapper_status == XB_MACHO_DYLIB_MAP_MALFORMED &&
        memcmp(&untouched, &g_unchanged, sizeof(untouched)) == 0;
}

static int test_export_trie_binding(
    const char *root_path,
    const char *widget_path,
    const char *core_path,
    const char *host_root,
    int use_dyld_info_command) {
    xb_macho_runtime_discovery_options options;
    xb_macho_path_mapping mapping;
    xb_macho_runtime_discovery_diagnostic discovery_diagnostic;
    xb_macho_runtime_dependency_mapping_diagnostic mapping_diagnostic;
    xb_macho_runtime_dependency_mapping_status status;
    const uint8_t *bind_slot;
    const uint8_t *exported_symbol;
    uint64_t bound_pointer = 0u;

    if (!write_root(root_path) ||
        !write_widget(widget_path, 0, 0) ||
        !(use_dyld_info_command
            ? write_core_with_dyld_info_export_trie(core_path)
            : write_core_with_export_trie(core_path)))
        return 0;
    initialize_options(&options, &mapping, root_path, host_root);
    if (xb_macho_discover_runtime_dependencies(
            &options, &g_discovery, &discovery_diagnostic) !=
        XB_MACHO_RUNTIME_DISCOVERY_OK)
        return 0;

    status = xb_macho_map_discovered_dylib_images(
        &g_discovery, &g_mapping, &mapping_diagnostic);
    if (status != XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_OK)
        return 0;
    bind_slot = (const uint8_t *)xb_macho_dylib_vm_address_to_host(
        &g_mapping.images[0].runtime_image.mapped_image,
        TEXT_VM + UINT64_C(0x1000) + UINT64_C(0x100));
    exported_symbol = (const uint8_t *)xb_macho_dylib_vm_address_to_host(
        &g_mapping.images[1].runtime_image.mapped_image,
        TEXT_VM + UINT64_C(0x400));
    if (bind_slot == NULL || exported_symbol == NULL) {
        (void)xb_macho_release_discovered_dylib_images(&g_mapping);
        return 0;
    }
    memcpy(&bound_pointer, bind_slot, sizeof(bound_pointer));
    if (bound_pointer != (uint64_t)(uintptr_t)exported_symbol) {
        (void)xb_macho_release_discovered_dylib_images(&g_mapping);
        return 0;
    }
    return xb_macho_release_discovered_dylib_images(&g_mapping);
}

int main(int argc, char **argv) {
    char root_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];
    char widget_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];
    char core_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];

    if (argc != 2) return 10;
    if (!append_host_path(root_path, sizeof(root_path), argv[1],
            "Contents\\MacOS\\App") ||
        !append_host_path(widget_path, sizeof(widget_path), argv[1],
            "Contents\\Frameworks\\libWidget.dylib") ||
        !append_host_path(core_path, sizeof(core_path), argv[1],
            "Contents\\Frameworks\\libCore.dylib"))
        return 11;

    if (!build_discovery(root_path, widget_path, core_path, argv[1]))
        return 12;
    if (!test_mapping_success()) return 1;
    if (!test_dependency_import_bridge_override(widget_path, core_path))
        return 8;
    if (!test_mapper_rejects_bad_rebase_target(widget_path, core_path)) return 2;
    if (!test_stale_dependency_metadata(widget_path, core_path)) return 3;
    if (!test_mapper_rejects_unhandled_fixups(widget_path, core_path)) return 4;
    if (!test_missing_export_rolls_back(widget_path, core_path)) return 5;
    if (!test_export_trie_binding(root_path, widget_path, core_path,
                                  argv[1], 0)) return 6;
    if (!test_export_trie_binding(root_path, widget_path, core_path,
                                  argv[1], 1)) return 7;

    puts("XB9_85_DEPENDENCY_CLASSIC_IMPORT_BRIDGE_OK");
    puts("XB9_85_DEPENDENCY_CHAINED_IMPORT_BRIDGE_OK");
    puts("XB9_66_CLASSIC_REBASE_BINDING_OK");
    return 0;
}
