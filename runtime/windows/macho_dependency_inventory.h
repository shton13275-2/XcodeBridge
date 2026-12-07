#ifndef XCODEBRIDGE_MACHO_DEPENDENCY_INVENTORY_H
#define XCODEBRIDGE_MACHO_DEPENDENCY_INVENTORY_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XB_MACHO_INVENTORY_MAX_IMAGES 32u
#define XB_MACHO_INVENTORY_MAX_DEPENDENCIES 32u
#define XB_MACHO_INVENTORY_MAX_EDGES 256u
#define XB_MACHO_INVENTORY_NAME_CAPACITY 256u

typedef enum xb_macho_inventory_status {
    XB_MACHO_INVENTORY_OK = 0,
    XB_MACHO_INVENTORY_INVALID_ARGUMENT,
    XB_MACHO_INVENTORY_MALFORMED,
    XB_MACHO_INVENTORY_DUPLICATE_IMAGE,
    XB_MACHO_INVENTORY_DUPLICATE_DEPENDENCY,
    XB_MACHO_INVENTORY_MISSING_DEPENDENCY,
    XB_MACHO_INVENTORY_SELF_DEPENDENCY,
    XB_MACHO_INVENTORY_CAPACITY_EXCEEDED
} xb_macho_inventory_status;

/*
 * Caller-owned view of one already-inspected image.
 * install_name identifies the image in the inventory. dependencies contains
 * only LC_LOAD_DYLIB records; LC_ID_DYLIB is the image identity, not an edge.
 * This adapter performs exact-name matching only: it does not interpret
 * @rpath/@loader_path tokens, access files, map images, or load dependencies.
 */
typedef struct xb_macho_inventory_image {
    const char *install_name;
    const char *const *dependencies;
    size_t dependency_count;
} xb_macho_inventory_image;

typedef struct xb_macho_inventory_edge {
    uint32_t dependent_index;
    uint32_t dependency_index;
} xb_macho_inventory_edge;

/*
 * Convert parsed dependency names into edges between caller-inventoried
 * images. Each edge means dependent_index requires dependency_index.
 *
 * All validation is completed before the caller's edge array is modified.
 * On failure, *edge_count is zero and edges is unchanged.
 */
xb_macho_inventory_status xb_macho_build_dependency_edges(
    const xb_macho_inventory_image *images,
    size_t image_count,
    xb_macho_inventory_edge *edges,
    size_t edge_capacity,
    size_t *edge_count);

const char *xb_macho_inventory_status_name(xb_macho_inventory_status status);

#ifdef __cplusplus
}
#endif

#endif
