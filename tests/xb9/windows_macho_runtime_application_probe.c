#include "macho_runtime_application.h"

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

#define MACH_HEADER_SIZE 32u
#define ROOT_FILE_SIZE 0x3000u
#define DYLIB_FILE_SIZE 0x3000u
#define LC_SEGMENT_64 UINT32_C(0x19)
#define LC_MAIN UINT32_C(0x80000028)
#define LC_LOAD_DYLIB UINT32_C(0x0000000C)
#define LC_ID_DYLIB UINT32_C(0x0000000D)
#define LC_RPATH UINT32_C(0x8000001C)
#define LC_DYLD_INFO_ONLY UINT32_C(0x80000022)
#define LC_DYLD_CHAINED_FIXUPS UINT32_C(0x80000034)
#define LC_SYMTAB UINT32_C(0x00000002)
#define ROOT_CHAINED_FIXUPS_OFFSET UINT32_C(0x2100)
#define ROOT_CHAINED_FIXUPS_SIZE UINT32_C(85)
#define MH_EXECUTE UINT32_C(2)
#define MH_DYLIB UINT32_C(6)
#define CPU_X86_64 UINT32_C(0x01000007)
#define ROOT_VM UINT64_C(0x300000000)
#define DYLIB_VM UINT64_C(0x400000000)
#define CORE_VM UINT64_C(0x500000000)
#define PROVIDER_NAME "@rpath/libRootProvider.dylib"
#define CORE_NAME "@loader_path/libRootCore.dylib"
#define PROVIDER_RPATH "@executable_path/../Frameworks"

/* The shared XB9-82 assembly object contains the fixed-target legacy thunk. */
double __cdecl xb9_windows_double_callback(double value) {
    return value;
}

static double __cdecl xb9_root_symbol_binary64_callback(double value) {
    return value * 2.0 + 0.25;
}

static volatile unsigned g_pointer_unary_callback_calls = 0u;

static uintptr_t __cdecl xb9_root_symbol_pointer_callback(uintptr_t value) {
    ++g_pointer_unary_callback_calls;
    return (value ^ UINT64_C(0xA5A55A5AF00F0FF0)) +
           UINT64_C(0x0000000000010203);
}

extern uintptr_t xb9_test_call_sysv_pointer_unary_entry_win64(
    void *entry_point, uintptr_t value);

static double __cdecl xb9_heterogeneous_ext80_callback(double value) {
    return value * 1.5 + 0.125;
}

static uintptr_t __cdecl xb9_heterogeneous_pointer_binary_callback(
    uintptr_t first, uintptr_t second) {
    return (first ^ UINT64_C(0xA5A5)) + second * UINT64_C(17);
}

static uintptr_t __cdecl xb9_heterogeneous_pointer_quad_callback(
    uintptr_t first, uintptr_t second, uintptr_t third, uintptr_t fourth) {
    return first + second * UINT64_C(3) +
           third * UINT64_C(5) + fourth * UINT64_C(7);
}

static volatile unsigned g_pointer_septenary_callback_calls = 0u;

static uintptr_t xb9_septenary_result(
    uintptr_t first, uintptr_t second, uintptr_t third, uintptr_t fourth,
    uintptr_t fifth, uintptr_t sixth, uintptr_t seventh) {
    return (first ^ UINT64_C(0x1122334455667788)) +
           second * UINT64_C(3) + third * UINT64_C(5) +
           fourth * UINT64_C(7) + fifth * UINT64_C(11) +
           sixth * UINT64_C(13) + seventh * UINT64_C(17);
}

static uintptr_t __cdecl xb9_heterogeneous_pointer_septenary_callback(
    uintptr_t first, uintptr_t second, uintptr_t third, uintptr_t fourth,
    uintptr_t fifth, uintptr_t sixth, uintptr_t seventh) {
    ++g_pointer_septenary_callback_calls;
    return xb9_septenary_result(first, second, third, fourth,
                                fifth, sixth, seventh);
}

extern uintptr_t __cdecl xb9_test_call_sysv_pointer_septenary_entry_win64(
    void *entry_point,
    uintptr_t first, uintptr_t second, uintptr_t third, uintptr_t fourth,
    uintptr_t fifth, uintptr_t sixth, uintptr_t seventh);

static volatile unsigned g_pointer_double_pointer_callback_calls = 0u;

static uintptr_t xb9_pointer_double_pointer_result(
    uintptr_t first, double second, uintptr_t third) {
    return (first ^ (uintptr_t)(second * 8.0)) + third * (uintptr_t)17u;
}

static uintptr_t __cdecl xb9_heterogeneous_pointer_double_pointer_callback(
    uintptr_t first, double second, uintptr_t third) {
    ++g_pointer_double_pointer_callback_calls;
    return xb9_pointer_double_pointer_result(first, second, third);
}

extern uintptr_t __cdecl xb9_test_call_sysv_pointer_double_pointer_entry_win64(
    void *entry_point, uintptr_t first, double second, uintptr_t third);

static volatile unsigned g_mixed_aggregate_callback_calls = 0u;

static uintptr_t xb9_mixed_aggregate_result(
    xb9_sysv_mixed_aggregate_argument value) {
    return ((uintptr_t)(value.floating * 16.0) ^
            value.integer ^ (uintptr_t)UINT64_C(0xA5A55A5AF00F0FF0));
}

static uintptr_t __cdecl xb9_heterogeneous_mixed_aggregate_callback(
    xb9_sysv_mixed_aggregate_argument value) {
    ++g_mixed_aggregate_callback_calls;
    return xb9_mixed_aggregate_result(value);
}

extern uintptr_t __cdecl xb9_test_call_sysv_mixed_aggregate_entry_win64(
    void *entry_point, double floating, uintptr_t integer);

static volatile unsigned g_mixed_aggregate_return_callback_calls = 0u;

static xb9_sysv_mixed_aggregate_argument
xb9_heterogeneous_mixed_aggregate_return_callback(void) {
    const xb9_sysv_mixed_aggregate_argument value = {
        23.5, (uintptr_t)UINT64_C(0xD1C2B3A495867768)
    };
    ++g_mixed_aggregate_return_callback_calls;
    return value;
}

extern uintptr_t __cdecl
xb9_test_call_sysv_mixed_aggregate_return_entry_win64(void *entry_point);

static volatile unsigned g_mixed_aggregate_roundtrip_callback_calls = 0u;
static xb9_sysv_mixed_aggregate_argument g_mixed_aggregate_roundtrip_last_input;

static xb9_sysv_mixed_aggregate_argument __cdecl
xb9_heterogeneous_mixed_aggregate_roundtrip_callback(
    xb9_sysv_mixed_aggregate_argument value) {
    xb9_sysv_mixed_aggregate_argument result;
    ++g_mixed_aggregate_roundtrip_callback_calls;
    g_mixed_aggregate_roundtrip_last_input = value;
    result.floating = value.floating + 1.5;
    result.integer = value.integer ^ (uintptr_t)UINT64_C(0xC3D2E1F08796A5B4);
    return result;
}

extern uintptr_t __cdecl
xb9_test_call_sysv_mixed_aggregate_roundtrip_entry_win64(
    void *entry_point, double floating, uintptr_t integer);

static xb_macho_runtime_discovery_result g_discovery;
static xb_macho_runtime_application_result g_application;
static xb_macho_runtime_application_result g_unchanged;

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

static void build_root_chained_fixups(uint8_t *payload) {
    static const char symbol[] = "_root_symbol";
    memset(payload, 0, ROOT_CHAINED_FIXUPS_SIZE);
    put32(payload, 0u, 0u);
    put32(payload, 4u, 28u);
    put32(payload, 8u, 68u);
    put32(payload, 12u, 72u);
    put32(payload, 16u, 1u);
    put32(payload, 20u, 1u);
    put32(payload, 24u, 0u);
    put32(payload, 28u, 3u);
    put32(payload, 32u, 0u);
    put32(payload, 36u, 16u);
    put32(payload, 40u, 0u);
    put32(payload, 44u, 24u);
    put16(payload, 48u, 4096u);
    put16(payload, 50u, 6u);
    put64(payload, 52u, UINT64_C(0x1000));
    put32(payload, 60u, 0u);
    put16(payload, 64u, 1u);
    put16(payload, 66u, UINT16_C(0x80));
    put32(payload, 68u, 1u);
    memcpy(payload + 72u, symbol, sizeof(symbol));
}

static size_t add_segment(
    uint8_t *bytes,
    size_t cursor,
    const char *name,
    uint64_t vm_address,
    uint64_t vm_size,
    uint64_t file_offset,
    uint64_t file_size,
    int32_t protection) {
    size_t i;
    put32(bytes, cursor, LC_SEGMENT_64);
    put32(bytes, cursor + 4u, 72u);
    for (i = 0u; i < strlen(name) && i < 16u; ++i)
        bytes[cursor + 8u + i] = (uint8_t)name[i];
    put64(bytes, cursor + 24u, vm_address);
    put64(bytes, cursor + 32u, vm_size);
    put64(bytes, cursor + 40u, file_offset);
    put64(bytes, cursor + 48u, file_size);
    put32(bytes, cursor + 56u, (uint32_t)protection);
    put32(bytes, cursor + 60u, (uint32_t)protection);
    put32(bytes, cursor + 64u, 0u);
    put32(bytes, cursor + 68u, 0u);
    return cursor + 72u;
}

static size_t add_dylib_command(
    uint8_t *bytes, size_t cursor, uint32_t command, const char *name) {
    size_t name_size = strlen(name) + 1u;
    size_t command_size = (24u + name_size + 3u) & ~(size_t)3u;
    put32(bytes, cursor, command);
    put32(bytes, cursor + 4u, (uint32_t)command_size);
    put32(bytes, cursor + 8u, 24u);
    put32(bytes, cursor + 12u, 1u);
    put32(bytes, cursor + 16u, UINT32_C(0x00010000));
    put32(bytes, cursor + 20u, UINT32_C(0x00010000));
    memcpy(bytes + cursor + 24u, name, name_size);
    return cursor + command_size;
}

