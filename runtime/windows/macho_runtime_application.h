#ifndef XCODEBRIDGE_MACHO_RUNTIME_APPLICATION_H
#define XCODEBRIDGE_MACHO_RUNTIME_APPLICATION_H

#include "macho_loader_core.h"
#include "macho_runtime_dependency_mapping.h"
#include "macho_runtime_root_binding.h"
#include "long_double_thunk_manager.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum xb_macho_runtime_application_status {
    XB_MACHO_RUNTIME_APPLICATION_OK = 0,
    XB_MACHO_RUNTIME_APPLICATION_INVALID_ARGUMENT,
    XB_MACHO_RUNTIME_APPLICATION_MALFORMED_DISCOVERY,
    XB_MACHO_RUNTIME_APPLICATION_UNSUPPORTED_ARCHITECTURE,
    XB_MACHO_RUNTIME_APPLICATION_ROOT_FILE_READ_FAILED,
    XB_MACHO_RUNTIME_APPLICATION_ROOT_METADATA_MISMATCH,
    XB_MACHO_RUNTIME_APPLICATION_ROOT_MAPPER_REJECTED,
    XB_MACHO_RUNTIME_APPLICATION_ROOT_BIND_FAILED,
    XB_MACHO_RUNTIME_APPLICATION_DEPENDENCY_MAPPING_FAILED,
    XB_MACHO_RUNTIME_APPLICATION_CLEANUP_PENDING,
    XB_MACHO_RUNTIME_APPLICATION_THUNK_CREATION_FAILED
} xb_macho_runtime_application_status;

/*
 * Owns the root MH_EXECUTE mapping and every successfully mapped dependency
 * dylib. The root is mapped by the bounded MH_EXECUTE loader; non-root images
 * are mapped/bound through the existing dependency transaction.
 */
/* One explicit Win64 implementation for an imported SysV ext80 unary symbol. */
typedef struct xb_macho_runtime_ext80_callback_binding {
    const char *symbol_name;
    xb9_long_double_win64_callback callback;
} xb_macho_runtime_ext80_callback_binding;

/* One explicit Win64 implementation for a SysV uintptr_t(uintptr_t) import. */
typedef struct xb_macho_runtime_pointer_unary_callback_binding {
    const char *symbol_name;
    xb9_sysv_pointer_unary_win64_callback callback;
} xb_macho_runtime_pointer_unary_callback_binding;

/* One explicit callback binding for any currently supported bridge prototype. */
typedef union xb_macho_runtime_callback_target {
    xb9_long_double_win64_callback ext80_unary;
    xb9_sysv_pointer_unary_win64_callback pointer_unary;
    xb9_sysv_pointer_binary_win64_callback pointer_binary;
    xb9_sysv_pointer_quad_win64_callback pointer_quad;
    xb9_sysv_pointer_septenary_win64_callback pointer_septenary;
    xb9_sysv_pointer_double_pointer_win64_callback pointer_double_pointer;
    xb9_sysv_mixed_aggregate_win64_callback mixed_aggregate;
    xb9_sysv_mixed_aggregate_return_win64_callback mixed_aggregate_return;
    xb9_sysv_mixed_aggregate_roundtrip_win64_callback mixed_aggregate_roundtrip;
} xb_macho_runtime_callback_target;

typedef struct xb_macho_runtime_callback_binding {
    const char *symbol_name;
    xb_macho_import_bridge_signature signature;
    xb_macho_runtime_callback_target callback;
} xb_macho_runtime_callback_binding;

/* Generic fixed-signature SysV -> Win64 entry metadata. The binding object
 * and every array it references are caller-owned and must remain immutable
 * and alive until the application result is released. */
typedef struct xb_macho_runtime_sysv_entry_binding {
    const char *symbol_name;
    const xb9_sysv_amd64_entry_binding *binding;
} xb_macho_runtime_sysv_entry_binding;

/* Heterogeneous owned thunk record; all manager descriptors share this layout. */
typedef struct xb_macho_runtime_owned_import_thunk {
    xb9_long_double_sysv_ext80_thunk thunk;
    xb_macho_import_bridge_signature signature;
} xb_macho_runtime_owned_import_thunk;

typedef struct xb_macho_runtime_owned_sysv_entry_thunk {
    xb9_sysv_amd64_entry_thunk thunk;
    const xb9_sysv_amd64_entry_binding *binding;
} xb_macho_runtime_owned_sysv_entry_thunk;

/*
 * Owns the root and dependency mappings plus every generated import thunk.
 * This object is move-only by convention: do not copy a live result.
 */
typedef struct xb_macho_runtime_application_result {
    xb_macho_loaded_image root_image;
    xb_macho_runtime_dependency_mapping_result dylibs;
    uint8_t *root_file_bytes;
    size_t root_file_size;
    xb9_long_double_sysv_ext80_thunk
        ext80_import_thunks[XB_MACHO_IMPORT_BRIDGE_MAX_ENTRIES];
    size_t ext80_import_thunk_count;
    xb9_sysv_pointer_unary_thunk
        pointer_unary_import_thunks[XB_MACHO_IMPORT_BRIDGE_MAX_ENTRIES];
    size_t pointer_unary_import_thunk_count;
    xb_macho_runtime_owned_import_thunk
        owned_import_thunks[XB_MACHO_IMPORT_BRIDGE_MAX_ENTRIES];
    size_t owned_import_thunk_count;
    xb_macho_runtime_owned_sysv_entry_thunk
        sysv_entry_import_thunks[XB_MACHO_IMPORT_BRIDGE_MAX_ENTRIES];
    size_t sysv_entry_import_thunk_count;
} xb_macho_runtime_application_result;

