#ifndef XCODEBRIDGE_MACHO_DEPENDENCY_GRAPH_H
#define XCODEBRIDGE_MACHO_DEPENDENCY_GRAPH_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XB_DYLD_GRAPH_MAX_IMAGES 32u
#define XB_DYLD_GRAPH_MAX_EDGES 256u
#define XB_DYLD_GRAPH_NAME_CAPACITY 256u

typedef enum xb_dyld_graph_status {
    XB_DYLD_GRAPH_OK = 0,
    XB_DYLD_GRAPH_INVALID_ARGUMENT,
    XB_DYLD_GRAPH_MALFORMED,
    XB_DYLD_GRAPH_DUPLICATE_IMAGE,
    XB_DYLD_GRAPH_DUPLICATE_EDGE,
    XB_DYLD_GRAPH_CYCLE,
    XB_DYLD_GRAPH_CAPACITY_EXCEEDED
} xb_dyld_graph_status;

typedef struct xb_dyld_graph_image {
    char install_name[XB_DYLD_GRAPH_NAME_CAPACITY];
} xb_dyld_graph_image;

typedef struct xb_dyld_graph_edge {
    uint32_t dependent_index;
    uint32_t dependency_index;
} xb_dyld_graph_edge;

/*
 * Plans dependency-first initialization order for caller-inventoried images.
 * Each edge means dependent_index requires dependency_index.
 *
 * The function does not locate or load files, resolve symbols, map memory,
 * run initializers, or emulate dyld. The caller must first map each parsed
 * install name to an image index. Input order breaks ties deterministically.
 *
 * On failure, *order_count is zero and the order array is not modified.
 */
xb_dyld_graph_status xb_dyld_plan_initialization_order(
    const xb_dyld_graph_image *images,
    size_t image_count,
    const xb_dyld_graph_edge *edges,
    size_t edge_count,
    uint32_t *order,
    size_t order_capacity,
    size_t *order_count);

const char *xb_dyld_graph_status_name(xb_dyld_graph_status status);

#ifdef __cplusplus
}
#endif

#endif