static size_t add_rpath(uint8_t *bytes, size_t cursor, const char *path) {
    size_t path_size = strlen(path) + 1u;
    size_t command_size = (12u + path_size + 3u) & ~(size_t)3u;
    put32(bytes, cursor, LC_RPATH);
    put32(bytes, cursor + 4u, (uint32_t)command_size);
    put32(bytes, cursor + 8u, 12u);
    memcpy(bytes + cursor + 12u, path, path_size);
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

static size_t build_root(
    uint8_t *bytes, const char *dependency_name, uint64_t entry_offset) {
    const size_t bind_offset = 0x2080u;
    static const uint8_t bind_stream[] = {
        0x11u, 0x40u,
        '_','r','o','o','t','_','s','y','m','b','o','l',0u,
        0x51u, 0x71u, 0x20u, 0x90u, 0x00u
    };
    size_t cursor = MACH_HEADER_SIZE;
    const size_t command_count = 8u;

    memset(bytes, 0, ROOT_FILE_SIZE);
    cursor = add_segment(
        bytes, cursor, "__TEXT", ROOT_VM, UINT64_C(0x1000),
        0u, UINT64_C(0x1000), 5);
    cursor = add_segment(
        bytes, cursor, "__DATA", ROOT_VM + UINT64_C(0x1000),
        UINT64_C(0x1000), UINT64_C(0x1000), UINT64_C(0x1000), 3);
    cursor = add_segment(
        bytes, cursor, "__LINKEDIT", ROOT_VM + UINT64_C(0x2000),
        UINT64_C(0x1000), UINT64_C(0x2000), UINT64_C(0x1000), 1);

    put32(bytes, cursor, LC_MAIN);
    put32(bytes, cursor + 4u, 24u);
    put64(bytes, cursor + 8u, entry_offset);
    put64(bytes, cursor + 16u, 0u);
    cursor += 24u;
    cursor = add_dylib_command(
        bytes, cursor, LC_LOAD_DYLIB, dependency_name);
    cursor = add_rpath(bytes, cursor, PROVIDER_RPATH);

    put32(bytes, cursor, LC_DYLD_INFO_ONLY);
    put32(bytes, cursor + 4u, 48u);
    put32(bytes, cursor + 8u, 0u);
    put32(bytes, cursor + 12u, 0u);
    put32(bytes, cursor + 16u, (uint32_t)bind_offset);
    put32(bytes, cursor + 20u, (uint32_t)sizeof(bind_stream));
    put32(bytes, cursor + 24u, 0u);
    put32(bytes, cursor + 28u, 0u);
    put32(bytes, cursor + 32u, 0u);
    put32(bytes, cursor + 36u, 0u);
    put32(bytes, cursor + 40u, 0u);
    put32(bytes, cursor + 44u, 0u);
    cursor += 48u;

    put32(bytes, cursor, LC_DYLD_CHAINED_FIXUPS);
    put32(bytes, cursor + 4u, 16u);
    put32(bytes, cursor + 8u, ROOT_CHAINED_FIXUPS_OFFSET);
    put32(bytes, cursor + 12u, ROOT_CHAINED_FIXUPS_SIZE);
    cursor += 16u;

    build_root_chained_fixups(bytes + ROOT_CHAINED_FIXUPS_OFFSET);
    put64(bytes, 0x1080u,
          (UINT64_C(2) << 51u) | UINT64_C(0x20));
    put64(bytes, 0x1088u,
          (UINT64_C(1) << 63u) | (UINT64_C(3) << 24u));

    put32(bytes, 0u, UINT32_C(0xFEEDFACF));
    put32(bytes, 4u, CPU_X86_64);
    put32(bytes, 8u, 3u);
    put32(bytes, 12u, MH_EXECUTE);
    put32(bytes, 16u, (uint32_t)command_count);
    put32(bytes, 20u, (uint32_t)(cursor - MACH_HEADER_SIZE));
    memcpy(bytes + bind_offset, bind_stream, sizeof(bind_stream));

    /* Controlled entry: mov eax, 42; ret. */
    bytes[0x400u] = 0xB8u;
    bytes[0x401u] = 42u;
    bytes[0x402u] = 0u;
    bytes[0x403u] = 0u;
    bytes[0x404u] = 0u;
    bytes[0x405u] = 0xC3u;
    return ROOT_FILE_SIZE;
}

static size_t build_provider_variant(
    uint8_t *bytes, int include_symbol) {
    const char symbol_name[] = "_root_symbol";
    size_t cursor = MACH_HEADER_SIZE;
    size_t command_count = include_symbol ? 5u : 4u;

    memset(bytes, 0, DYLIB_FILE_SIZE);
    cursor = add_segment(
        bytes, cursor, "__TEXT", DYLIB_VM, UINT64_C(0x1000),
        0u, UINT64_C(0x1000), 5);
    cursor = add_segment(
        bytes, cursor, "__DATA", DYLIB_VM + UINT64_C(0x1000),
        UINT64_C(0x1000), UINT64_C(0x1000), UINT64_C(0x1000), 3);
    cursor = add_segment(
        bytes, cursor, "__LINKEDIT", DYLIB_VM + UINT64_C(0x2000),
        UINT64_C(0x1000), UINT64_C(0x2000), UINT64_C(0x1000), 1);
    cursor = add_dylib_command(
        bytes, cursor, LC_ID_DYLIB, PROVIDER_NAME);
    if (include_symbol) cursor = add_symtab_command(bytes, cursor);

    put32(bytes, 0u, UINT32_C(0xFEEDFACF));
    put32(bytes, 4u, CPU_X86_64);
    put32(bytes, 8u, 3u);
    put32(bytes, 12u, MH_DYLIB);
    put32(bytes, 16u, (uint32_t)command_count);
    put32(bytes, 20u, (uint32_t)(cursor - MACH_HEADER_SIZE));

    if (include_symbol) {
        /* One external N_SECT symbol at __TEXT+0x400. */
        put32(bytes, 0x2800u, 1u);
        bytes[0x2804u] = UINT8_C(0x0F);
        bytes[0x2805u] = 1u;
        put64(bytes, 0x2808u, DYLIB_VM + UINT64_C(0x400));
        bytes[0x2810u] = 0u;
        memcpy(bytes + 0x2811u, symbol_name, sizeof(symbol_name));
    }
    bytes[0x400u] = 0xCCu;
    return DYLIB_FILE_SIZE;
}

static size_t build_provider(uint8_t *bytes) {
    return build_provider_variant(bytes, 1);
}

static size_t build_provider_without_export(uint8_t *bytes) {
    return build_provider_variant(bytes, 0);
}

/* Provider exports _root_symbol to the root executable and also imports the
 * same name from Core. The app-owned bridge registry must override both uses. */
static size_t build_provider_with_core_import(uint8_t *bytes) {
    static const uint8_t bind_stream[] = {
        0x11u, 0x40u,
        '_','r','o','o','t','_','s','y','m','b','o','l',0u,
        0x51u, 0x71u, 0x20u, 0x90u, 0x00u
    };
    const char symbol_name[] = "_root_symbol";
    size_t cursor = MACH_HEADER_SIZE;
    const uint32_t command_count = 7u;

    memset(bytes, 0, DYLIB_FILE_SIZE);
    cursor = add_segment(
        bytes, cursor, "__TEXT", DYLIB_VM, UINT64_C(0x1000),
        0u, UINT64_C(0x1000), 5);
    cursor = add_segment(
        bytes, cursor, "__DATA", DYLIB_VM + UINT64_C(0x1000),
        UINT64_C(0x1000), UINT64_C(0x1000), UINT64_C(0x1000), 3);
    cursor = add_segment(
        bytes, cursor, "__LINKEDIT", DYLIB_VM + UINT64_C(0x2000),
        UINT64_C(0x1000), UINT64_C(0x2000), UINT64_C(0x1000), 1);
    cursor = add_dylib_command(bytes, cursor, LC_ID_DYLIB, PROVIDER_NAME);
    cursor = add_dylib_command(bytes, cursor, LC_LOAD_DYLIB, CORE_NAME);
    cursor = add_symtab_command(bytes, cursor);

    put32(bytes, cursor, LC_DYLD_INFO_ONLY);
    put32(bytes, cursor + 4u, 48u);
    put32(bytes, cursor + 8u, 0u);
    put32(bytes, cursor + 12u, 0u);
    put32(bytes, cursor + 16u, UINT32_C(0x2400));
    put32(bytes, cursor + 20u, (uint32_t)sizeof(bind_stream));
    put32(bytes, cursor + 24u, 0u);
    put32(bytes, cursor + 28u, 0u);
    put32(bytes, cursor + 32u, 0u);
    put32(bytes, cursor + 36u, 0u);
    put32(bytes, cursor + 40u, 0u);
    put32(bytes, cursor + 44u, 0u);
    cursor += 48u;

    put32(bytes, 0u, UINT32_C(0xFEEDFACF));
    put32(bytes, 4u, CPU_X86_64);
    put32(bytes, 8u, 3u);
    put32(bytes, 12u, MH_DYLIB);
    put32(bytes, 16u, command_count);
    put32(bytes, 20u, (uint32_t)(cursor - MACH_HEADER_SIZE));

    /* Export _root_symbol from Provider for the root executable. */
    put32(bytes, 0x2800u, 1u);
    bytes[0x2804u] = UINT8_C(0x0F);
    bytes[0x2805u] = 1u;
    put64(bytes, 0x2808u, DYLIB_VM + UINT64_C(0x400));
    bytes[0x2810u] = 0u;
    memcpy(bytes + 0x2811u, symbol_name, sizeof(symbol_name));

    /* Provider's classic import is at __DATA + 0x20 (file offset 0x1020). */
    memcpy(bytes + 0x2400u, bind_stream, sizeof(bind_stream));
    bytes[0x400u] = 0xCCu;
    return DYLIB_FILE_SIZE;
}

static size_t build_core_dylib(uint8_t *bytes) {
    const char symbol_name[] = "_root_symbol";
    size_t cursor = MACH_HEADER_SIZE;
    const uint32_t command_count = 5u;

    memset(bytes, 0, DYLIB_FILE_SIZE);
    cursor = add_segment(
        bytes, cursor, "__TEXT", CORE_VM, UINT64_C(0x1000),
        0u, UINT64_C(0x1000), 5);
    cursor = add_segment(
        bytes, cursor, "__DATA", CORE_VM + UINT64_C(0x1000),
        UINT64_C(0x1000), UINT64_C(0x1000), UINT64_C(0x1000), 3);
    cursor = add_segment(
        bytes, cursor, "__LINKEDIT", CORE_VM + UINT64_C(0x2000),
        UINT64_C(0x1000), UINT64_C(0x2000), UINT64_C(0x1000), 1);
    cursor = add_dylib_command(bytes, cursor, LC_ID_DYLIB, CORE_NAME);
    cursor = add_symtab_command(bytes, cursor);

    put32(bytes, 0u, UINT32_C(0xFEEDFACF));
    put32(bytes, 4u, CPU_X86_64);
    put32(bytes, 8u, 3u);
    put32(bytes, 12u, MH_DYLIB);
    put32(bytes, 16u, command_count);
    put32(bytes, 20u, (uint32_t)(cursor - MACH_HEADER_SIZE));

    put32(bytes, 0x2800u, 1u);
    bytes[0x2804u] = UINT8_C(0x0F);
    bytes[0x2805u] = 1u;
    put64(bytes, 0x2808u, CORE_VM + UINT64_C(0x400));
    bytes[0x2810u] = 0u;
    memcpy(bytes + 0x2811u, symbol_name, sizeof(symbol_name));
    bytes[0x400u] = 0xCCu;
    return DYLIB_FILE_SIZE;
}

static int append_host_path(
    char *output, size_t capacity, const char *root, const char *suffix) {
    return strcpy_s(output, capacity, root) == 0 &&
           strcat_s(output, capacity, "\\") == 0 &&
           strcat_s(output, capacity, suffix) == 0;
}

static int write_bytes(const char *path, const uint8_t *bytes, size_t size) {
    FILE *file = NULL;
    if (fopen_s(&file, path, "wb") != 0 || file == NULL) return 0;
    if (fwrite(bytes, 1u, size, file) != size) {
        (void)fclose(file);
        return 0;
    }
    return fclose(file) == 0;
}

static int write_root(
    const char *path, const char *dependency_name, uint64_t entry_offset) {
    uint8_t bytes[ROOT_FILE_SIZE];
    return write_bytes(
        path, bytes, build_root(bytes, dependency_name, entry_offset));
}

static int write_provider(const char *path) {
    uint8_t bytes[DYLIB_FILE_SIZE];
    return write_bytes(path, bytes, build_provider(bytes));
}

static int write_provider_with_core_import(const char *path) {
    uint8_t bytes[DYLIB_FILE_SIZE];
    return write_bytes(path, bytes, build_provider_with_core_import(bytes));
}

static int write_core_dylib(const char *path) {
    uint8_t bytes[DYLIB_FILE_SIZE];
    return write_bytes(path, bytes, build_core_dylib(bytes));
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

static int build_nested_discovery(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    xb_macho_runtime_discovery_options options;
    xb_macho_path_mapping mapping;
    xb_macho_runtime_discovery_diagnostic diagnostic;

    if (!write_root(root_path, PROVIDER_NAME, UINT64_C(0x400)) ||
        !write_provider_with_core_import(provider_path) ||
        !write_core_dylib(core_path))
        return 0;
    initialize_options(&options, &mapping, root_path, host_root);
    if (xb_macho_discover_runtime_dependencies(
            &options, &g_discovery, &diagnostic) !=
        XB_MACHO_RUNTIME_DISCOVERY_OK)
        return 0;
    return g_discovery.image_count == 3u &&
           g_discovery.edge_count == 2u &&
           g_discovery.order_count == 3u &&
           g_discovery.images[0].is_root != 0u &&
           g_discovery.images[0].dependency_count == 1u &&
           g_discovery.images[0].dependencies[0].state ==
               XB_MACHO_RUNTIME_DEPENDENCY_RESOLVED &&
           g_discovery.images[0].dependencies[0].resolved_image_index == 1u &&
           g_discovery.images[1].dependency_count == 1u &&
           g_discovery.images[1].dependencies[0].state ==
               XB_MACHO_RUNTIME_DEPENDENCY_RESOLVED &&
           g_discovery.images[1].dependencies[0].resolved_image_index == 2u;
}

static int build_discovery(
    const char *root_path, const char *provider_path, const char *host_root) {
    xb_macho_runtime_discovery_options options;
    xb_macho_path_mapping mapping;
    xb_macho_runtime_discovery_diagnostic diagnostic;

    if (!write_root(root_path, PROVIDER_NAME, UINT64_C(0x400)) ||
        !write_provider(provider_path))
        return 0;
    initialize_options(&options, &mapping, root_path, host_root);
    if (xb_macho_discover_runtime_dependencies(
            &options, &g_discovery, &diagnostic) !=
        XB_MACHO_RUNTIME_DISCOVERY_OK)
        return 0;
    return g_discovery.image_count == 2u &&
           g_discovery.edge_count == 1u &&
           g_discovery.order_count == 2u &&
           g_discovery.images[0].is_root != 0u &&
           g_discovery.images[0].dependency_count == 1u &&
           g_discovery.images[0].dependencies[0].state ==
               XB_MACHO_RUNTIME_DEPENDENCY_RESOLVED &&
           g_discovery.images[0].dependencies[0].resolved_image_index == 1u;
}

static int test_root_metadata_revalidation(
    const char *root_path, const char *provider_path) {
    xb_macho_runtime_application_result untouched;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;

    memset(&untouched, 0, sizeof(untouched));
    g_unchanged = untouched;
    if (!write_root(root_path, "@rpath/libDifferentProvider.dylib",
                    UINT64_C(0x1000)))
        return 0;
    status = xb_macho_map_discovered_application(
        &g_discovery, &untouched, &diagnostic);
    return status == XB_MACHO_RUNTIME_APPLICATION_ROOT_METADATA_MISMATCH &&
           diagnostic.status == status &&
           memcmp(&untouched, &g_unchanged, sizeof(untouched)) == 0 &&
           write_provider(provider_path);
}

static int test_root_entry_range_rejected(
    const char *root_path, const char *provider_path) {
    xb_macho_runtime_application_result untouched;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;

    memset(&untouched, 0, sizeof(untouched));
    g_unchanged = untouched;
    if (!write_root(root_path, PROVIDER_NAME, UINT64_C(0x3000)))
        return 0;
    status = xb_macho_map_discovered_application(
        &g_discovery, &untouched, &diagnostic);
    return status == XB_MACHO_RUNTIME_APPLICATION_ROOT_MAPPER_REJECTED &&
           diagnostic.root_loader_status == XB_MACHO_UNSUPPORTED_IMAGE &&
           memcmp(&untouched, &g_unchanged, sizeof(untouched)) == 0 &&
           write_provider(provider_path);
}

static int test_root_bind_missing_export(
    const char *root_path, const char *provider_path) {
    xb_macho_runtime_application_result untouched;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;

    memset(&untouched, 0, sizeof(untouched));
    g_unchanged = untouched;
    if (!write_root(root_path, PROVIDER_NAME, UINT64_C(0x400)))
        return 0;
    {
        uint8_t provider_bytes[DYLIB_FILE_SIZE];
        if (!write_bytes(provider_path, provider_bytes,
                         build_provider_without_export(provider_bytes)))
            return 0;
    }

    status = xb_macho_map_discovered_application(
        &g_discovery, &untouched, &diagnostic);
    return status == XB_MACHO_RUNTIME_APPLICATION_ROOT_BIND_FAILED &&
           diagnostic.status == status &&
           diagnostic.root_bind_status == XB_MACHO_ROOT_BIND_SYMBOL_UNRESOLVED &&
           memcmp(&untouched, &g_unchanged, sizeof(untouched)) == 0 &&
           write_provider(provider_path);
}

static int test_root_chained_bind_missing_export(
    const char *root_path, const char *provider_path) {
    static const char missing_symbol[] = "_missing_sym";
    uint8_t root_bytes[ROOT_FILE_SIZE];
    xb_macho_runtime_application_result untouched;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;

    memset(&untouched, 0, sizeof(untouched));
    g_unchanged = untouched;
    (void)build_root(root_bytes, PROVIDER_NAME, UINT64_C(0x400));
    memcpy(root_bytes + ROOT_CHAINED_FIXUPS_OFFSET + 72u,
           missing_symbol, sizeof(missing_symbol));
    if (!write_bytes(root_path, root_bytes, sizeof(root_bytes)) ||
        !write_provider(provider_path))
        return 0;

    status = xb_macho_map_discovered_application(
        &g_discovery, &untouched, &diagnostic);
    return status == XB_MACHO_RUNTIME_APPLICATION_ROOT_BIND_FAILED &&
           diagnostic.status == status &&
           diagnostic.root_bind_status ==
               XB_MACHO_ROOT_BIND_SYMBOL_UNRESOLVED &&
           memcmp(&untouched, &g_unchanged, sizeof(untouched)) == 0 &&
           write_provider(provider_path);
}

#define XB9_TEST_IMPORT_BRIDGE_ADDRESS UINT64_C(0x12345000)

static int test_application_import_bridge_override(
    const char *root_path, const char *provider_path) {
    static const xb_macho_import_bridge_entry entries[] = {
        {
            "_root_symbol",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DOUBLE_DOUBLE,
            XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64,
            XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64,
            XB9_TEST_IMPORT_BRIDGE_ADDRESS
        }
    };
    const xb_macho_import_bridge_registry registry = { entries, 1u };
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    void *classic_slot, *chained_slot;
    uint64_t classic_value = 0u, chained_value = 0u;

    memset(&application, 0, sizeof(application));
    if (!write_root(root_path, PROVIDER_NAME, UINT64_C(0x400)) ||
        !write_provider(provider_path))
        return 0;

    status = xb_macho_map_discovered_application_with_import_bridges(
        &g_discovery, &registry, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK)
        return 0;

    classic_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1020));
    chained_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1088));
    if (classic_slot == NULL || chained_slot == NULL) return 0;
    memcpy(&classic_value, classic_slot, sizeof(classic_value));
    memcpy(&chained_value, chained_slot, sizeof(chained_value));

    /* Classic bind selects the bridge address. The chained import selects
     * the same bridge first, then applies its independent pointer addend. */
    if (classic_value != XB9_TEST_IMPORT_BRIDGE_ADDRESS ||
        chained_value != XB9_TEST_IMPORT_BRIDGE_ADDRESS + UINT64_C(3))
        return 0;

    return xb_macho_release_discovered_application(&application);
}