typedef struct xb_macho_runtime_application_diagnostic {
    xb_macho_runtime_application_status status;
    xb_macho_file_reader_status file_reader_status;
    xb_dylib_metadata_status metadata_status;
    xb_macho_status root_loader_status;
    xb_macho_root_bind_status root_bind_status;
    xb_macho_runtime_dependency_mapping_status dependency_mapping_status;
    xb9_long_double_thunk_status thunk_status;
} xb_macho_runtime_application_diagnostic;

/*
 * Map one discovered root executable and its dependency closure.
 *
 * The root is validated against the immutable discovery snapshot, then mapped
 * using the bounded x86_64 MH_EXECUTE loader. Only after the root mapping is
 * valid are all discovered non-root dylibs mapped and bound transactionally.
 * The root's LC_MAIN entry is exposed through root_image.entry_address but is
 * NOT invoked here; callers decide whether to enter a controlled fixture.
 *
 * Root images may contain the bounded regular classic pointer-bind stream
 * and the supported x86_64 format-6 chained-fixup subset. Positive import
 * ordinals are resolved against already mapped dependency dylibs after their
 * own rebase/bind transactions complete. Weak/lazy binds, special ordinals,
 * and root self-symbol imports remain unsupported. The immutable root file
 * slice is retained until the application result is released so chained
 * import names can be resolved safely. Dylib load commands and LC_RPATH are
 * validated and compared with the discovery snapshot.
 *
 * The output must be zero-initialized or previously released. On an error
 * with no retained mappings it remains unchanged. Cleanup-pending results
 * retain every mapping whose release must be retried.
 */
xb_macho_runtime_application_status xb_macho_map_discovered_application(
    const xb_macho_runtime_discovery_result *discovery,
    xb_macho_runtime_application_result *out_result,
    xb_macho_runtime_application_diagnostic *diagnostic);

/* Variant that applies exact symbol-specific bridge overrides to both root
 * classic and chained imports. The registry remains caller-owned for the
 * duration of the call. A NULL registry preserves direct binding. */
xb_macho_runtime_application_status
xb_macho_map_discovered_application_with_import_bridges(
    const xb_macho_runtime_discovery_result *discovery,
    const xb_macho_import_bridge_registry *bridge_registry,
    xb_macho_runtime_application_result *out_result,
    xb_macho_runtime_application_diagnostic *diagnostic);

/*
 * Create and own one SysV ext80 -> Win64 binary64 thunk for each supplied
 * symbol binding, then use those addresses for both root classic and chained
 * import binding. On success and cleanup-pending, ownership transfers to
 * out_result. The callback list is explicit because Mach-O imports do not
 * encode function prototypes. The result must later be released with
 * xb_macho_release_discovered_application.
 */
xb_macho_runtime_application_status
xb_macho_map_discovered_application_with_ext80_callbacks(
    const xb_macho_runtime_discovery_result *discovery,
    const xb_macho_runtime_ext80_callback_binding *bindings,
    size_t binding_count,
    xb_macho_runtime_application_result *out_result,
    xb_macho_runtime_application_diagnostic *diagnostic);

/*
 * Create and own one SysV uintptr_t(uintptr_t) -> Win64 callback thunk per
 * supplied symbol and reuse the generated registry entries for root and
 * dependency import binding. Thunk ownership transfers to out_result and is
 * released only after all mapped images have been unmapped.
 */
xb_macho_runtime_application_status
xb_macho_map_discovered_application_with_pointer_unary_callbacks(
    const xb_macho_runtime_discovery_result *discovery,
    const xb_macho_runtime_pointer_unary_callback_binding *bindings,
    size_t binding_count,
    xb_macho_runtime_application_result *out_result,
    xb_macho_runtime_application_diagnostic *diagnostic);

/*
 * Heterogeneous signature API. Each item declares its exact bridge signature
 * and matching callback union member. One generated thunk is owned per entry
 * and shared by root and dependency binds through the same registry. The
 * supported set includes the fixed seven-pointer-argument, mixed scalar and
 * one exact 16-byte mixed aggregate argument, return, and combined
 * argument/return SysV -> Win64 forms.
 */
xb_macho_runtime_application_status
xb_macho_map_discovered_application_with_callbacks(
    const xb_macho_runtime_discovery_result *discovery,
    const xb_macho_runtime_callback_binding *bindings,
    size_t binding_count,
    xb_macho_runtime_application_result *out_result,
    xb_macho_runtime_application_diagnostic *diagnostic);

/*
 * Create one descriptor-driven SysV -> Win64 entry thunk per supplied
 * symbol, then route matching root and dependency imports through the same
 * bridge registry. The entry binding and all metadata it references remain
 * caller-owned and must outlive the returned application result. The result
 * owns the generated code pages and releases them only after every mapped
 * image has been unmapped.
 */
xb_macho_runtime_application_status
xb_macho_map_discovered_application_with_sysv_entry_bindings(
    const xb_macho_runtime_discovery_result *discovery,
    const xb_macho_runtime_sysv_entry_binding *bindings,
    size_t binding_count,
    xb_macho_runtime_application_result *out_result,
    xb_macho_runtime_application_diagnostic *diagnostic);

/* Release the root mapping and all retained dependency mappings. */
int xb_macho_release_discovered_application(
    xb_macho_runtime_application_result *result);

const char *xb_macho_runtime_application_status_name(
    xb_macho_runtime_application_status status);

#ifdef __cplusplus
}
#endif

#endif
