#ifndef XCODEBRIDGE_MACHO_RUNTIME_TRANSACTION_H
#define XCODEBRIDGE_MACHO_RUNTIME_TRANSACTION_H

#include <stddef.h>
#include <stdint.h>

#include "macho_dependency_graph.h"
#include "macho_image_lifecycle.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XB_MACHO_RUNTIME_MAX_IMAGES XB_DYLD_GRAPH_MAX_IMAGES
#define XB_MACHO_RUNTIME_MAX_EDGES XB_DYLD_GRAPH_MAX_EDGES
#define XB_MACHO_RUNTIME_NO_IMAGE UINT32_MAX

typedef enum xb_macho_runtime_status {
    XB_MACHO_RUNTIME_OK = 0,
    XB_MACHO_RUNTIME_INVALID_ARGUMENT,
    XB_MACHO_RUNTIME_MALFORMED,
    XB_MACHO_RUNTIME_CAPACITY_EXCEEDED,
    XB_MACHO_RUNTIME_DEPENDENCY_GRAPH_ERROR,
    XB_MACHO_RUNTIME_LIFECYCLE_ERROR,
    XB_MACHO_RUNTIME_VALIDATION_FAILED,
    XB_MACHO_RUNTIME_MAP_FAILED,
    XB_MACHO_RUNTIME_BIND_FAILED,
    XB_MACHO_RUNTIME_ROLLBACK_FAILED
} xb_macho_runtime_status;

typedef enum xb_macho_runtime_stage {
    XB_MACHO_RUNTIME_STAGE_NONE = 0,
    XB_MACHO_RUNTIME_STAGE_INPUT,
    XB_MACHO_RUNTIME_STAGE_GRAPH,
    XB_MACHO_RUNTIME_STAGE_VALIDATE,
    XB_MACHO_RUNTIME_STAGE_MAP,
    XB_MACHO_RUNTIME_STAGE_BIND,
    XB_MACHO_RUNTIME_STAGE_ROLLBACK
} xb_macho_runtime_stage;

typedef struct xb_macho_runtime_image_spec {
    const char *install_name;
    void *user_context;
} xb_macho_runtime_image_spec;

typedef enum xb_macho_runtime_map_outcome {
    /* Mapping failed and the callback owns no resource. */
    XB_MACHO_RUNTIME_MAP_NO_RESOURCE = 0,
    /* Mapping completed; a non-null handle transfers to the coordinator. */
    XB_MACHO_RUNTIME_MAP_COMPLETE = 1,
    /* Mapping failed after acquiring a resource; return its handle for rollback. */
    XB_MACHO_RUNTIME_MAP_PARTIAL = 2
} xb_macho_runtime_map_outcome;

/*
 * Callback contract:
 * - validate must be read-only and must not acquire guest-image resources.
 * - map returns one of xb_macho_runtime_map_outcome values.
 *   COMPLETE requires a non-null handle and transfers full mapping ownership.
 *   PARTIAL requires a non-null handle and transfers ownership of resources
 *   acquired before mapping failed; the coordinator immediately rolls this
 *   handle back together with prior complete mappings.
 *   NO_RESOURCE requires a null handle and indicates no resource to release.
 *   Any non-null handle returned with a non-COMPLETE outcome is conservatively
 *   treated as a partial resource and passed to unmap.
 * - bind may modify only the mapping represented by image_handle. A bind
 *   failure causes all successfully mapped images to be passed to unmap.
 * - unmap must release the mapping represented by image_handle and return
 *   nonzero only when ownership has been released.
 * - Callbacks run synchronously and serially on the calling thread.
 */
typedef struct xb_macho_runtime_ops {
    int (*validate)(
        void *operation_context,
        uint32_t image_index,
        const xb_macho_runtime_image_spec *image);
    int (*map)(
        void *operation_context,
        uint32_t image_index,
        const xb_macho_runtime_image_spec *image,
        void **image_handle);
    int (*bind)(
        void *operation_context,
        uint32_t image_index,
        const xb_macho_runtime_image_spec *image,
        void *image_handle);
    int (*unmap)(
        void *operation_context,
        uint32_t image_index,
        const xb_macho_runtime_image_spec *image,
        void *image_handle);
} xb_macho_runtime_ops;

typedef struct xb_macho_runtime_image_result {
    xb_image_lifecycle_state last_lifecycle_state;
    void *image_handle;
    uint8_t mapped;
    uint8_t bound;
    uint8_t rolled_back;
    uint8_t partially_mapped;
} xb_macho_runtime_image_result;

typedef struct xb_macho_runtime_result {
    xb_macho_runtime_status status;
    xb_macho_runtime_status cause_status;
    xb_macho_runtime_stage failure_stage;
    uint32_t failed_image_index;
    uint32_t rollback_failed_image_index;
    size_t image_count;
    size_t order_count;
    uint32_t dependency_order[XB_MACHO_RUNTIME_MAX_IMAGES];
    size_t validated_count;
    size_t mapped_count;
    size_t partial_map_count;
    size_t bound_count;
    size_t rollback_count;
    size_t rollback_failure_count;
    size_t mapped_after_return_count;
    xb_macho_runtime_image_result images[XB_MACHO_RUNTIME_MAX_IMAGES];
} xb_macho_runtime_result;

/*
 * Executes a bounded, dependency-ordered map-and-bind transaction.
 *
 * 1. Validate input names/edges and plan dependency-first order.
 * 2. Validate every image before the first map callback.
 * 3. Map all images in dependency-first order. A failed map may return a
 *    partial handle, which is tracked and rolled back with prior mappings.
 * 4. Bind all completely mapped images in dependency-first order.
 * 5. On map/bind failure, unmap all owned resources in reverse acquisition
 *    order. Rollback continues even if an individual unmap fails.
 *
 * The function intentionally stops at BOUND. It never calls an entry point,
 * image initializer, Objective-C +load method, or language runtime hook.
 * The caller must serialize access and must not mutate specs/edges in a
 * callback. result is zeroed before validation; on rollback failure, mapped
 * handles that could not be released remain available in result.images[].
 * mapped_count counts complete maps; partial_map_count counts failed map
 * callbacks that returned an owned handle. images[].mapped means the
 * coordinator still owns a resource handle, and partially_mapped distinguishes
 * a handle returned by an incomplete map operation.
 */
xb_macho_runtime_status xb_macho_run_load_transaction(
    const xb_macho_runtime_image_spec *images,
    size_t image_count,
    const xb_dyld_graph_edge *edges,
    size_t edge_count,
    const xb_macho_runtime_ops *ops,
    void *operation_context,
    xb_macho_runtime_result *result);

const char *xb_macho_runtime_status_name(xb_macho_runtime_status status);
const char *xb_macho_runtime_stage_name(xb_macho_runtime_stage stage);

#ifdef __cplusplus
}
#endif

#endif
