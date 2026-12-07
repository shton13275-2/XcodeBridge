#ifndef XCODEBRIDGE_MACHO_RUNTIME_DEPENDENCY_DISCOVERY_H
#define XCODEBRIDGE_MACHO_RUNTIME_DEPENDENCY_DISCOVERY_H

#include <stddef.h>
#include <stdint.h>

#include "macho_dependency_graph.h"
#include "macho_dylib_file_resolver.h"
#include "macho_file_reader.h"
#include "macho_path_namespace.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES 32u
#define XB_MACHO_RUNTIME_DISCOVERY_MAX_EDGES 256u
#define XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY XB_MACHO_PATH_CAPACITY
#define XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE UINT32_MAX

typedef enum xb_macho_runtime_dependency_state {
    XB_MACHO_RUNTIME_DEPENDENCY_RESOLVED = 0,
    XB_MACHO_RUNTIME_DEPENDENCY_MISSING_WEAK,
    XB_MACHO_RUNTIME_DEPENDENCY_DEFERRED_LAZY
} xb_macho_runtime_dependency_state;

typedef enum xb_macho_runtime_discovery_status {
    XB_MACHO_RUNTIME_DISCOVERY_OK = 0,
    XB_MACHO_RUNTIME_DISCOVERY_INVALID_ARGUMENT,
    XB_MACHO_RUNTIME_DISCOVERY_CAPACITY_EXCEEDED,
    XB_MACHO_RUNTIME_DISCOVERY_ROOT_METADATA_FAILED,
    XB_MACHO_RUNTIME_DISCOVERY_IMAGE_METADATA_FAILED,
    XB_MACHO_RUNTIME_DISCOVERY_MISSING_IMAGE_ID,
    XB_MACHO_RUNTIME_DISCOVERY_DUPLICATE_IMAGE_ID,
    XB_MACHO_RUNTIME_DISCOVERY_PATH_CANDIDATES_FAILED,
    XB_MACHO_RUNTIME_DISCOVERY_PATH_TRAVERSAL,
    XB_MACHO_RUNTIME_DISCOVERY_NAMESPACE_FAILED,
    XB_MACHO_RUNTIME_DISCOVERY_FILE_PROBE_FAILED,
    XB_MACHO_RUNTIME_DISCOVERY_DEPENDENCY_NOT_FOUND,
    XB_MACHO_RUNTIME_DISCOVERY_GRAPH_FAILED
} xb_macho_runtime_discovery_status;

typedef struct xb_macho_runtime_discovery_options {
    /* POSIX path used for Mach-O token expansion; it must be absolute. */
    const char *root_macho_path;
    /* UTF-8 host path to the already-selected root file. */
    const char *root_host_path;
    /* Optional POSIX executable path; defaults to root_macho_path. */
    const char *executable_macho_path;
    uint32_t requested_cpu_type;
    const xb_macho_path_mapping *path_mappings;
    size_t path_mapping_count;
    /* Receives translated host paths. NULL selects xb_macho_windows_file_probe. */
    xb_macho_file_probe_fn file_probe;
    void *file_probe_context;
} xb_macho_runtime_discovery_options;

typedef struct xb_macho_runtime_discovered_dependency {
    char install_name[XB_DYLIB_METADATA_NAME_CAPACITY];
    uint32_t load_command;
    uint32_t resolved_image_index;
    xb_macho_runtime_dependency_state state;
} xb_macho_runtime_discovered_dependency;

typedef struct xb_macho_runtime_discovered_image {
    char macho_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];
    char host_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];
    char install_name[XB_DYLIB_METADATA_NAME_CAPACITY];
    uint32_t cpu_type;
    uint8_t is_root;
    uint64_t selected_slice_offset;
    uint64_t selected_slice_size;
    size_t dependency_count;
    xb_macho_runtime_discovered_dependency
        dependencies[XB_DYLIB_METADATA_MAX_DEPENDENCIES];
    size_t runpath_count;
    char runpaths[XB_DYLIB_METADATA_MAX_RPATHS]
                 [XB_DYLIB_METADATA_NAME_CAPACITY];
} xb_macho_runtime_discovered_image;

typedef struct xb_macho_runtime_discovery_result {
    size_t image_count;
    size_t edge_count;
    size_t order_count;
    size_t missing_weak_dependency_count;
    size_t deferred_lazy_dependency_count;
    xb_macho_runtime_discovered_image
        images[XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES];
    xb_dyld_graph_edge edges[XB_MACHO_RUNTIME_DISCOVERY_MAX_EDGES];
    uint32_t dependency_order[XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES];
} xb_macho_runtime_discovery_result;

typedef struct xb_macho_runtime_discovery_diagnostic {
    xb_macho_runtime_discovery_status status;
    uint32_t failed_image_index;
    uint32_t failed_dependency_index;
    xb_macho_file_reader_status file_reader_status;
    xb_macho_path_status path_status;
    xb_macho_namespace_status namespace_status;
    xb_macho_file_resolver_status file_resolver_status;
    xb_dyld_graph_status graph_status;
} xb_macho_runtime_discovery_diagnostic;

/*
 * Recursively discover the dependency closure starting at one explicit root.
 *
 * The root file is read from root_host_path. Its dependencies are expanded
 * using its LC_RPATH entries, @loader_path, and @executable_path. Each
 * candidate is normalized, translated through path_mappings, and probed in
 * search order. Newly found files are read and scanned recursively.
 *
 * LC_LOAD_WEAK_DYLIB targets that are not present are recorded as optional
 * missing dependencies. LC_LAZY_LOAD_DYLIB records are retained as deferred
 * and are not traversed during this eager closure pass. Other recognized
 * dependency commands must resolve to a file.
 *
 * The result is staged and copied only after the complete graph is valid.
 * Cycles, duplicate image IDs, missing required dependencies, path traversal,
 * namespace failures, and unreadable files fail closed.
 *
 * This performs bounded file discovery and metadata analysis only. It does
 * not map guest memory, apply fixups, resolve symbols, run initializers, or
 * execute Mach-O code.
 */
xb_macho_runtime_discovery_status xb_macho_discover_runtime_dependencies(
    const xb_macho_runtime_discovery_options *options,
    xb_macho_runtime_discovery_result *out_result,
    xb_macho_runtime_discovery_diagnostic *diagnostic);

const char *xb_macho_runtime_discovery_status_name(
    xb_macho_runtime_discovery_status status);

#ifdef __cplusplus
}
#endif

#endif