static int test_application_owned_dynamic_ext80_thunks(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    static const xb_macho_runtime_ext80_callback_binding bindings[] = {
        { "_root_symbol", xb9_root_symbol_binary64_callback }
    };
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    void *classic_slot, *chained_slot, *provider_import_slot;
    uint64_t classic_value = 0u, chained_value = 0u;
    uint64_t provider_import_value = 0u;
    void *saved_thunk = NULL;
    size_t i;
    int provider_found = 0;
    MEMORY_BASIC_INFORMATION memory_info;

    memset(&application, 0, sizeof(application));
    if (!build_nested_discovery(
            root_path, provider_path, core_path, host_root))
        return 0;

    status = xb_macho_map_discovered_application_with_ext80_callbacks(
        &g_discovery, bindings, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        application.ext80_import_thunk_count != 1u ||
        application.ext80_import_thunks[0].entry_point == NULL ||
        application.root_image.allocation == NULL ||
        application.dylibs.image_count != 2u)
        return 0;

    saved_thunk = application.ext80_import_thunks[0].entry_point;
    if (VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_COMMIT ||
        memory_info.Protect != PAGE_EXECUTE_READ)
        return 0;

    classic_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1020));
    chained_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1088));
    if (classic_slot == NULL || chained_slot == NULL) return 0;
    memcpy(&classic_value, classic_slot, sizeof(classic_value));
    memcpy(&chained_value, chained_slot, sizeof(chained_value));

    /* Root classic + chained imports and Provider's own classic import all
     * resolve to the same application-owned thunk. */
    if (classic_value != (uint64_t)(uintptr_t)saved_thunk ||
        chained_value != (uint64_t)(uintptr_t)saved_thunk + UINT64_C(3))
        return 0;

    provider_import_slot = NULL;
    for (i = 0u; i < application.dylibs.image_count; ++i) {
        if (application.dylibs.discovery_image_indices[i] == 1u) {
            provider_found = 1;
            provider_import_slot = xb_macho_dylib_vm_address_to_host(
                &application.dylibs.images[i].runtime_image.mapped_image,
                DYLIB_VM + UINT64_C(0x1020));
            break;
        }
    }
    if (!provider_found || provider_import_slot == NULL) return 0;
    memcpy(&provider_import_value, provider_import_slot,
           sizeof(provider_import_value));
    if (provider_import_value != (uint64_t)(uintptr_t)saved_thunk)
        return 0;

    if (!xb_macho_release_discovered_application(&application) ||
        application.ext80_import_thunk_count != 0u ||
        application.root_image.allocation != NULL ||
        application.dylibs.image_count != 0u)
        return 0;

    /* The shared thunk page is freed only after root, Provider and Core have
     * all been unmapped and their import slots can no longer be dereferenced. */
    if (VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_FREE)
        return 0;

    return 1;
}

static int test_application_owned_pointer_unary_thunks(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    static const xb_macho_runtime_pointer_unary_callback_binding bindings[] = {
        { "_root_symbol", xb9_root_symbol_pointer_callback }
    };
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    void *classic_slot, *chained_slot, *provider_import_slot;
    uint64_t classic_value = 0u, chained_value = 0u;
    uint64_t provider_import_value = 0u;
    void *saved_thunk = NULL;
    size_t i;
    int provider_found = 0;
    const uintptr_t input = UINT64_C(0x1122334455667788);
    const uintptr_t expected =
        (input ^ UINT64_C(0xA5A55A5AF00F0FF0)) +
        UINT64_C(0x0000000000010203);
    MEMORY_BASIC_INFORMATION memory_info;

    memset(&application, 0, sizeof(application));
    if (!build_nested_discovery(
            root_path, provider_path, core_path, host_root))
        return 0;

    status = xb_macho_map_discovered_application_with_pointer_unary_callbacks(
        &g_discovery, bindings, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        application.ext80_import_thunk_count != 0u ||
        application.pointer_unary_import_thunk_count != 1u ||
        application.pointer_unary_import_thunks[0].entry_point == NULL ||
        application.root_image.allocation == NULL ||
        application.dylibs.image_count != 2u)
        return 0;

    saved_thunk =
        application.pointer_unary_import_thunks[0].entry_point;
    if (VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_COMMIT ||
        memory_info.Protect != PAGE_EXECUTE_READ)
        return 0;

    classic_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1020));
    chained_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1088));
    if (classic_slot == NULL || chained_slot == NULL) return 0;
    memcpy(&classic_value, classic_slot, sizeof(classic_value));
    memcpy(&chained_value, chained_slot, sizeof(chained_value));
    if (classic_value != (uint64_t)(uintptr_t)saved_thunk ||
        chained_value != (uint64_t)(uintptr_t)saved_thunk + UINT64_C(3))
        return 0;

    provider_import_slot = NULL;
    for (i = 0u; i < application.dylibs.image_count; ++i) {
        if (application.dylibs.discovery_image_indices[i] == 1u) {
            provider_found = 1;
            provider_import_slot = xb_macho_dylib_vm_address_to_host(
                &application.dylibs.images[i].runtime_image.mapped_image,
                DYLIB_VM + UINT64_C(0x1020));
            break;
        }
    }
    if (!provider_found || provider_import_slot == NULL) return 0;
    memcpy(&provider_import_value, provider_import_slot,
           sizeof(provider_import_value));
    if (provider_import_value != (uint64_t)(uintptr_t)saved_thunk)
        return 0;

    /* Call the app-owned guest entry from a SysV register context and make
     * sure the callback is still live while dependency images are mapped. */
    g_pointer_unary_callback_calls = 0u;
    if (xb9_test_call_sysv_pointer_unary_entry_win64(
            saved_thunk, input) != expected ||
        g_pointer_unary_callback_calls != 1u)
        return 0;

    if (!xb_macho_release_discovered_application(&application) ||
        application.pointer_unary_import_thunk_count != 0u ||
        application.ext80_import_thunk_count != 0u ||
        application.root_image.allocation != NULL ||
        application.dylibs.image_count != 0u)
        return 0;

    if (VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_FREE)
        return 0;
    return 1;
}

static int test_application_owned_heterogeneous_thunks(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    static const xb_macho_runtime_callback_binding invalid_binary_binding = {
        "_invalid_pointer_binary_symbol",
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_BINARY,
        { .pointer_binary = NULL }
    };
    static const xb_macho_runtime_callback_binding invalid_septenary_binding = {
        "_invalid_pointer_septenary_symbol",
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_SEPTENARY,
        { .pointer_septenary = NULL }
    };
    static const xb_macho_runtime_callback_binding bindings[] = {
        {
            "_root_symbol",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_SEPTENARY,
            { .pointer_septenary = xb9_heterogeneous_pointer_septenary_callback }
        },
        {
            "_unused_pointer_unary_symbol",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_UNARY,
            { .pointer_unary = xb9_root_symbol_pointer_callback }
        },
        {
            "_unused_ext80_symbol",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_EXT80_UNARY_TO_BINARY64_UNARY,
            { .ext80_unary = xb9_heterogeneous_ext80_callback }
        },
        {
            "_unused_pointer_binary_symbol",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_BINARY,
            { .pointer_binary = xb9_heterogeneous_pointer_binary_callback }
        },
        {
            "_unused_pointer_quad_symbol",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_QUAD,
            { .pointer_quad = xb9_heterogeneous_pointer_quad_callback }
        }
    };
    static const xb_macho_import_bridge_signature expected_signatures[] = {
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_SEPTENARY,
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_UNARY,
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_EXT80_UNARY_TO_BINARY64_UNARY,
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_BINARY,
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_QUAD
    };
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    void *classic_slot, *chained_slot, *provider_import_slot;
    uint64_t classic_value = 0u, chained_value = 0u;
    uint64_t provider_import_value = 0u;
    void *saved_entries[5] = { NULL, NULL, NULL, NULL, NULL };
    size_t i, septenary_index = 0u;
    int provider_found = 0;
    const uintptr_t first = UINT64_C(0x0123456789ABCDEF);
    const uintptr_t second = UINT64_C(0xFEDCBA9876543210);
    const uintptr_t third = UINT64_C(0x0F1E2D3C4B5A6978);
    const uintptr_t fourth = UINT64_C(0x78695A4B3C2D1E0F);
    const uintptr_t fifth = UINT64_C(0x13579BDF2468ACE0);
    const uintptr_t sixth = UINT64_C(0x02468ACE13579BDF);
    const uintptr_t seventh = UINT64_C(0xA5A55A5AF0F00F0F);
    const uintptr_t expected = xb9_septenary_result(
        first, second, third, fourth, fifth, sixth, seventh);
    MEMORY_BASIC_INFORMATION memory_info;

    memset(&application, 0, sizeof(application));
    if (!build_nested_discovery(
            root_path, provider_path, core_path, host_root))
        return 0;

    status = xb_macho_map_discovered_application_with_callbacks(
        &g_discovery, &invalid_binary_binding, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_INVALID_ARGUMENT ||
        application.owned_import_thunk_count != 0u ||
        application.ext80_import_thunk_count != 0u ||
        application.pointer_unary_import_thunk_count != 0u)
        return 0;

    status = xb_macho_map_discovered_application_with_callbacks(
        &g_discovery, &invalid_septenary_binding, 1u,
        &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_INVALID_ARGUMENT ||
        application.owned_import_thunk_count != 0u)
        return 0;

    status = xb_macho_map_discovered_application_with_callbacks(
        &g_discovery, bindings,
        sizeof(bindings) / sizeof(bindings[0]),
        &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        application.ext80_import_thunk_count != 0u ||
        application.pointer_unary_import_thunk_count != 0u ||
        application.owned_import_thunk_count != 5u ||
        application.root_image.allocation == NULL ||
        application.dylibs.image_count != 2u)
        return 0;

    for (i = 0u; i < 5u; ++i) {
        xb_macho_runtime_owned_import_thunk *owned =
            &application.owned_import_thunks[i];
        if (owned->signature != expected_signatures[i] ||
            owned->thunk.entry_point == NULL)
            return 0;
        saved_entries[i] = owned->thunk.entry_point;
        if (VirtualQuery(saved_entries[i], &memory_info,
                         sizeof(memory_info)) == 0u ||
            memory_info.State != MEM_COMMIT ||
            memory_info.Protect != PAGE_EXECUTE_READ)
            return 0;
        if (owned->signature ==
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_SEPTENARY)
            septenary_index = i;
    }

    /* Root classic, root chained and Provider classic imports select the
     * same app-owned seven-argument thunk. The chained +3 addend is preserved. */
    classic_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1020));
    chained_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1088));
    if (classic_slot == NULL || chained_slot == NULL) return 0;
    memcpy(&classic_value, classic_slot, sizeof(classic_value));
    memcpy(&chained_value, chained_slot, sizeof(chained_value));
    if (classic_value != (uint64_t)(uintptr_t)saved_entries[septenary_index] ||
        chained_value !=
            (uint64_t)(uintptr_t)saved_entries[septenary_index] +
                UINT64_C(3))
        return 0;

    provider_import_slot = NULL;
    for (i = 0u; i < application.dylibs.image_count; ++i) {
        if (application.dylibs.discovery_image_indices[i] == 1u) {
            provider_found = 1;
            provider_import_slot = xb_macho_dylib_vm_address_to_host(
                &application.dylibs.images[i].runtime_image.mapped_image,
                DYLIB_VM + UINT64_C(0x1020));
            break;
        }
    }
    if (!provider_found || provider_import_slot == NULL) return 0;
    memcpy(&provider_import_value, provider_import_slot,
           sizeof(provider_import_value));
    if (provider_import_value !=
        (uint64_t)(uintptr_t)saved_entries[septenary_index])
        return 0;

    /* Call the exact owned entry through a Win64 wrapper that issues a SysV
     * call using six argument registers and the seventh stack argument. */
    g_pointer_septenary_callback_calls = 0u;
    if (xb9_test_call_sysv_pointer_septenary_entry_win64(
            saved_entries[septenary_index],
            first, second, third, fourth, fifth, sixth, seventh) != expected ||
        g_pointer_septenary_callback_calls != 1u)
        return 0;

    if (!xb_macho_release_discovered_application(&application) ||
        application.owned_import_thunk_count != 0u ||
        application.pointer_unary_import_thunk_count != 0u ||
        application.ext80_import_thunk_count != 0u ||
        application.root_image.allocation != NULL ||
        application.dylibs.image_count != 0u)
        return 0;

    for (i = 0u; i < 5u; ++i) {
        if (VirtualQuery(saved_entries[i], &memory_info,
                         sizeof(memory_info)) == 0u ||
            memory_info.State != MEM_FREE)
            return 0;
    }
    return 1;
}

static int test_duplicate_import_bridge_registry_rejected(void) {
    static const xb_macho_import_bridge_entry entries[] = {
        {
            "_root_symbol",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DOUBLE_DOUBLE,
            XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64,
            XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64,
            UINT64_C(0x12345000)
        },
        {
            "_root_symbol",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DOUBLE_DOUBLE,
            XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64,
            XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64,
            UINT64_C(0x12346000)
        }
    };
    const xb_macho_import_bridge_registry registry = { entries, 2u };
    xb_macho_runtime_application_result untouched, before;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;

    memset(&untouched, 0, sizeof(untouched));
    before = untouched;
    status = xb_macho_map_discovered_application_with_import_bridges(
        &g_discovery, &registry, &untouched, &diagnostic);
    return status == XB_MACHO_RUNTIME_APPLICATION_INVALID_ARGUMENT &&
           diagnostic.status == status &&
           memcmp(&untouched, &before, sizeof(untouched)) == 0;
}

