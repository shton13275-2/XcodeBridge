#ifndef XCODEBRIDGE_MACHO_IMAGE_LIFECYCLE_H
#define XCODEBRIDGE_MACHO_IMAGE_LIFECYCLE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XB_IMAGE_LIFECYCLE_MAX_IMAGES 32u
#define XB_IMAGE_LIFECYCLE_MAX_EDGES 256u
#define XB_IMAGE_LIFECYCLE_NAME_CAPACITY 256u

typedef enum xb_image_lifecycle_state {
    XB_IMAGE_DISCOVERED = 0,
    XB_IMAGE_VALIDATED = 1,
    XB_IMAGE_MAPPED = 2,
    XB_IMAGE_BOUND = 3,
    XB_IMAGE_INITIALIZED = 4
} xb_image_lifecycle_state;

typedef enum xb_image_lifecycle_status {
    XB_IMAGE_LIFECYCLE_OK = 0,
    XB_IMAGE_LIFECYCLE_INVALID_ARGUMENT,
    XB_IMAGE_LIFECYCLE_MALFORMED,
    XB_IMAGE_LIFECYCLE_DUPLICATE_IMAGE,
    XB_IMAGE_LIFECYCLE_DUPLICATE_DEPENDENCY,
    XB_IMAGE_LIFECYCLE_DEPENDENCY_CYCLE,
    XB_IMAGE_LIFECYCLE_BAD_TRANSITION,
    XB_IMAGE_LIFECYCLE_DEPENDENCY_NOT_READY,
    XB_IMAGE_LIFECYCLE_CAPACITY_EXCEEDED
} xb_image_lifecycle_status;

typedef struct xb_image_lifecycle_record {
    char install_name[XB_IMAGE_LIFECYCLE_NAME_CAPACITY];
    xb_image_lifecycle_state state;
} xb_image_lifecycle_record;

typedef struct xb_image_lifecycle_edge {
    uint32_t dependent_index;
    uint32_t dependency_index;
} xb_image_lifecycle_edge;

/*
 * Caller-owned, fixed-capacity lifecycle ledger. It records state only;
 * it does not perform validation, mapping, binding, or initialization.
 * Dependency edges use the same direction as the XB9-22 graph planner:
 * dependent_index requires dependency_index.
 */
typedef struct xb_image_lifecycle_registry {
    xb_image_lifecycle_record images[XB_IMAGE_LIFECYCLE_MAX_IMAGES];
    xb_image_lifecycle_edge edges[XB_IMAGE_LIFECYCLE_MAX_EDGES];
    size_t image_count;
    size_t edge_count;
} xb_image_lifecycle_registry;

void xb_image_lifecycle_registry_init(xb_image_lifecycle_registry *registry);

xb_image_lifecycle_status xb_image_lifecycle_add_image(
    xb_image_lifecycle_registry *registry,
    const char *install_name,
    uint32_t *image_index);

xb_image_lifecycle_status xb_image_lifecycle_add_dependency(
    xb_image_lifecycle_registry *registry,
    uint32_t dependent_index,
    uint32_t dependency_index);

/*
 * Advances exactly one state at a time. Mapping, binding, and initialization
 * require every direct dependency to have reached at least the requested
 * state. The caller performs the real operation before recording its success.
 */
xb_image_lifecycle_status xb_image_lifecycle_advance(
    xb_image_lifecycle_registry *registry,
    uint32_t image_index,
    xb_image_lifecycle_state next_state);

const char *xb_image_lifecycle_status_name(xb_image_lifecycle_status status);

#ifdef __cplusplus
}
#endif

#endif
