#ifndef XCODEBRIDGE_MACHO_RUNTIME_DEPENDENCY_MAPPING_H
#define XCODEBRIDGE_MACHO_RUNTIME_DEPENDENCY_MAPPING_H

#include <stddef.h>
#include <stdint.h>

#include "macho_dylib_runtime_adapter.h"
#include "macho_import_bridge.h"
#include "macho_runtime_dependency_discovery.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAX_IMAGES \
    (XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES - 1u)
#define XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAX_TOTAL_BYTES \
    (256u * 1024u * 1024u)

typedef enum xb_macho_runtime_dependency_mapping_status {
    XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_OK = 0,
    XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_INVALID_ARGUMENT,
    XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_UNSUPPORTED_ARCHITECTURE,
    XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MALFORMED_DISCOVERY,
    XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_CAPACITY_EXCEEDED,
    XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_FILE_READ_FAILED,
    XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_METADATA_MISMATCH,
    XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAPPER_REJECTED,
    XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_TRANSACTION_FAILED,
    XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_CLEANUP_PENDING
} xb_macho_runtime_dependency_mapping_status;

typedef struct xb_macho_runtime_dependency_mapping_image {
    uint32_t discovery_image_index;
    xb_macho_dylib_runtime_image runtime_image;
} xb_macho_runtime_dependency_mapping_image;

typedef struct xb_macho_runtime_dependency_mapping_result {
    size_t image_count;
    size_t edge_count;
    uint32_t discovery_image_indices
        [XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAX_IMAGES];
    xb_macho_runtime_dependency_mapping_image
        images[XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAX_IMAGES];
    xb_macho_runtime_result transaction;
} xb_macho_runtime_dependency_mapping_result;

typedef struct xb_macho_runtime_dependency_mapping_diagnostic {
    xb_macho_runtime_dependency_mapping_status status;
    uint32_t failed_discovery_image_index;
    uint32_t failed_dependency_index;
    xb_macho_file_reader_status file_reader_status;
    xb_macho_dylib_map_status mapper_status;
    xb_macho_runtime_status transaction_status;
} xb_macho_runtime_dependency_mapping_diagnostic;

/*
 * Load the selected architecture slice for every discovered non-root image,
 * compare its load-command metadata with the discovery snapshot, validate it
 * with the strict Windows MH_DYLIB mapper, and map the complete dylib set
 * through the existing dependency-ordered runtime transaction.
 *
 * The root executable at discovery index 0 is intentionally excluded: it is
 * not an MH_DYLIB and must be handled by the executable loader. Dependencies
 * among non-root images are remapped into the transaction's local indices.
 * An edge from a dylib back to the root is rejected by this dylib-only API.
 *
 * This mapper supports only x86_64, bounded sectionless segments, LC_ID_DYLIB,
 * recognized dependency declarations, LC_RPATH, LC_SYMTAB, bounded classic
 * pointer-rebase streams, regular classic-bind streams, and regular export
 * tries. The runtime adapter applies same-image x86_64
 * DYLD_CHAINED_PTR_64_OFFSET rebases and resolves supported chained imports
 * against the exact dependency selected by each import ordinal. Chained
 * symbols use the shared classic N_SECT / regular Export Trie resolver and
 * pointer writes are staged as a batch before protections are changed.
 * Weak imports, special ordinals, unsupported export terminals, other chained
 * pointer formats, and initializer commands remain unsupported.
 *
 * The total selected-slice memory retained by the result is capped at
 * XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAX_TOTAL_BYTES. On success, the result
 * owns both mappings and immutable source file slices used for export lookup
 * by the root-image bind phase; the release API frees both. On cleanup-pending
 * failure, it retains mappings whose rollback could not be completed so the
 * caller can retry release.
 *
 * The output is unchanged for failures that leave no owned mappings.
 */
xb_macho_runtime_dependency_mapping_status
xb_macho_map_discovered_dylib_images(
    const xb_macho_runtime_discovery_result *discovery,
    xb_macho_runtime_dependency_mapping_result *out_result,
    xb_macho_runtime_dependency_mapping_diagnostic *diagnostic);

/* Variant that applies exact symbol-specific overrides to imports inside
 * dependency dylibs as well as their regular direct exports. A NULL registry
 * preserves direct binding and is equivalent to the original API. */
xb_macho_runtime_dependency_mapping_status
xb_macho_map_discovered_dylib_images_with_import_bridges(
    const xb_macho_runtime_discovery_result *discovery,
    const xb_macho_import_bridge_registry *bridge_registry,
    xb_macho_runtime_dependency_mapping_result *out_result,
    xb_macho_runtime_dependency_mapping_diagnostic *diagnostic);

/* Release every retained mapping. Returns nonzero only when all are released. */
int xb_macho_release_discovered_dylib_images(
    xb_macho_runtime_dependency_mapping_result *result);

const char *xb_macho_runtime_dependency_mapping_status_name(
    xb_macho_runtime_dependency_mapping_status status);

#ifdef __cplusplus
}
#endif

#endif