static int test_application_mapping_and_entry(
    const char *root_path, const char *provider_path) {
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    uint8_t *entry_bytes;
    uint64_t entry_offset;
    void *root_bind_slot;
    void *root_chained_rebase_slot;
    void *root_chained_bind_slot;
    void *root_chained_rebase_target;
    void *provider_symbol;
    uint64_t bound_value = 0u;
    uint64_t chained_rebase_value = 0u;
    uint64_t chained_bind_value = 0u;
    union {
        uintptr_t address;
        int (__cdecl *function)(void);
    } entry;

    if (!write_root(root_path, PROVIDER_NAME, UINT64_C(0x400)) ||
        !write_provider(provider_path))
        return 0;

    memset(&g_application, 0, sizeof(g_application));
    status = xb_macho_map_discovered_application(
        &g_discovery, &g_application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        g_application.root_image.allocation == NULL ||
        g_application.root_image.entry_address == 0u ||
        g_application.dylibs.image_count != 1u ||
        g_application.dylibs.transaction.status != XB_MACHO_RUNTIME_OK ||
        g_application.dylibs.transaction.mapped_count != 1u ||
        g_application.dylibs.transaction.bound_count != 1u ||
        g_application.dylibs.images[0].runtime_image.mapped_image.allocation ==
            NULL ||
        g_application.dylibs.images[0].runtime_image.file_bytes == NULL ||
        g_application.root_image.bind_count != 1u ||
        g_application.root_image.chained_pointer_count != 2u ||
        g_application.root_image.chained_bind_count != 1u ||
        g_application.root_image.chained_rebase_count != 1u ||
        g_application.root_image.chained_binds_applied == 0 ||
        g_application.dylibs.transaction.images[0].image_handle !=
            &g_application.dylibs.images[0].runtime_image.mapped_image)
        return 0;

    entry_bytes = (uint8_t *)g_application.root_image.entry_address;
    if (entry_bytes[0] != 0xB8u || entry_bytes[1] != 42u ||
        entry_bytes[5] != 0xC3u)
        return 0;

    entry_offset = (uint64_t)(
        (uintptr_t)g_application.root_image.entry_address -
        (uintptr_t)g_application.root_image.allocation);
    if (entry_offset != UINT64_C(0x400)) return 0;

    root_bind_slot = xb_macho_vm_address_to_host(
        &g_application.root_image, ROOT_VM + UINT64_C(0x1020));
    provider_symbol = xb_macho_dylib_vm_address_to_host(
        &g_application.dylibs.images[0].runtime_image.mapped_image,
        DYLIB_VM + UINT64_C(0x400));
    if (root_bind_slot == NULL || provider_symbol == NULL) return 0;
    memcpy(&bound_value, root_bind_slot, sizeof(bound_value));
    if (bound_value != (uint64_t)(uintptr_t)provider_symbol) return 0;

    root_chained_rebase_slot = xb_macho_vm_address_to_host(
        &g_application.root_image, ROOT_VM + UINT64_C(0x1080));
    root_chained_bind_slot = xb_macho_vm_address_to_host(
        &g_application.root_image, ROOT_VM + UINT64_C(0x1088));
    root_chained_rebase_target = xb_macho_vm_address_to_host(
        &g_application.root_image, ROOT_VM + UINT64_C(0x20));
    if (root_chained_rebase_slot == NULL ||
        root_chained_bind_slot == NULL ||
        root_chained_rebase_target == NULL)
        return 0;
    memcpy(&chained_rebase_value, root_chained_rebase_slot,
           sizeof(chained_rebase_value));
    memcpy(&chained_bind_value, root_chained_bind_slot,
           sizeof(chained_bind_value));
    if (chained_rebase_value !=
            (uint64_t)(uintptr_t)root_chained_rebase_target ||
        chained_bind_value !=
            (uint64_t)(uintptr_t)provider_symbol + UINT64_C(3))
        return 0;

    /* Execute only the controlled zero-argument fixture entry after deps BOUND. */
    entry.address = g_application.root_image.entry_address;
    if (entry.function() != 42) return 0;

    return xb_macho_release_discovered_application(&g_application) &&
           g_application.root_image.allocation == NULL &&
           g_application.dylibs.image_count == 0u &&
           g_application.root_file_bytes == NULL &&
           g_application.root_file_size == 0u;
}

static int test_application_owned_pointer_double_pointer_thunks(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    static const xb_macho_runtime_callback_binding invalid_binding = {
        "_invalid_integer_double_integer_symbol",
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_DOUBLE_POINTER,
        { .pointer_double_pointer = NULL }
    };
    static const xb_macho_runtime_callback_binding bindings[] = {
        {
            "_root_symbol",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_DOUBLE_POINTER,
            { .pointer_double_pointer =
                  xb9_heterogeneous_pointer_double_pointer_callback }
        },
        {
            "_unused_pointer_septenary_symbol",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_SEPTENARY,
            { .pointer_septenary =
                  xb9_heterogeneous_pointer_septenary_callback }
        }
    };
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    void *classic_slot, *chained_slot;
    void *provider_import_slot = NULL;
    uint64_t classic_value = 0u, chained_value = 0u;
    uint64_t provider_import_value = 0u;
    void *saved_mixed = NULL, *saved_septenary = NULL;
    size_t i;
    int provider_found = 0;
    const uintptr_t first = UINT64_C(0x123456789ABCDEF0);
    const double second = 13.25;
    const uintptr_t third = UINT64_C(0x0FEDCBA987654321);
    const uintptr_t expected =
        xb9_pointer_double_pointer_result(first, second, third);
    MEMORY_BASIC_INFORMATION memory_info;

    memset(&application, 0, sizeof(application));
    if (!build_nested_discovery(
            root_path, provider_path, core_path, host_root))
        return 0;

    status = xb_macho_map_discovered_application_with_callbacks(
        &g_discovery, &invalid_binding, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_INVALID_ARGUMENT ||
        application.owned_import_thunk_count != 0u)
        return 0;

    status = xb_macho_map_discovered_application_with_callbacks(
        &g_discovery, bindings, sizeof(bindings) / sizeof(bindings[0]),
        &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        application.owned_import_thunk_count != 2u ||
        application.root_image.allocation == NULL ||
        application.dylibs.image_count != 2u)
        return 0;

    for (i = 0u; i < application.owned_import_thunk_count; ++i) {
        xb_macho_runtime_owned_import_thunk *owned =
            &application.owned_import_thunks[i];
        if (owned->thunk.entry_point == NULL ||
            VirtualQuery(owned->thunk.entry_point, &memory_info,
                         sizeof(memory_info)) == 0u ||
            memory_info.State != MEM_COMMIT ||
            memory_info.Protect != PAGE_EXECUTE_READ)
            return 0;
        if (owned->signature ==
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_DOUBLE_POINTER)
            saved_mixed = owned->thunk.entry_point;
        else if (owned->signature ==
                 XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_SEPTENARY)
            saved_septenary = owned->thunk.entry_point;
        else
            return 0;
    }
    if (saved_mixed == NULL || saved_septenary == NULL) return 0;

    /* All root and Provider import sites now select the new mixed-class thunk. */
    classic_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1020));
    chained_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1088));
    if (classic_slot == NULL || chained_slot == NULL) return 0;
    memcpy(&classic_value, classic_slot, sizeof(classic_value));
    memcpy(&chained_value, chained_slot, sizeof(chained_value));
    if (classic_value != (uint64_t)(uintptr_t)saved_mixed ||
        chained_value != (uint64_t)(uintptr_t)saved_mixed + UINT64_C(3))
        return 0;

    for (i = 0u; i < application.dylibs.image_count; ++i) {
        if (application.dylibs.discovery_image_indices[i] == 1u) {
            provider_found = 1;
            provider_import_slot = xb_macho_dylib_vm_address_to_host(
                &application.dylibs.images[i].runtime_image.mapped_image,
                DYLIB_VM + UINT64_C(0x1020));
            break;
        }
    }
    if (!provider_found || provider_import_slot == NULL) return 0;
    memcpy(&provider_import_value, provider_import_slot,
           sizeof(provider_import_value));
    if (provider_import_value != (uint64_t)(uintptr_t)saved_mixed)
        return 0;

    g_pointer_double_pointer_callback_calls = 0u;
    if (xb9_test_call_sysv_pointer_double_pointer_entry_win64(
            saved_mixed, first, second, third) != expected ||
        g_pointer_double_pointer_callback_calls != 1u)
        return 0;

    if (!xb_macho_release_discovered_application(&application) ||
        application.owned_import_thunk_count != 0u ||
        application.root_image.allocation != NULL ||
        application.dylibs.image_count != 0u)
        return 0;
    if (VirtualQuery(saved_mixed, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_FREE)
        return 0;
    if (VirtualQuery(saved_septenary, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_FREE)
        return 0;
    return 1;
}

static int test_application_owned_mixed_aggregate_thunks(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    static const xb_macho_runtime_callback_binding invalid_binding = {
        "_invalid_mixed_aggregate_symbol",
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_MIXED_AGGREGATE,
        { .mixed_aggregate = NULL }
    };
    static const xb_macho_runtime_callback_binding bindings[] = {
        {
            "_root_symbol",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_MIXED_AGGREGATE,
            { .mixed_aggregate =
                  xb9_heterogeneous_mixed_aggregate_callback }
        }
    };
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    void *classic_slot, *chained_slot, *provider_import_slot = NULL;
    uint64_t classic_value = 0u, chained_value = 0u;
    uint64_t provider_import_value = 0u;
    void *saved_thunk = NULL;
    size_t i;
    int provider_found = 0;
    const double floating = 17.25;
    const uintptr_t integer = (uintptr_t)UINT64_C(0xFEDCBA9876543210);
    const xb9_sysv_mixed_aggregate_argument value = { floating, integer };
    const uintptr_t expected = xb9_mixed_aggregate_result(value);
    MEMORY_BASIC_INFORMATION memory_info;

    memset(&application, 0, sizeof(application));
    if (!build_nested_discovery(
            root_path, provider_path, core_path, host_root))
        return 0;

    status = xb_macho_map_discovered_application_with_callbacks(
        &g_discovery, &invalid_binding, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_INVALID_ARGUMENT ||
        application.owned_import_thunk_count != 0u)
        return 0;

    status = xb_macho_map_discovered_application_with_callbacks(
        &g_discovery, bindings, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        application.owned_import_thunk_count != 1u ||
        application.root_image.allocation == NULL ||
        application.dylibs.image_count != 2u)
        return 0;

    if (application.owned_import_thunks[0].signature !=
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_MIXED_AGGREGATE ||
        application.owned_import_thunks[0].thunk.entry_point == NULL)
        return 0;
    saved_thunk = application.owned_import_thunks[0].thunk.entry_point;
    if (VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_COMMIT ||
        memory_info.Protect != PAGE_EXECUTE_READ)
        return 0;

    classic_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1020));
    chained_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1088));
    if (classic_slot == NULL || chained_slot == NULL) return 0;
    memcpy(&classic_value, classic_slot, sizeof(classic_value));
    memcpy(&chained_value, chained_slot, sizeof(chained_value));
    if (classic_value != (uint64_t)(uintptr_t)saved_thunk ||
        chained_value != (uint64_t)(uintptr_t)saved_thunk + UINT64_C(3))
        return 0;

    for (i = 0u; i < application.dylibs.image_count; ++i) {
        if (application.dylibs.discovery_image_indices[i] == 1u) {
            provider_found = 1;
            provider_import_slot = xb_macho_dylib_vm_address_to_host(
                &application.dylibs.images[i].runtime_image.mapped_image,
                DYLIB_VM + UINT64_C(0x1020));
            break;
        }
    }
    if (!provider_found || provider_import_slot == NULL) return 0;
    memcpy(&provider_import_value, provider_import_slot,
           sizeof(provider_import_value));
    if (provider_import_value != (uint64_t)(uintptr_t)saved_thunk)
        return 0;

    g_mixed_aggregate_callback_calls = 0u;
    if (xb9_test_call_sysv_mixed_aggregate_entry_win64(
            saved_thunk, floating, integer) != expected ||
        g_mixed_aggregate_callback_calls != 1u)
        return 0;

    if (!xb_macho_release_discovered_application(&application) ||
        application.owned_import_thunk_count != 0u ||
        application.root_image.allocation != NULL ||
        application.dylibs.image_count != 0u)
        return 0;
    if (VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_FREE)
        return 0;
    return 1;
}

static int test_application_owned_mixed_aggregate_return_thunks(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    static const xb_macho_runtime_callback_binding invalid_binding = {
        "_invalid_mixed_aggregate_return_symbol",
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_MIXED_AGGREGATE_RETURN,
        { .mixed_aggregate_return = NULL }
    };
    static const xb_macho_runtime_callback_binding bindings[] = {
        {
            "_root_symbol",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_MIXED_AGGREGATE_RETURN,
            { .mixed_aggregate_return =
                  xb9_heterogeneous_mixed_aggregate_return_callback }
        }
    };
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    void *classic_slot, *chained_slot, *provider_import_slot = NULL;
    uint64_t classic_value = 0u, chained_value = 0u;
    uint64_t provider_import_value = 0u, floating_bits = 0u;
    void *saved_thunk = NULL;
    size_t i;
    int provider_found = 0;
    const double expected_floating = 23.5;
    const uintptr_t expected_integer =
        (uintptr_t)UINT64_C(0xD1C2B3A495867768);
    uintptr_t expected;
    MEMORY_BASIC_INFORMATION memory_info;

    memcpy(&floating_bits, &expected_floating, sizeof(floating_bits));
    expected = (uintptr_t)floating_bits ^ expected_integer;

    memset(&application, 0, sizeof(application));
    if (!build_nested_discovery(
            root_path, provider_path, core_path, host_root))
        return 0;

    status = xb_macho_map_discovered_application_with_callbacks(
        &g_discovery, &invalid_binding, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_INVALID_ARGUMENT ||
        application.owned_import_thunk_count != 0u)
        return 0;

    status = xb_macho_map_discovered_application_with_callbacks(
        &g_discovery, bindings, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        application.owned_import_thunk_count != 1u ||
        application.root_image.allocation == NULL ||
        application.dylibs.image_count != 2u)
        return 0;

    if (application.owned_import_thunks[0].signature !=
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_MIXED_AGGREGATE_RETURN ||
        application.owned_import_thunks[0].thunk.entry_point == NULL)
        return 0;
    saved_thunk = application.owned_import_thunks[0].thunk.entry_point;
    if (VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_COMMIT ||
        memory_info.Protect != PAGE_EXECUTE_READ)
        return 0;

    classic_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1020));
    chained_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1088));
    if (classic_slot == NULL || chained_slot == NULL) return 0;
    memcpy(&classic_value, classic_slot, sizeof(classic_value));
    memcpy(&chained_value, chained_slot, sizeof(chained_value));
    if (classic_value != (uint64_t)(uintptr_t)saved_thunk ||
        chained_value != (uint64_t)(uintptr_t)saved_thunk + UINT64_C(3))
        return 0;

    for (i = 0u; i < application.dylibs.image_count; ++i) {
        if (application.dylibs.discovery_image_indices[i] == 1u) {
            provider_found = 1;
            provider_import_slot = xb_macho_dylib_vm_address_to_host(
                &application.dylibs.images[i].runtime_image.mapped_image,
                DYLIB_VM + UINT64_C(0x1020));
            break;
        }
    }
    if (!provider_found || provider_import_slot == NULL) return 0;
    memcpy(&provider_import_value, provider_import_slot,
           sizeof(provider_import_value));
    if (provider_import_value != (uint64_t)(uintptr_t)saved_thunk)
        return 0;

    g_mixed_aggregate_return_callback_calls = 0u;
    if (xb9_test_call_sysv_mixed_aggregate_return_entry_win64(
            saved_thunk) != expected ||
        g_mixed_aggregate_return_callback_calls != 1u)
        return 0;

    if (!xb_macho_release_discovered_application(&application) ||
        application.owned_import_thunk_count != 0u ||
        application.root_image.allocation != NULL ||
        application.dylibs.image_count != 0u)
        return 0;
    if (VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_FREE)
        return 0;
    return 1;
}

