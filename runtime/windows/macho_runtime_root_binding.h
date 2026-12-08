#ifndef XCODEBRIDGE_MACHO_RUNTIME_ROOT_BINDING_H
#define XCODEBRIDGE_MACHO_RUNTIME_ROOT_BINDING_H

#include "macho_loader_core.h"
#include "macho_import_bridge.h"
#include "macho_runtime_dependency_mapping.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum xb_macho_root_bind_status {
    XB_MACHO_ROOT_BIND_OK = 0,
    XB_MACHO_ROOT_BIND_INVALID_ARGUMENT,
    XB_MACHO_ROOT_BIND_MALFORMED_IMAGE,
    XB_MACHO_ROOT_BIND_DEPENDENCY_UNAVAILABLE,
    XB_MACHO_ROOT_BIND_SYMBOL_UNRESOLVED,
    XB_MACHO_ROOT_BIND_APPLY_FAILED,
    XB_MACHO_ROOT_BIND_PROTECTION_FAILED,
    XB_MACHO_ROOT_BIND_INVALID_BRIDGE_REGISTRY
} xb_macho_root_bind_status;

/*
 * Resolve and apply the bounded classic pointer-bind intents retained by the
 * root MH_EXECUTE mapper. Positive ordinals select the exact dependency in
 * discovery.images[0].dependencies[ordinal-1]. The dependency must already
 * be mapped and BOUND. All exports and write destinations are resolved and
 * validated before root segment protections are changed.
 */
xb_macho_root_bind_status xb_macho_bind_root_classic_imports(
    const xb_macho_runtime_discovery_result *discovery,
    xb_macho_loaded_image *root_image,
    const xb_macho_runtime_dependency_mapping_result *dylibs);

/* Variant that routes exact registered symbols through guest-ABI bridge
 * entries. A NULL registry preserves the original direct-binding behavior. */
xb_macho_root_bind_status xb_macho_bind_root_classic_imports_with_bridges(
    const xb_macho_runtime_discovery_result *discovery,
    xb_macho_loaded_image *root_image,
    const xb_macho_runtime_dependency_mapping_result *dylibs,
    const xb_macho_import_bridge_registry *bridge_registry);

/*
 * Resolve supported format-6 chained imports for the mapped root executable.
 * Chained rebases are applied by the root loader while writable; this phase
 * applies only binds after the dependency transaction is BOUND.
 */
xb_macho_root_bind_status xb_macho_bind_root_chained_imports(
    const xb_macho_runtime_discovery_result *discovery,
    xb_macho_loaded_image *root_image,
    const uint8_t *root_file_bytes,
    size_t root_file_size,
    const xb_macho_runtime_dependency_mapping_result *dylibs);

xb_macho_root_bind_status xb_macho_bind_root_chained_imports_with_bridges(
    const xb_macho_runtime_discovery_result *discovery,
    xb_macho_loaded_image *root_image,
    const uint8_t *root_file_bytes,
    size_t root_file_size,
    const xb_macho_runtime_dependency_mapping_result *dylibs,
    const xb_macho_import_bridge_registry *bridge_registry);

const char *xb_macho_root_bind_status_name(
    xb_macho_root_bind_status status);

#ifdef __cplusplus
}
#endif

#endif
