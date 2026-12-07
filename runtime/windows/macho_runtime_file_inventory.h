#ifndef XCODEBRIDGE_MACHO_RUNTIME_FILE_INVENTORY_H
#define XCODEBRIDGE_MACHO_RUNTIME_FILE_INVENTORY_H

#include <stddef.h>
#include <stdint.h>

#include "macho_dependency_graph.h"
#include "macho_dependency_inventory.h"
#include "macho_file_reader.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XB_MACHO_RUNTIME_FILE_MAX_IMAGES XB_MACHO_RUNTIME_MAX_IMAGES
#define XB_MACHO_RUNTIME_FILE_PATH_CAPACITY 512u

typedef enum xb_macho_runtime_file_inventory_status {
    XB_MACHO_RUNTIME_FILE_INVENTORY_OK = 0,
    XB_MACHO_RUNTIME_FILE_INVENTORY_INVALID_ARGUMENT,
    XB_MACHO_RUNTIME_FILE_INVENTORY_CAPACITY_EXCEEDED,
    XB_MACHO_RUNTIME_FILE_INVENTORY_FILE_METADATA_FAILED,
    XB_MACHO_RUNTIME_FILE_INVENTORY_MISSING_IMAGE_ID,
    XB_MACHO_RUNTIME_FILE_INVENTORY_DUPLICATE_IMAGE_ID,
    XB_MACHO_RUNTIME_FILE_INVENTORY_DEPENDENCY_FAILED,
    XB_MACHO_RUNTIME_FILE_INVENTORY_GRAPH_FAILED
} xb_macho_runtime_file_inventory_status;

/*
 * One caller-selected on-disk dylib. Paths must be UTF-8 host paths that the
 * file reader can open. All inputs in one inventory use the same CPU type.
 */
typedef struct xb_macho_runtime_file_input {
    const char *utf8_path;
} xb_macho_runtime_file_input;

/*
 * Immutable metadata retained for one inspected file. Dependency strings
 * exclude LC_ID_DYLIB and preserve the Mach-O load-command spelling.
 */
typedef struct xb_macho_runtime_file_image {
    char file_path[XB_MACHO_RUNTIME_FILE_PATH_CAPACITY];
    uint32_t cpu_type;
    char install_name[XB_DYLIB_METADATA_NAME_CAPACITY];
    uint64_t selected_slice_offset;
    uint64_t selected_slice_size;
    size_t dependency_count;
    char dependencies[XB_DYLIB_METADATA_MAX_DEPENDENCIES]
                     [XB_DYLIB_METADATA_NAME_CAPACITY];
    size_t runpath_count;
    char runpaths[XB_DYLIB_METADATA_MAX_RPATHS]
                 [XB_DYLIB_METADATA_NAME_CAPACITY];
} xb_macho_runtime_file_image;

/*
 * A complete, dependency-first inventory of explicitly supplied files.
 * This stage parses real files on disk but does not resolve missing files,
 * expand @rpath candidates, map memory, apply fixups, or execute code.
 */
typedef struct xb_macho_runtime_file_inventory {
    size_t image_count;
    size_t edge_count;
    size_t order_count;
    xb_macho_runtime_file_image images[XB_MACHO_RUNTIME_FILE_MAX_IMAGES];
    xb_macho_inventory_edge edges[XB_MACHO_INVENTORY_MAX_EDGES];
    uint32_t dependency_order[XB_MACHO_RUNTIME_FILE_MAX_IMAGES];
} xb_macho_runtime_file_inventory;

typedef struct xb_macho_runtime_file_inventory_diagnostic {
    xb_macho_runtime_file_inventory_status status;
    uint32_t failed_image_index;
    xb_macho_file_reader_status file_reader_status;
    xb_macho_inventory_status dependency_status;
    xb_dyld_graph_status graph_status;
} xb_macho_runtime_file_inventory_diagnostic;

/*
 * Read each file's requested architecture slice, extract exactly one
 * LC_ID_DYLIB and its dependency/runpath metadata, then build exact-name
 * dependency edges and a dependency-first order.
 *
 * Every dependency must name exactly one image in the supplied file set.
 * Missing or duplicate image IDs, repeated dependency names, and dependency
 * cycles fail closed. The output inventory is unchanged on every failure.
 * The optional diagnostic reports the failing image and lower-level status.
 *
 * This is an on-disk metadata/preflight stage only. It does not load images.
 */
xb_macho_runtime_file_inventory_status
xb_macho_build_runtime_file_inventory(
    const xb_macho_runtime_file_input *inputs,
    size_t image_count,
    uint32_t requested_cpu_type,
    xb_macho_runtime_file_inventory *out_inventory,
    xb_macho_runtime_file_inventory_diagnostic *diagnostic);

const char *xb_macho_runtime_file_inventory_status_name(
    xb_macho_runtime_file_inventory_status status);

#ifdef __cplusplus
}
#endif

#endif