static int test_application_owned_mixed_aggregate_roundtrip_thunks(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    static const xb_macho_runtime_callback_binding invalid_binding = {
        "_invalid_mixed_aggregate_roundtrip_symbol",
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_MIXED_AGGREGATE_ROUNDTRIP,
        { .mixed_aggregate_roundtrip = NULL }
    };
    static const xb_macho_runtime_callback_binding bindings[] = {
        {
            "_root_symbol",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_MIXED_AGGREGATE_ROUNDTRIP,
            { .mixed_aggregate_roundtrip =
                  xb9_heterogeneous_mixed_aggregate_roundtrip_callback }
        }
    };
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    void *classic_slot, *chained_slot, *provider_import_slot = NULL;
    uint64_t classic_value = 0u, chained_value = 0u;
    uint64_t provider_import_value = 0u, floating_bits = 0u;
    void *saved_thunk = NULL;
    size_t i;
    int provider_found = 0;
    const double input_floating = 21.5;
    const double expected_floating = 23.0;
    const uintptr_t input_integer =
        (uintptr_t)UINT64_C(0x123456789ABCDEF0);
    const uintptr_t expected_integer =
        input_integer ^ (uintptr_t)UINT64_C(0xC3D2E1F08796A5B4);
    uintptr_t expected;
    MEMORY_BASIC_INFORMATION memory_info;

    memcpy(&floating_bits, &expected_floating, sizeof(floating_bits));
    expected = (uintptr_t)floating_bits ^ expected_integer;

    memset(&application, 0, sizeof(application));
    if (!build_nested_discovery(
            root_path, provider_path, core_path, host_root))
        return 0;

    status = xb_macho_map_discovered_application_with_callbacks(
        &g_discovery, &invalid_binding, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_INVALID_ARGUMENT ||
        application.owned_import_thunk_count != 0u)
        return 0;

    status = xb_macho_map_discovered_application_with_callbacks(
        &g_discovery, bindings, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        application.owned_import_thunk_count != 1u ||
        application.root_image.allocation == NULL ||
        application.dylibs.image_count != 2u)
        return 0;

    if (application.owned_import_thunks[0].signature !=
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_MIXED_AGGREGATE_ROUNDTRIP ||
        application.owned_import_thunks[0].thunk.entry_point == NULL)
        return 0;
    saved_thunk = application.owned_import_thunks[0].thunk.entry_point;
    if (VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_COMMIT ||
        memory_info.Protect != PAGE_EXECUTE_READ)
        return 0;

    classic_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1020));
    chained_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1088));
    if (classic_slot == NULL || chained_slot == NULL) return 0;
    memcpy(&classic_value, classic_slot, sizeof(classic_value));
    memcpy(&chained_value, chained_slot, sizeof(chained_value));
    if (classic_value != (uint64_t)(uintptr_t)saved_thunk ||
        chained_value != (uint64_t)(uintptr_t)saved_thunk + UINT64_C(3))
        return 0;

    for (i = 0u; i < application.dylibs.image_count; ++i) {
        if (application.dylibs.discovery_image_indices[i] == 1u) {
            provider_found = 1;
            provider_import_slot = xb_macho_dylib_vm_address_to_host(
                &application.dylibs.images[i].runtime_image.mapped_image,
                DYLIB_VM + UINT64_C(0x1020));
            break;
        }
    }
    if (!provider_found || provider_import_slot == NULL) return 0;
    memcpy(&provider_import_value, provider_import_slot,
           sizeof(provider_import_value));
    if (provider_import_value != (uint64_t)(uintptr_t)saved_thunk)
        return 0;

    g_mixed_aggregate_roundtrip_callback_calls = 0u;
    if (xb9_test_call_sysv_mixed_aggregate_roundtrip_entry_win64(
            saved_thunk, input_floating, input_integer) != expected ||
        g_mixed_aggregate_roundtrip_callback_calls != 1u ||
        g_mixed_aggregate_roundtrip_last_input.floating != input_floating ||
        g_mixed_aggregate_roundtrip_last_input.integer != input_integer)
        return 0;

    if (!xb_macho_release_discovered_application(&application) ||
        application.owned_import_thunk_count != 0u ||
        application.root_image.allocation != NULL ||
        application.dylibs.image_count != 0u)
        return 0;
    if (VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_FREE)
        return 0;
    return 1;
}


static const xb9_sysv_amd64_type g_xb9_generic_entry_pointer_type = {
    XB9_SYSV_AMD64_TYPE_POINTER, sizeof(uintptr_t), sizeof(uintptr_t),
    NULL, 0u, NULL, 0u, 0u
};

static int test_application_owned_generic_sysv_entry_thunks(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    const xb9_sysv_amd64_type *argument_types[1] = {
        &g_xb9_generic_entry_pointer_type
    };
    xb9_sysv_amd64_classification classifications[1];
    xb9_sysv_amd64_classification return_classification;
    xb9_sysv_amd64_argument_plan argument_plans[1];
    xb9_sysv_amd64_stack_argument_placement stack_placements[1];
    xb9_sysv_amd64_signature_plan signature;
    xb9_sysv_amd64_win64_value_kind value_kinds[1] = {
        XB9_SYSV_AMD64_WIN64_VALUE_INTEGER
    };
    xb9_sysv_amd64_entry_binding entry_binding;
    xb_macho_runtime_sysv_entry_binding bindings[1];
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    size_t stack_placement_count = 0u, i;
    void *classic_slot, *chained_slot, *provider_import_slot = NULL;
    uint64_t classic_value = 0u, chained_value = 0u, provider_import_value = 0u;
    void *saved_thunk;
    size_t provider_found = 0u;
    const uintptr_t input = UINT64_C(0x1122334455667788);
    const uintptr_t expected =
        (input ^ UINT64_C(0xA5A55A5AF00F0FF0)) +
        UINT64_C(0x0000000000010203);
    MEMORY_BASIC_INFORMATION memory_info;

    if (xb9_sysv_amd64_classify_type(
            argument_types[0], 0u, &classifications[0]) !=
        XB9_SYSV_AMD64_CLASSIFIER_OK ||
        xb9_sysv_amd64_classify_type(
            &g_xb9_generic_entry_pointer_type, 0u,
            &return_classification) != XB9_SYSV_AMD64_CLASSIFIER_OK ||
        xb9_sysv_amd64_plan_signature(
            classifications, 1u, &return_classification,
            argument_plans, 1u, stack_placements, 1u,
            &stack_placement_count, &signature) !=
        XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK)
        return 0;

    memset(&entry_binding, 0, sizeof(entry_binding));
    entry_binding.target =
        (xb9_sysv_amd64_win64_target)xb9_root_symbol_pointer_callback;
    entry_binding.classifications = classifications;
    entry_binding.argument_plans = argument_plans;
    entry_binding.stack_placements = stack_placements;
    entry_binding.stack_placement_count = stack_placement_count;
    entry_binding.signature = &signature;
    entry_binding.return_classification = &return_classification;
    entry_binding.value_kinds = value_kinds;
    entry_binding.argument_count = 1u;
    bindings[0].symbol_name = "_root_symbol";
    bindings[0].binding = &entry_binding;

    memset(&application, 0, sizeof(application));
    if (!build_nested_discovery(
            root_path, provider_path, core_path, host_root))
        return 0;

    status = xb_macho_map_discovered_application_with_sysv_entry_bindings(
        &g_discovery, bindings, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        application.sysv_entry_import_thunk_count != 1u ||
        application.sysv_entry_import_thunks[0].thunk.entry_point == NULL ||
        application.sysv_entry_import_thunks[0].binding != &entry_binding ||
        application.root_image.allocation == NULL ||
        application.dylibs.image_count != 2u)
        return 0;

    saved_thunk = application.sysv_entry_import_thunks[0].thunk.entry_point;
    if (VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_COMMIT ||
        memory_info.Protect != PAGE_EXECUTE_READ)
        return 0;

    classic_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1020));
    chained_slot = xb_macho_vm_address_to_host(
        &application.root_image, ROOT_VM + UINT64_C(0x1088));
    if (classic_slot == NULL || chained_slot == NULL) return 0;
    memcpy(&classic_value, classic_slot, sizeof(classic_value));
    memcpy(&chained_value, chained_slot, sizeof(chained_value));
    if (classic_value != (uint64_t)(uintptr_t)saved_thunk ||
        chained_value != (uint64_t)(uintptr_t)saved_thunk + UINT64_C(3))
        return 0;

    for (i = 0u; i < application.dylibs.image_count; ++i) {
        if (application.dylibs.discovery_image_indices[i] == 1u) {
            provider_found = 1u;
            provider_import_slot = xb_macho_dylib_vm_address_to_host(
                &application.dylibs.images[i].runtime_image.mapped_image,
                DYLIB_VM + UINT64_C(0x1020));
            break;
        }
    }
    if (provider_found == 0u || provider_import_slot == NULL) return 0;
    memcpy(&provider_import_value, provider_import_slot,
           sizeof(provider_import_value));
    if (provider_import_value != (uint64_t)(uintptr_t)saved_thunk)
        return 0;

    g_pointer_unary_callback_calls = 0u;
    if (xb9_test_call_sysv_pointer_unary_entry_win64(
            saved_thunk, input) != expected ||
        g_pointer_unary_callback_calls != 1u)
        return 0;

    if (!xb_macho_release_discovered_application(&application) ||
        application.sysv_entry_import_thunk_count != 0u ||
        application.root_image.allocation != NULL ||
        application.dylibs.image_count != 0u)
        return 0;
    if (VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_FREE)
        return 0;
    return 1;
}


static const xb9_sysv_amd64_type g_xb9_generic_entry_float64_type = {
    XB9_SYSV_AMD64_TYPE_FLOAT64, sizeof(double), _Alignof(double),
    NULL, 0u, NULL, 0u, 0u
};

static const xb9_sysv_amd64_type g_xb9_generic_entry_integer_type = {
    XB9_SYSV_AMD64_TYPE_INTEGER, sizeof(uintptr_t), _Alignof(uintptr_t),
    NULL, 0u, NULL, 0u, 0u
};

static const xb9_sysv_amd64_field g_xb9_generic_mixed_aggregate_fields[2] = {
    { offsetof(xb9_sysv_mixed_aggregate_argument, floating),
      &g_xb9_generic_entry_float64_type },
    { offsetof(xb9_sysv_mixed_aggregate_argument, integer),
      &g_xb9_generic_entry_integer_type }
};

static const xb9_sysv_amd64_type g_xb9_generic_mixed_aggregate_type = {
    XB9_SYSV_AMD64_TYPE_STRUCT,
    sizeof(xb9_sysv_mixed_aggregate_argument),
    _Alignof(xb9_sysv_mixed_aggregate_argument),
    g_xb9_generic_mixed_aggregate_fields, 2u, NULL, 0u, 0u
};


typedef struct xb9_generic_large_sret_value {
    uint64_t words[5];
} xb9_generic_large_sret_value;

static const xb9_sysv_amd64_type g_xb9_generic_large_sret_type = {
    XB9_SYSV_AMD64_TYPE_STRUCT,
    sizeof(xb9_generic_large_sret_value),
    _Alignof(xb9_generic_large_sret_value),
    NULL, 0u, NULL, 0u, 0u
};

static volatile unsigned g_large_sret_callback_calls = 0u;

static xb9_generic_large_sret_value __cdecl
xb9_heterogeneous_large_sret_callback(uintptr_t seed) {
    xb9_generic_large_sret_value result;
    size_t i;
    ++g_large_sret_callback_calls;
    for (i = 0u; i < 5u; ++i)
        result.words[i] = seed + (uintptr_t)(i + 1u) *
            (uintptr_t)UINT64_C(0x0102030405060708);
    return result;
}

extern uintptr_t __cdecl
xb9_test_call_sysv_large_aggregate_return_entry_win64(
    void *entry_point, uintptr_t seed, void *out_result);


typedef struct xb9_generic_integer_pair_return {
    uintptr_t first;
    uintptr_t second;
} xb9_generic_integer_pair_return;

static const xb9_sysv_amd64_field g_xb9_generic_integer_pair_fields[2] = {
    { offsetof(xb9_generic_integer_pair_return, first),
      &g_xb9_generic_entry_integer_type },
    { offsetof(xb9_generic_integer_pair_return, second),
      &g_xb9_generic_entry_integer_type }
};

static const xb9_sysv_amd64_type g_xb9_generic_integer_pair_type = {
    XB9_SYSV_AMD64_TYPE_STRUCT,
    sizeof(xb9_generic_integer_pair_return),
    _Alignof(xb9_generic_integer_pair_return),
    g_xb9_generic_integer_pair_fields, 2u, NULL, 0u, 0u
};

static volatile unsigned g_integer_pair_return_callback_calls = 0u;

static xb9_generic_integer_pair_return __cdecl
xb9_heterogeneous_integer_pair_return_callback(void) {
    const xb9_generic_integer_pair_return result = {
        (uintptr_t)UINT64_C(0x1029384756ABCDEF),
        (uintptr_t)UINT64_C(0xFEDCBA6547382910)
    };
    ++g_integer_pair_return_callback_calls;
    return result;
}

extern uintptr_t __cdecl
xb9_test_call_sysv_integer_pair_return_entry_win64(void *entry_point);


typedef struct xb9_generic_sse_pair_return {
    double first;
    double second;
} xb9_generic_sse_pair_return;

static const xb9_sysv_amd64_field g_xb9_generic_sse_pair_fields[2] = {
    { offsetof(xb9_generic_sse_pair_return, first),
      &g_xb9_generic_entry_float64_type },
    { offsetof(xb9_generic_sse_pair_return, second),
      &g_xb9_generic_entry_float64_type }
};

static const xb9_sysv_amd64_type g_xb9_generic_sse_pair_type = {
    XB9_SYSV_AMD64_TYPE_STRUCT,
    sizeof(xb9_generic_sse_pair_return),
    _Alignof(xb9_generic_sse_pair_return),
    g_xb9_generic_sse_pair_fields, 2u, NULL, 0u, 0u
};

static volatile unsigned g_sse_pair_return_callback_calls = 0u;

static xb9_generic_sse_pair_return __cdecl
xb9_heterogeneous_sse_pair_return_callback(void) {
    const xb9_generic_sse_pair_return result = { 3.125, -12.5 };
    ++g_sse_pair_return_callback_calls;
    return result;
}

extern uintptr_t __cdecl
xb9_test_call_sysv_sse_pair_return_entry_win64(void *entry_point);


typedef struct xb9_generic_integer_sse_return {
    uintptr_t integer;
    double floating;
} xb9_generic_integer_sse_return;

static const xb9_sysv_amd64_field g_xb9_generic_integer_sse_fields[2] = {
    { offsetof(xb9_generic_integer_sse_return, integer),
      &g_xb9_generic_entry_integer_type },
    { offsetof(xb9_generic_integer_sse_return, floating),
      &g_xb9_generic_entry_float64_type }
};

static const xb9_sysv_amd64_type g_xb9_generic_integer_sse_type = {
    XB9_SYSV_AMD64_TYPE_STRUCT,
    sizeof(xb9_generic_integer_sse_return),
    _Alignof(xb9_generic_integer_sse_return),
    g_xb9_generic_integer_sse_fields, 2u, NULL, 0u, 0u
};

static volatile unsigned g_integer_sse_return_callback_calls = 0u;

static xb9_generic_integer_sse_return __cdecl
xb9_heterogeneous_integer_sse_return_callback(void) {
    const xb9_generic_integer_sse_return result = {
        (uintptr_t)UINT64_C(0xA1B2C3D4E5F60718), 19.75
    };
    ++g_integer_sse_return_callback_calls;
    return result;
}

extern uintptr_t __cdecl
xb9_test_call_sysv_integer_sse_return_entry_win64(void *entry_point);

static int xb9_verify_generic_entry_import_slots(
    const xb_macho_runtime_application_result *application,
    void *expected_entry) {
    void *classic_slot, *chained_slot, *provider_import_slot = NULL;
    uint64_t classic_value = 0u, chained_value = 0u, provider_import_value = 0u;
    size_t i;
    int provider_found = 0;

    if (application == NULL || expected_entry == NULL ||
        application->sysv_entry_import_thunk_count != 1u ||
        application->root_image.allocation == NULL ||
        application->dylibs.image_count != 2u)
        return 0;

    classic_slot = xb_macho_vm_address_to_host(
        &application->root_image, ROOT_VM + UINT64_C(0x1020));
    chained_slot = xb_macho_vm_address_to_host(
        &application->root_image, ROOT_VM + UINT64_C(0x1088));
    if (classic_slot == NULL || chained_slot == NULL) return 0;
    memcpy(&classic_value, classic_slot, sizeof(classic_value));
    memcpy(&chained_value, chained_slot, sizeof(chained_value));
    if (classic_value != (uint64_t)(uintptr_t)expected_entry ||
        chained_value != (uint64_t)(uintptr_t)expected_entry + UINT64_C(3))
        return 0;

    for (i = 0u; i < application->dylibs.image_count; ++i) {
        if (application->dylibs.discovery_image_indices[i] == 1u) {
            provider_found = 1;
            provider_import_slot = xb_macho_dylib_vm_address_to_host(
                &application->dylibs.images[i].runtime_image.mapped_image,
                DYLIB_VM + UINT64_C(0x1020));
            break;
        }
    }
    if (!provider_found || provider_import_slot == NULL) return 0;
    memcpy(&provider_import_value, provider_import_slot,
           sizeof(provider_import_value));
    return provider_import_value == (uint64_t)(uintptr_t)expected_entry;
}

static int test_application_owned_generic_sysv_mixed_register_thunks(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    const xb9_sysv_amd64_type *argument_types[3] = {
        &g_xb9_generic_entry_pointer_type,
        &g_xb9_generic_entry_float64_type,
        &g_xb9_generic_entry_pointer_type
    };
    xb9_sysv_amd64_classification classifications[3];
    xb9_sysv_amd64_classification return_classification;
    xb9_sysv_amd64_argument_plan argument_plans[3];
    xb9_sysv_amd64_stack_argument_placement stack_placements[3];
    xb9_sysv_amd64_signature_plan signature;
    const xb9_sysv_amd64_win64_value_kind value_kinds[3] = {
        XB9_SYSV_AMD64_WIN64_VALUE_INTEGER,
        XB9_SYSV_AMD64_WIN64_VALUE_FLOAT64,
        XB9_SYSV_AMD64_WIN64_VALUE_INTEGER
    };
    xb9_sysv_amd64_entry_binding entry_binding;
    xb_macho_runtime_sysv_entry_binding bindings[1];
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    size_t stack_placement_count = 0u, i;
    void *saved_thunk;
    const uintptr_t first = UINT64_C(0x123456789ABCDEF0);
    const double second = 13.25;
    const uintptr_t third = UINT64_C(0x0FEDCBA987654321);
    const uintptr_t expected =
        xb9_pointer_double_pointer_result(first, second, third);
    MEMORY_BASIC_INFORMATION memory_info;

    for (i = 0u; i < 3u; ++i) {
        if (xb9_sysv_amd64_classify_type(
                argument_types[i], 0u, &classifications[i]) !=
            XB9_SYSV_AMD64_CLASSIFIER_OK)
            return 0;
    }
    if (xb9_sysv_amd64_classify_type(
            &g_xb9_generic_entry_pointer_type, 0u,
            &return_classification) != XB9_SYSV_AMD64_CLASSIFIER_OK ||
        xb9_sysv_amd64_plan_signature(
            classifications, 3u, &return_classification,
            argument_plans, 3u, stack_placements, 3u,
            &stack_placement_count, &signature) !=
        XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK)
        return 0;

    memset(&entry_binding, 0, sizeof(entry_binding));
    entry_binding.target =
        (xb9_sysv_amd64_win64_target)
            xb9_heterogeneous_pointer_double_pointer_callback;
    entry_binding.classifications = classifications;
    entry_binding.argument_plans = argument_plans;
    entry_binding.stack_placements = stack_placements;
    entry_binding.stack_placement_count = stack_placement_count;
    entry_binding.signature = &signature;
    entry_binding.return_classification = &return_classification;
    entry_binding.value_kinds = value_kinds;
    entry_binding.argument_count = 3u;
    bindings[0].symbol_name = "_root_symbol";
    bindings[0].binding = &entry_binding;

    memset(&application, 0, sizeof(application));
    if (!build_nested_discovery(
            root_path, provider_path, core_path, host_root))
        return 0;
    status = xb_macho_map_discovered_application_with_sysv_entry_bindings(
        &g_discovery, bindings, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        application.sysv_entry_import_thunk_count != 1u)
        return 0;

    saved_thunk = application.sysv_entry_import_thunks[0].thunk.entry_point;
    if (!xb9_verify_generic_entry_import_slots(&application, saved_thunk) ||
        VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_COMMIT ||
        memory_info.Protect != PAGE_EXECUTE_READ)
        return 0;

    g_pointer_double_pointer_callback_calls = 0u;
    if (xb9_test_call_sysv_pointer_double_pointer_entry_win64(
            saved_thunk, first, second, third) != expected ||
        g_pointer_double_pointer_callback_calls != 1u)
        return 0;

    if (!xb_macho_release_discovered_application(&application) ||
        application.sysv_entry_import_thunk_count != 0u ||
        application.root_image.allocation != NULL ||
        application.dylibs.image_count != 0u)
        return 0;
    return VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) != 0u &&
           memory_info.State == MEM_FREE;
}

static int test_application_owned_generic_sysv_mixed_aggregate_thunks(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    const xb9_sysv_amd64_type *argument_types[1] = {
        &g_xb9_generic_mixed_aggregate_type
    };
    xb9_sysv_amd64_classification classifications[1];
    xb9_sysv_amd64_classification return_classification;
    xb9_sysv_amd64_argument_plan argument_plans[1];
    xb9_sysv_amd64_stack_argument_placement stack_placements[1];
    xb9_sysv_amd64_signature_plan signature;
    const xb9_sysv_amd64_win64_value_kind value_kinds[1] = {
        XB9_SYSV_AMD64_WIN64_VALUE_AGGREGATE
    };
    xb9_sysv_amd64_entry_binding entry_binding;
    xb_macho_runtime_sysv_entry_binding bindings[1];
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    size_t stack_placement_count = 0u;
    void *saved_thunk;
    const xb9_sysv_mixed_aggregate_argument value = {
        17.25, (uintptr_t)UINT64_C(0xFEDCBA9876543210)
    };
    const uintptr_t expected = xb9_mixed_aggregate_result(value);
    MEMORY_BASIC_INFORMATION memory_info;

    if (xb9_sysv_amd64_classify_type(
            argument_types[0], 0u, &classifications[0]) !=
        XB9_SYSV_AMD64_CLASSIFIER_OK ||
        xb9_sysv_amd64_classify_type(
            &g_xb9_generic_entry_pointer_type, 0u,
            &return_classification) != XB9_SYSV_AMD64_CLASSIFIER_OK ||
        xb9_sysv_amd64_plan_signature(
            classifications, 1u, &return_classification,
            argument_plans, 1u, stack_placements, 1u,
            &stack_placement_count, &signature) !=
        XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK ||
        classifications[0].eightbyte_count != 2u ||
        classifications[0].eightbytes[0] != XB9_SYSV_AMD64_CLASS_SSE ||
        classifications[0].eightbytes[1] != XB9_SYSV_AMD64_CLASS_INTEGER)
        return 0;

    memset(&entry_binding, 0, sizeof(entry_binding));
    entry_binding.target =
        (xb9_sysv_amd64_win64_target)
            xb9_heterogeneous_mixed_aggregate_callback;
    entry_binding.classifications = classifications;
    entry_binding.argument_plans = argument_plans;
    entry_binding.stack_placements = stack_placements;
    entry_binding.stack_placement_count = stack_placement_count;
    entry_binding.signature = &signature;
    entry_binding.return_classification = &return_classification;
    entry_binding.value_kinds = value_kinds;
    entry_binding.argument_count = 1u;
    bindings[0].symbol_name = "_root_symbol";
    bindings[0].binding = &entry_binding;

    memset(&application, 0, sizeof(application));
    if (!build_nested_discovery(
            root_path, provider_path, core_path, host_root))
        return 0;
    status = xb_macho_map_discovered_application_with_sysv_entry_bindings(
        &g_discovery, bindings, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        application.sysv_entry_import_thunk_count != 1u)
        return 0;

    saved_thunk = application.sysv_entry_import_thunks[0].thunk.entry_point;
    if (!xb9_verify_generic_entry_import_slots(&application, saved_thunk) ||
        VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_COMMIT ||
        memory_info.Protect != PAGE_EXECUTE_READ)
        return 0;

    g_mixed_aggregate_callback_calls = 0u;
    if (xb9_test_call_sysv_mixed_aggregate_entry_win64(
            saved_thunk, value.floating, value.integer) != expected ||
        g_mixed_aggregate_callback_calls != 1u)
        return 0;

    if (!xb_macho_release_discovered_application(&application) ||
        application.sysv_entry_import_thunk_count != 0u ||
        application.root_image.allocation != NULL ||
        application.dylibs.image_count != 0u)
        return 0;
    return VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) != 0u &&
           memory_info.State == MEM_FREE;
}


static int test_application_owned_generic_sysv_septenary_stack_thunk(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    const xb9_sysv_amd64_type *argument_types[7] = {
        &g_xb9_generic_entry_pointer_type,
        &g_xb9_generic_entry_pointer_type,
        &g_xb9_generic_entry_pointer_type,
        &g_xb9_generic_entry_pointer_type,
        &g_xb9_generic_entry_pointer_type,
        &g_xb9_generic_entry_pointer_type,
        &g_xb9_generic_entry_pointer_type
    };
    xb9_sysv_amd64_classification classifications[7];
    xb9_sysv_amd64_classification return_classification;
    xb9_sysv_amd64_argument_plan argument_plans[7];
    xb9_sysv_amd64_stack_argument_placement stack_placements[7];
    xb9_sysv_amd64_signature_plan signature;
    const xb9_sysv_amd64_win64_value_kind value_kinds[7] = {
        XB9_SYSV_AMD64_WIN64_VALUE_INTEGER,
        XB9_SYSV_AMD64_WIN64_VALUE_INTEGER,
        XB9_SYSV_AMD64_WIN64_VALUE_INTEGER,
        XB9_SYSV_AMD64_WIN64_VALUE_INTEGER,
        XB9_SYSV_AMD64_WIN64_VALUE_INTEGER,
        XB9_SYSV_AMD64_WIN64_VALUE_INTEGER,
        XB9_SYSV_AMD64_WIN64_VALUE_INTEGER
    };
    xb9_sysv_amd64_entry_binding entry_binding;
    xb_macho_runtime_sysv_entry_binding bindings[1];
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    size_t stack_placement_count = 0u, i;
    void *saved_thunk;
    const uintptr_t first = UINT64_C(0x1010101010101010);
    const uintptr_t second = UINT64_C(0x2222222222222222);
    const uintptr_t third = UINT64_C(0x3333333333333333);
    const uintptr_t fourth = UINT64_C(0x4444444444444444);
    const uintptr_t fifth = UINT64_C(0x5555555555555555);
    const uintptr_t sixth = UINT64_C(0x6666666666666666);
    const uintptr_t seventh = UINT64_C(0x7777777777777777);
    const uintptr_t expected =
        xb9_septenary_result(first, second, third, fourth,
                             fifth, sixth, seventh);
    MEMORY_BASIC_INFORMATION memory_info;

    for (i = 0u; i < 7u; ++i) {
        if (xb9_sysv_amd64_classify_type(
                argument_types[i], 0u, &classifications[i]) !=
            XB9_SYSV_AMD64_CLASSIFIER_OK)
            return 0;
    }
    if (xb9_sysv_amd64_classify_type(
            &g_xb9_generic_entry_pointer_type, 0u,
            &return_classification) != XB9_SYSV_AMD64_CLASSIFIER_OK ||
        xb9_sysv_amd64_plan_signature(
            classifications, 7u, &return_classification,
            argument_plans, 7u, stack_placements, 7u,
            &stack_placement_count, &signature) !=
        XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK ||
        stack_placement_count != 1u ||
        argument_plans[6].is_stack == 0u ||
        stack_placements[0].argument_index != 6u)
        return 0;

    memset(&entry_binding, 0, sizeof(entry_binding));
    entry_binding.target =
        (xb9_sysv_amd64_win64_target)
            xb9_heterogeneous_pointer_septenary_callback;
    entry_binding.classifications = classifications;
    entry_binding.argument_plans = argument_plans;
    entry_binding.stack_placements = stack_placements;
    entry_binding.stack_placement_count = stack_placement_count;
    entry_binding.signature = &signature;
    entry_binding.return_classification = &return_classification;
    entry_binding.value_kinds = value_kinds;
    entry_binding.argument_count = 7u;
    bindings[0].symbol_name = "_root_symbol";
    bindings[0].binding = &entry_binding;

    memset(&application, 0, sizeof(application));
    if (!build_nested_discovery(
            root_path, provider_path, core_path, host_root))
        return 0;
    status = xb_macho_map_discovered_application_with_sysv_entry_bindings(
        &g_discovery, bindings, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        application.sysv_entry_import_thunk_count != 1u)
        return 0;

    saved_thunk = application.sysv_entry_import_thunks[0].thunk.entry_point;
    if (!xb9_verify_generic_entry_import_slots(&application, saved_thunk) ||
        VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_COMMIT ||
        memory_info.Protect != PAGE_EXECUTE_READ)
        return 0;

    g_pointer_septenary_callback_calls = 0u;
    if (xb9_test_call_sysv_pointer_septenary_entry_win64(
            saved_thunk, first, second, third, fourth,
            fifth, sixth, seventh) != expected ||
        g_pointer_septenary_callback_calls != 1u)
        return 0;

    if (!xb_macho_release_discovered_application(&application) ||
        application.sysv_entry_import_thunk_count != 0u ||
        application.root_image.allocation != NULL ||
        application.dylibs.image_count != 0u)
        return 0;
    return VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) != 0u &&
           memory_info.State == MEM_FREE;
}


static int test_application_owned_generic_sysv_mixed_aggregate_return_thunk(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    xb9_sysv_amd64_classification return_classification;
    xb9_sysv_amd64_signature_plan signature;
    xb_macho_runtime_sysv_entry_binding bindings[1];
    xb9_sysv_amd64_entry_binding entry_binding;
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    size_t stack_placement_count = 0u;
    void *saved_thunk;
    const xb9_sysv_mixed_aggregate_argument expected_value = {
        23.5, (uintptr_t)UINT64_C(0xD1C2B3A495867768)
    };
    uint64_t floating_bits = 0u;
    uintptr_t expected_fingerprint, observed_fingerprint;
    MEMORY_BASIC_INFORMATION memory_info;

    if (xb9_sysv_amd64_classify_type(
            &g_xb9_generic_mixed_aggregate_type, 0u,
            &return_classification) != XB9_SYSV_AMD64_CLASSIFIER_OK ||
        xb9_sysv_amd64_plan_signature(
            NULL, 0u, &return_classification,
            NULL, 0u, NULL, 0u, &stack_placement_count, &signature) !=
        XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK ||
        signature.result.locations[0].bank !=
            XB9_SYSV_AMD64_RETURN_BANK_SSE ||
        signature.result.locations[0].register_index != 0u ||
        signature.result.locations[1].bank !=
            XB9_SYSV_AMD64_RETURN_BANK_INTEGER ||
        signature.result.locations[1].register_index != 0u)
        return 0;

    memset(&entry_binding, 0, sizeof(entry_binding));
    entry_binding.target =
        (xb9_sysv_amd64_win64_target)
            xb9_heterogeneous_mixed_aggregate_return_callback;
    entry_binding.signature = &signature;
    entry_binding.return_classification = &return_classification;
    bindings[0].symbol_name = "_root_symbol";
    bindings[0].binding = &entry_binding;

    memset(&application, 0, sizeof(application));
    if (!build_nested_discovery(
            root_path, provider_path, core_path, host_root))
        return 0;
    status = xb_macho_map_discovered_application_with_sysv_entry_bindings(
        &g_discovery, bindings, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        application.sysv_entry_import_thunk_count != 1u)
        return 0;

    saved_thunk = application.sysv_entry_import_thunks[0].thunk.entry_point;
    if (!xb9_verify_generic_entry_import_slots(&application, saved_thunk) ||
        VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_COMMIT ||
        memory_info.Protect != PAGE_EXECUTE_READ)
        return 0;

    memcpy(&floating_bits, &expected_value.floating, sizeof(floating_bits));
    expected_fingerprint = (uintptr_t)floating_bits ^ expected_value.integer;
    g_mixed_aggregate_return_callback_calls = 0u;
    observed_fingerprint =
        xb9_test_call_sysv_mixed_aggregate_return_entry_win64(saved_thunk);
    if (observed_fingerprint != expected_fingerprint ||
        g_mixed_aggregate_return_callback_calls != 1u)
        return 0;

    if (!xb_macho_release_discovered_application(&application) ||
        application.sysv_entry_import_thunk_count != 0u ||
        application.root_image.allocation != NULL ||
        application.dylibs.image_count != 0u)
        return 0;
    return VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) != 0u &&
           memory_info.State == MEM_FREE;
}


static int test_application_owned_generic_sysv_memory_sret_thunk(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    const xb9_sysv_amd64_type *argument_types[1] = {
        &g_xb9_generic_entry_pointer_type
    };
    xb9_sysv_amd64_classification argument_classifications[1];
    xb9_sysv_amd64_classification return_classification;
    xb9_sysv_amd64_argument_plan argument_plans[1];
    xb9_sysv_amd64_stack_argument_placement stack_placements[1];
    xb9_sysv_amd64_signature_plan signature;
    const xb9_sysv_amd64_win64_value_kind value_kinds[1] = {
        XB9_SYSV_AMD64_WIN64_VALUE_INTEGER
    };
    xb9_sysv_amd64_entry_binding entry_binding;
    xb_macho_runtime_sysv_entry_binding bindings[1];
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    size_t stack_placement_count = 0u, i;
    const uintptr_t seed = (uintptr_t)UINT64_C(0x123456789ABCDEF0);
    xb9_generic_large_sret_value result;
    void *saved_thunk;
    MEMORY_BASIC_INFORMATION memory_info;

    memset(&result, 0, sizeof(result));
    if (xb9_sysv_amd64_classify_type(
            argument_types[0], 0u, &argument_classifications[0]) !=
        XB9_SYSV_AMD64_CLASSIFIER_OK ||
        xb9_sysv_amd64_classify_type(
            &g_xb9_generic_large_sret_type, 0u,
            &return_classification) != XB9_SYSV_AMD64_CLASSIFIER_OK ||
        return_classification.is_memory == 0u ||
        xb9_sysv_amd64_plan_signature(
            argument_classifications, 1u, &return_classification,
            argument_plans, 1u, stack_placements, 1u,
            &stack_placement_count, &signature) !=
        XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK ||
        signature.result.has_hidden_result_pointer == 0u ||
        signature.result.hidden_result_pointer_return_register_is_rax == 0u ||
        signature.hidden_result_pointer_argument_register_index != 0u ||
        argument_plans[0].is_stack != 0u ||
        argument_plans[0].locations[0].bank !=
            XB9_SYSV_AMD64_ARGUMENT_BANK_INTEGER ||
        argument_plans[0].locations[0].register_index != 1u)
        return 0;

    memset(&entry_binding, 0, sizeof(entry_binding));
    entry_binding.target =
        (xb9_sysv_amd64_win64_target)xb9_heterogeneous_large_sret_callback;
    entry_binding.classifications = argument_classifications;
    entry_binding.argument_plans = argument_plans;
    entry_binding.stack_placements = stack_placements;
    entry_binding.stack_placement_count = stack_placement_count;
    entry_binding.signature = &signature;
    entry_binding.return_classification = &return_classification;
    entry_binding.value_kinds = value_kinds;
    entry_binding.argument_count = 1u;
    bindings[0].symbol_name = "_root_symbol";
    bindings[0].binding = &entry_binding;

    memset(&application, 0, sizeof(application));
    if (!build_nested_discovery(
            root_path, provider_path, core_path, host_root))
        return 0;
    status = xb_macho_map_discovered_application_with_sysv_entry_bindings(
        &g_discovery, bindings, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        application.sysv_entry_import_thunk_count != 1u)
        return 0;

    saved_thunk = application.sysv_entry_import_thunks[0].thunk.entry_point;
    if (!xb9_verify_generic_entry_import_slots(&application, saved_thunk) ||
        VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_COMMIT ||
        memory_info.Protect != PAGE_EXECUTE_READ)
        return 0;

    g_large_sret_callback_calls = 0u;
    if (xb9_test_call_sysv_large_aggregate_return_entry_win64(
            saved_thunk, seed, &result) != (uintptr_t)&result ||
        g_large_sret_callback_calls != 1u)
        return 0;
    for (i = 0u; i < 5u; ++i) {
        const uint64_t expected = (uint64_t)seed +
            (uint64_t)(i + 1u) * UINT64_C(0x0102030405060708);
        if (result.words[i] != expected) return 0;
    }

    if (!xb_macho_release_discovered_application(&application) ||
        application.sysv_entry_import_thunk_count != 0u ||
        application.root_image.allocation != NULL ||
        application.dylibs.image_count != 0u)
        return 0;
    return VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) != 0u &&
           memory_info.State == MEM_FREE;
}


static int test_application_owned_generic_sysv_integer_pair_return_thunk(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    xb9_sysv_amd64_classification return_classification;
    xb9_sysv_amd64_signature_plan signature;
    xb_macho_runtime_sysv_entry_binding bindings[1];
    xb9_sysv_amd64_entry_binding entry_binding;
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    size_t stack_placement_count = 0u;
    uintptr_t expected, observed;
    void *saved_thunk;
    MEMORY_BASIC_INFORMATION memory_info;

    if (xb9_sysv_amd64_classify_type(
            &g_xb9_generic_integer_pair_type, 0u,
            &return_classification) != XB9_SYSV_AMD64_CLASSIFIER_OK ||
        return_classification.is_memory != 0u ||
        return_classification.eightbyte_count != 2u ||
        return_classification.eightbytes[0] !=
            XB9_SYSV_AMD64_CLASS_INTEGER ||
        return_classification.eightbytes[1] !=
            XB9_SYSV_AMD64_CLASS_INTEGER ||
        xb9_sysv_amd64_plan_signature(
            NULL, 0u, &return_classification,
            NULL, 0u, NULL, 0u, &stack_placement_count, &signature) !=
        XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK ||
        signature.result.locations[0].kind !=
            XB9_SYSV_AMD64_RETURN_LOCATION_REGISTER ||
        signature.result.locations[0].bank !=
            XB9_SYSV_AMD64_RETURN_BANK_INTEGER ||
        signature.result.locations[0].register_index != 0u ||
        signature.result.locations[1].kind !=
            XB9_SYSV_AMD64_RETURN_LOCATION_REGISTER ||
        signature.result.locations[1].bank !=
            XB9_SYSV_AMD64_RETURN_BANK_INTEGER ||
        signature.result.locations[1].register_index != 1u)
        return 0;

    memset(&entry_binding, 0, sizeof(entry_binding));
    entry_binding.target =
        (xb9_sysv_amd64_win64_target)
            xb9_heterogeneous_integer_pair_return_callback;
    entry_binding.signature = &signature;
    entry_binding.return_classification = &return_classification;
    bindings[0].symbol_name = "_root_symbol";
    bindings[0].binding = &entry_binding;

    memset(&application, 0, sizeof(application));
    if (!build_nested_discovery(
            root_path, provider_path, core_path, host_root))
        return 0;
    status = xb_macho_map_discovered_application_with_sysv_entry_bindings(
        &g_discovery, bindings, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        application.sysv_entry_import_thunk_count != 1u)
        return 0;

    saved_thunk = application.sysv_entry_import_thunks[0].thunk.entry_point;
    if (!xb9_verify_generic_entry_import_slots(&application, saved_thunk) ||
        VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_COMMIT ||
        memory_info.Protect != PAGE_EXECUTE_READ)
        return 0;

    expected = (uintptr_t)UINT64_C(0x1029384756ABCDEF) ^
               (uintptr_t)UINT64_C(0xFEDCBA6547382910);
    g_integer_pair_return_callback_calls = 0u;
    observed = xb9_test_call_sysv_integer_pair_return_entry_win64(saved_thunk);
    if (observed != expected ||
        g_integer_pair_return_callback_calls != 1u)
        return 0;

    if (!xb_macho_release_discovered_application(&application) ||
        application.sysv_entry_import_thunk_count != 0u ||
        application.root_image.allocation != NULL ||
        application.dylibs.image_count != 0u)
        return 0;
    return VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) != 0u &&
           memory_info.State == MEM_FREE;
}


static int test_application_owned_generic_sysv_sse_pair_return_thunk(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    xb9_sysv_amd64_classification return_classification;
    xb9_sysv_amd64_signature_plan signature;
    xb_macho_runtime_sysv_entry_binding bindings[1];
    xb9_sysv_amd64_entry_binding entry_binding;
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    size_t stack_placement_count = 0u;
    uint64_t first_bits = 0u, second_bits = 0u;
    uintptr_t expected, observed;
    void *saved_thunk;
    MEMORY_BASIC_INFORMATION memory_info;
    const double first = 3.125, second = -12.5;

    if (xb9_sysv_amd64_classify_type(
            &g_xb9_generic_sse_pair_type, 0u,
            &return_classification) != XB9_SYSV_AMD64_CLASSIFIER_OK ||
        return_classification.is_memory != 0u ||
        return_classification.eightbyte_count != 2u ||
        return_classification.eightbytes[0] != XB9_SYSV_AMD64_CLASS_SSE ||
        return_classification.eightbytes[1] != XB9_SYSV_AMD64_CLASS_SSE ||
        xb9_sysv_amd64_plan_signature(
            NULL, 0u, &return_classification,
            NULL, 0u, NULL, 0u, &stack_placement_count, &signature) !=
        XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK ||
        signature.result.locations[0].kind !=
            XB9_SYSV_AMD64_RETURN_LOCATION_REGISTER ||
        signature.result.locations[0].bank !=
            XB9_SYSV_AMD64_RETURN_BANK_SSE ||
        signature.result.locations[0].register_index != 0u ||
        signature.result.locations[1].kind !=
            XB9_SYSV_AMD64_RETURN_LOCATION_REGISTER ||
        signature.result.locations[1].bank !=
            XB9_SYSV_AMD64_RETURN_BANK_SSE ||
        signature.result.locations[1].register_index != 1u)
        return 0;

    memset(&entry_binding, 0, sizeof(entry_binding));
    entry_binding.target =
        (xb9_sysv_amd64_win64_target)
            xb9_heterogeneous_sse_pair_return_callback;
    entry_binding.signature = &signature;
    entry_binding.return_classification = &return_classification;
    bindings[0].symbol_name = "_root_symbol";
    bindings[0].binding = &entry_binding;

    memset(&application, 0, sizeof(application));
    if (!build_nested_discovery(
            root_path, provider_path, core_path, host_root))
        return 0;
    status = xb_macho_map_discovered_application_with_sysv_entry_bindings(
        &g_discovery, bindings, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        application.sysv_entry_import_thunk_count != 1u)
        return 0;

    saved_thunk = application.sysv_entry_import_thunks[0].thunk.entry_point;
    if (!xb9_verify_generic_entry_import_slots(&application, saved_thunk) ||
        VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_COMMIT ||
        memory_info.Protect != PAGE_EXECUTE_READ)
        return 0;

    memcpy(&first_bits, &first, sizeof(first_bits));
    memcpy(&second_bits, &second, sizeof(second_bits));
    expected = (uintptr_t)first_bits ^ (uintptr_t)second_bits;
    g_sse_pair_return_callback_calls = 0u;
    observed = xb9_test_call_sysv_sse_pair_return_entry_win64(saved_thunk);
    if (observed != expected ||
        g_sse_pair_return_callback_calls != 1u)
        return 0;

    if (!xb_macho_release_discovered_application(&application) ||
        application.sysv_entry_import_thunk_count != 0u ||
        application.root_image.allocation != NULL ||
        application.dylibs.image_count != 0u)
        return 0;
    return VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) != 0u &&
           memory_info.State == MEM_FREE;
}


static int test_application_owned_generic_sysv_integer_sse_return_thunk(
    const char *root_path,
    const char *provider_path,
    const char *core_path,
    const char *host_root) {
    xb9_sysv_amd64_classification return_classification;
    xb9_sysv_amd64_signature_plan signature;
    xb_macho_runtime_sysv_entry_binding bindings[1];
    xb9_sysv_amd64_entry_binding entry_binding;
    xb_macho_runtime_application_result application;
    xb_macho_runtime_application_diagnostic diagnostic;
    xb_macho_runtime_application_status status;
    size_t stack_placement_count = 0u;
    uint64_t floating_bits = 0u;
    const uintptr_t integer_value =
        (uintptr_t)UINT64_C(0xA1B2C3D4E5F60718);
    const double floating_value = 19.75;
    uintptr_t expected, observed;
    void *saved_thunk;
    MEMORY_BASIC_INFORMATION memory_info;

    if (xb9_sysv_amd64_classify_type(
            &g_xb9_generic_integer_sse_type, 0u,
            &return_classification) != XB9_SYSV_AMD64_CLASSIFIER_OK ||
        return_classification.is_memory != 0u ||
        return_classification.eightbyte_count != 2u ||
        return_classification.eightbytes[0] != XB9_SYSV_AMD64_CLASS_INTEGER ||
        return_classification.eightbytes[1] != XB9_SYSV_AMD64_CLASS_SSE ||
        xb9_sysv_amd64_plan_signature(
            NULL, 0u, &return_classification,
            NULL, 0u, NULL, 0u, &stack_placement_count, &signature) !=
        XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK ||
        signature.result.locations[0].kind !=
            XB9_SYSV_AMD64_RETURN_LOCATION_REGISTER ||
        signature.result.locations[0].bank !=
            XB9_SYSV_AMD64_RETURN_BANK_INTEGER ||
        signature.result.locations[0].register_index != 0u ||
        signature.result.locations[1].kind !=
            XB9_SYSV_AMD64_RETURN_LOCATION_REGISTER ||
        signature.result.locations[1].bank !=
            XB9_SYSV_AMD64_RETURN_BANK_SSE ||
        signature.result.locations[1].register_index != 0u)
        return 0;

    memset(&entry_binding, 0, sizeof(entry_binding));
    entry_binding.target =
        (xb9_sysv_amd64_win64_target)
            xb9_heterogeneous_integer_sse_return_callback;
    entry_binding.signature = &signature;
    entry_binding.return_classification = &return_classification;
    bindings[0].symbol_name = "_root_symbol";
    bindings[0].binding = &entry_binding;

    memset(&application, 0, sizeof(application));
    if (!build_nested_discovery(
            root_path, provider_path, core_path, host_root))
        return 0;
    status = xb_macho_map_discovered_application_with_sysv_entry_bindings(
        &g_discovery, bindings, 1u, &application, &diagnostic);
    if (status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        diagnostic.status != XB_MACHO_RUNTIME_APPLICATION_OK ||
        application.sysv_entry_import_thunk_count != 1u)
        return 0;

    saved_thunk = application.sysv_entry_import_thunks[0].thunk.entry_point;
    if (!xb9_verify_generic_entry_import_slots(&application, saved_thunk) ||
        VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) == 0u ||
        memory_info.State != MEM_COMMIT ||
        memory_info.Protect != PAGE_EXECUTE_READ)
        return 0;

    memcpy(&floating_bits, &floating_value, sizeof(floating_bits));
    expected = integer_value ^ (uintptr_t)floating_bits;
    g_integer_sse_return_callback_calls = 0u;
    observed = xb9_test_call_sysv_integer_sse_return_entry_win64(saved_thunk);
    if (observed != expected ||
        g_integer_sse_return_callback_calls != 1u)
        return 0;

    if (!xb_macho_release_discovered_application(&application) ||
        application.sysv_entry_import_thunk_count != 0u ||
        application.root_image.allocation != NULL ||
        application.dylibs.image_count != 0u)
        return 0;
    return VirtualQuery(saved_thunk, &memory_info, sizeof(memory_info)) != 0u &&
           memory_info.State == MEM_FREE;
}

int main(int argc, char **argv) {
    char root_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];
    char provider_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];
    char core_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];

    if (argc != 2) return 10;
    if (!append_host_path(
            root_path, sizeof(root_path), argv[1],
            "Contents\\MacOS\\App") ||
        !append_host_path(
            provider_path, sizeof(provider_path), argv[1],
            "Contents\\Frameworks\\libRootProvider.dylib") ||
        !append_host_path(
            core_path, sizeof(core_path), argv[1],
            "Contents\\Frameworks\\libRootCore.dylib"))
        return 11;

    if (!build_discovery(root_path, provider_path, argv[1])) return 12;
    if (!test_root_metadata_revalidation(root_path, provider_path)) return 1;
    if (!test_root_entry_range_rejected(root_path, provider_path)) return 2;
    if (!test_root_bind_missing_export(root_path, provider_path)) return 4;
    if (!test_root_chained_bind_missing_export(
            root_path, provider_path))
        return 5;
    if (!test_duplicate_import_bridge_registry_rejected()) return 6;
    if (!test_application_mapping_and_entry(root_path, provider_path)) return 3;
    if (!test_application_import_bridge_override(
            root_path, provider_path))
        return 7;
    if (!test_application_owned_dynamic_ext80_thunks(
            root_path, provider_path, core_path, argv[1]))
        return 8;
    if (!test_application_owned_pointer_unary_thunks(
            root_path, provider_path, core_path, argv[1]))
        return 9;
    if (!test_application_owned_heterogeneous_thunks(
            root_path, provider_path, core_path, argv[1]))
        return 12;
    if (!test_application_owned_pointer_double_pointer_thunks(
            root_path, provider_path, core_path, argv[1]))
        return 13;
    if (!test_application_owned_mixed_aggregate_thunks(
            root_path, provider_path, core_path, argv[1]))
        return 14;
    if (!test_application_owned_mixed_aggregate_return_thunks(
            root_path, provider_path, core_path, argv[1]))
        return 15;
    if (!test_application_owned_mixed_aggregate_roundtrip_thunks(
            root_path, provider_path, core_path, argv[1]))
        return 16;
    if (!test_application_owned_generic_sysv_entry_thunks(
            root_path, provider_path, core_path, argv[1]))
        return 17;
    if (!test_application_owned_generic_sysv_mixed_register_thunks(
            root_path, provider_path, core_path, argv[1]))
        return 18;
    if (!test_application_owned_generic_sysv_mixed_aggregate_thunks(
            root_path, provider_path, core_path, argv[1]))
        return 19;
    if (!test_application_owned_generic_sysv_septenary_stack_thunk(
            root_path, provider_path, core_path, argv[1]))
        return 20;
    if (!test_application_owned_generic_sysv_mixed_aggregate_return_thunk(
            root_path, provider_path, core_path, argv[1]))
        return 21;
    if (!test_application_owned_generic_sysv_memory_sret_thunk(
            root_path, provider_path, core_path, argv[1]))
        return 22;
    if (!test_application_owned_generic_sysv_integer_pair_return_thunk(
            root_path, provider_path, core_path, argv[1]))
        return 23;
    if (!test_application_owned_generic_sysv_sse_pair_return_thunk(
            root_path, provider_path, core_path, argv[1]))
        return 24;
    if (!test_application_owned_generic_sysv_integer_sse_return_thunk(
            root_path, provider_path, core_path, argv[1]))
        return 25;

    puts("XB9_81_ROOT_IMPORT_BRIDGE_OK");
    puts("XB9_84_APPLICATION_OWNED_EXT80_THUNKS_OK");
    puts("XB9_84_ROOT_IMPORTS_USE_OWNED_THUNK_OK");
    puts("XB9_84_THUNK_RELEASE_FOLLOWS_IMAGE_UNMAP_OK");
    puts("XB9_86_APPLICATION_OWNED_THUNK_USED_BY_DEPENDENCY_IMPORT_OK");
    puts("XB9_86_THUNK_RELEASE_FOLLOWS_ALL_IMAGE_UNMAP_OK");
    puts("XB9_88_POINTER_UNARY_THUNK_OWNED_BY_APPLICATION_OK");
    puts("XB9_88_POINTER_UNARY_THUNK_RELEASE_FOLLOWS_ALL_IMAGE_UNMAP_OK");
    puts("XB9_91_HETEROGENEOUS_CALLBACK_BINDINGS_OK");
    puts("XB9_91_MIXED_SIGNATURE_THUNK_OWNERSHIP_OK");
    puts("XB9_91_MIXED_THUNK_RELEASE_AFTER_ALL_IMAGE_UNMAP_OK");
    puts("XB9_93_SEPTENARY_SIGNATURE_ACCEPTED_BY_IMPORT_REGISTRY_OK");
    puts("XB9_93_ROOT_CLASSIC_CHAINED_AND_PROVIDER_BINDS_USE_OWNED_SEPTENARY_THUNK_OK");
    puts("XB9_93_SEPTENARY_THUNK_RELEASE_AFTER_ALL_IMAGE_UNMAP_OK");
    puts("XB9_94_MIXED_INTEGER_SSE_CALLBACK_SIGNATURE_OK");
    puts("XB9_94_SYSV_RDI_XMM0_RSI_TO_WIN64_RCX_XMM1_R8_OK");
    puts("XB9_94_MIXED_FP_THUNK_RELEASE_AFTER_ALL_IMAGE_UNMAP_OK");
    puts("XB9_95_MIXED_AGGREGATE_IMPORT_SIGNATURE_OK");
    puts("XB9_95_ROOT_CLASSIC_CHAINED_PROVIDER_BINDS_SHARE_AGGREGATE_THUNK_OK");
    puts("XB9_95_AGGREGATE_THUNK_RELEASE_AFTER_ALL_IMAGE_UNMAP_OK");
    puts("XB9_96_MIXED_AGGREGATE_RETURN_IMPORT_SIGNATURE_OK");
    puts("XB9_96_ROOT_CLASSIC_CHAINED_PROVIDER_BINDS_SHARE_RETURN_THUNK_OK");
    puts("XB9_96_RETURN_THUNK_RELEASE_AFTER_ALL_IMAGE_UNMAP_OK");
    puts("XB9_97_MIXED_AGGREGATE_ROUNDTRIP_IMPORT_SIGNATURE_OK");
    puts("XB9_97_ROOT_CLASSIC_CHAINED_PROVIDER_BINDS_SHARE_ROUNDTRIP_THUNK_OK");
    puts("XB9_97_ROUNDTRIP_THUNK_RELEASE_AFTER_ALL_IMAGE_UNMAP_OK");
    puts("XB9_106_GENERIC_SYSV_ENTRY_THUNK_OWNED_BY_APPLICATION_OK");
    puts("XB9_106_ROOT_CLASSIC_CHAINED_AND_PROVIDER_IMPORTS_USE_GENERIC_THUNK_OK");
    puts("XB9_106_GENERIC_THUNK_RELEASE_FOLLOWS_ALL_IMAGE_UNMAP_OK");
    puts("XB9_107_GENERIC_MIXED_INTEGER_SSE_IMPORT_THUNK_OK");
    puts("XB9_107_GENERIC_MIXED_INTEGER_SSE_REGISTERS_TRANSLATED_OK");
    puts("XB9_107_GENERIC_MIXED_AGGREGATE_IMPORT_THUNK_OK");
    puts("XB9_107_GENERIC_MIXED_AGGREGATE_PASSED_BY_REFERENCE_OK");
    puts("XB9_107_GENERIC_HETEROGENEOUS_THUNKS_RELEASE_AFTER_UNMAP_OK");
    puts("XB9_108_GENERIC_SYSV_SEVENTH_ARGUMENT_CAPTURED_FROM_STACK_OK");
    puts("XB9_108_GENERIC_WIN64_OUTGOING_STACK_ARGUMENT_DISPATCHED_OK");
    puts("XB9_108_GENERIC_SEVENTH_ARGUMENT_THUNK_RELEASE_AFTER_UNMAP_OK");
    puts("XB9_109_GENERIC_MIXED_AGGREGATE_RETURN_THUNK_OK");
    puts("XB9_109_WIN64_HIDDEN_RESULT_TO_SYSV_XMM0_RAX_OK");
    puts("XB9_109_GENERIC_AGGREGATE_RETURN_RELEASE_AFTER_UNMAP_OK");
    puts("XB9_110_GENERIC_SYSV_MEMORY_SRET_THUNK_OK");
    puts("XB9_110_SYSV_RDI_SRET_TO_WIN64_RCX_BUFFER_AND_BACK_OK");
    puts("XB9_110_GENERIC_LARGE_SRET_ARGUMENT_REGISTER_SHIFTS_OK");
    puts("XB9_110_GENERIC_MEMORY_SRET_RELEASE_AFTER_UNMAP_OK");
    puts("XB9_111_GENERIC_INTEGER_PAIR_RETURN_THUNK_OK");
    puts("XB9_111_SYSV_RAX_RDX_FROM_WIN64_HIDDEN_RESULT_BUFFER_OK");
    puts("XB9_111_GENERIC_INTEGER_PAIR_RETURN_RELEASE_AFTER_UNMAP_OK");
    puts("XB9_112_GENERIC_SSE_PAIR_RETURN_THUNK_OK");
    puts("XB9_112_SYSV_XMM0_XMM1_FROM_WIN64_HIDDEN_RESULT_BUFFER_OK");
    puts("XB9_112_GENERIC_SSE_PAIR_RETURN_RELEASE_AFTER_UNMAP_OK");
    puts("XB9_113_GENERIC_INTEGER_SSE_RETURN_THUNK_OK");
    puts("XB9_113_SYSV_RAX_XMM0_FROM_WIN64_HIDDEN_RESULT_BUFFER_OK");
    puts("XB9_113_GENERIC_INTEGER_SSE_RETURN_RELEASE_AFTER_UNMAP_OK");
    puts("XB9_71_ROOT_CLASSIC_IMPORT_BIND_OK");
    return 0;
}
