#include "macho_runtime_transaction.h"

#include <string.h>

static int xb_runtime_copy_name(char destination[XB_DYLD_GRAPH_NAME_CAPACITY],
                                const char *source) {
    size_t length = 0u;
    if (source == NULL) return 0;
    while (length < XB_DYLD_GRAPH_NAME_CAPACITY && source[length] != '\0')
        ++length;
    if (length == 0u || length >= XB_DYLD_GRAPH_NAME_CAPACITY) return 0;
    memset(destination, 0, XB_DYLD_GRAPH_NAME_CAPACITY);
    memcpy(destination, source, length + 1u);
    return 1;
}

static void xb_runtime_capture_images(
    const xb_image_lifecycle_registry *registry,
    void *const *handles,
    const uint8_t *mapped,
    const uint8_t *bound,
    const uint8_t *rolled_back,
    const uint8_t *partially_mapped,
    xb_macho_runtime_result *result) {
    size_t i;
    result->mapped_after_return_count = 0u;
    for (i = 0u; i < result->image_count; ++i) {
        xb_macho_runtime_image_result *record = &result->images[i];
        record->last_lifecycle_state = registry->images[i].state;
        record->image_handle = (void *)handles[i];
        record->mapped = mapped[i];
        record->bound = bound[i];
        record->rolled_back = rolled_back[i];
        record->partially_mapped = partially_mapped[i];
        if (mapped[i] != 0u) ++result->mapped_after_return_count;
    }
}

static void xb_runtime_rollback(
    const xb_macho_runtime_image_spec *images,
    const xb_macho_runtime_ops *ops,
    void *operation_context,
    const uint32_t *order,
    size_t mapped_order_count,
    void **handles,
    uint8_t *mapped,
    uint8_t *bound,
    uint8_t *rolled_back,
    uint8_t *partially_mapped,
    xb_macho_runtime_result *result) {
    while (mapped_order_count > 0u) {
        uint32_t index = order[--mapped_order_count];
        if (mapped[index] == 0u) continue;
        ++result->rollback_count;
        if (ops->unmap(operation_context, index, &images[index],
                        handles[index]) != 0) {
            mapped[index] = 0u;
            bound[index] = 0u;
            rolled_back[index] = 1u;
            partially_mapped[index] = 0u;
            handles[index] = NULL;
        } else {
            ++result->rollback_failure_count;
            if (result->rollback_failed_image_index == XB_MACHO_RUNTIME_NO_IMAGE)
                result->rollback_failed_image_index = index;
        }
    }
}

static xb_macho_runtime_status xb_runtime_finish_failure(
    xb_macho_runtime_status cause,
    xb_macho_runtime_stage stage,
    uint32_t failed_image,
    const xb_image_lifecycle_registry *registry,
    void *const *handles,
    const uint8_t *mapped,
    const uint8_t *bound,
    const uint8_t *rolled_back,
    const uint8_t *partially_mapped,
    xb_macho_runtime_result *result) {
    result->cause_status = cause;
    result->status = result->rollback_failure_count == 0u
        ? cause : XB_MACHO_RUNTIME_ROLLBACK_FAILED;
    result->failure_stage = result->rollback_failure_count == 0u
        ? stage : XB_MACHO_RUNTIME_STAGE_ROLLBACK;
    result->failed_image_index = failed_image;
    xb_runtime_capture_images(registry, handles, mapped, bound, rolled_back,
                              partially_mapped, result);
    return result->status;
}

xb_macho_runtime_status xb_macho_run_load_transaction(
    const xb_macho_runtime_image_spec *images,
    size_t image_count,
    const xb_dyld_graph_edge *edges,
    size_t edge_count,
    const xb_macho_runtime_ops *ops,
    void *operation_context,
    xb_macho_runtime_result *result) {
    xb_dyld_graph_image graph_images[XB_MACHO_RUNTIME_MAX_IMAGES];
    xb_image_lifecycle_registry lifecycle;
    uint32_t order[XB_MACHO_RUNTIME_MAX_IMAGES];
    size_t order_count = 0u;
    void *handles[XB_MACHO_RUNTIME_MAX_IMAGES];
    uint8_t mapped[XB_MACHO_RUNTIME_MAX_IMAGES];
    uint8_t bound[XB_MACHO_RUNTIME_MAX_IMAGES];
    uint8_t rolled_back[XB_MACHO_RUNTIME_MAX_IMAGES];
    uint8_t partially_mapped[XB_MACHO_RUNTIME_MAX_IMAGES];
    size_t i;

    if (result == NULL) return XB_MACHO_RUNTIME_INVALID_ARGUMENT;
    memset(result, 0, sizeof(*result));
    result->failed_image_index = XB_MACHO_RUNTIME_NO_IMAGE;
    result->rollback_failed_image_index = XB_MACHO_RUNTIME_NO_IMAGE;
    result->status = XB_MACHO_RUNTIME_INVALID_ARGUMENT;
    result->cause_status = XB_MACHO_RUNTIME_INVALID_ARGUMENT;
    result->failure_stage = XB_MACHO_RUNTIME_STAGE_INPUT;

    if (images == NULL || ops == NULL || ops->validate == NULL ||
        ops->map == NULL || ops->bind == NULL || ops->unmap == NULL ||
        (edge_count != 0u && edges == NULL))
        return XB_MACHO_RUNTIME_INVALID_ARGUMENT;
    if (image_count == 0u || image_count > XB_MACHO_RUNTIME_MAX_IMAGES ||
        edge_count > XB_MACHO_RUNTIME_MAX_EDGES) {
        result->status = XB_MACHO_RUNTIME_CAPACITY_EXCEEDED;
        result->cause_status = result->status;
        return result->status;
    }

    result->image_count = image_count;
    memset(graph_images, 0, sizeof(graph_images));
    memset(handles, 0, sizeof(handles));
    memset(mapped, 0, sizeof(mapped));
    memset(bound, 0, sizeof(bound));
    memset(rolled_back, 0, sizeof(rolled_back));
    memset(partially_mapped, 0, sizeof(partially_mapped));
    xb_image_lifecycle_registry_init(&lifecycle);

    for (i = 0u; i < image_count; ++i) {
        uint32_t lifecycle_index = XB_MACHO_RUNTIME_NO_IMAGE;
        if (!xb_runtime_copy_name(graph_images[i].install_name,
                                  images[i].install_name)) {
            result->status = XB_MACHO_RUNTIME_MALFORMED;
            result->cause_status = result->status;
            return result->status;
        }
        if (xb_image_lifecycle_add_image(&lifecycle, images[i].install_name,
                                         &lifecycle_index) !=
                XB_IMAGE_LIFECYCLE_OK ||
            lifecycle_index != (uint32_t)i) {
            result->status = XB_MACHO_RUNTIME_MALFORMED;
            result->cause_status = result->status;
            return result->status;
        }
    }

    if (xb_dyld_plan_initialization_order(
            graph_images, image_count, edges, edge_count,
            order, XB_MACHO_RUNTIME_MAX_IMAGES, &order_count) !=
        XB_DYLD_GRAPH_OK) {
        result->status = XB_MACHO_RUNTIME_DEPENDENCY_GRAPH_ERROR;
        result->cause_status = result->status;
        result->failure_stage = XB_MACHO_RUNTIME_STAGE_GRAPH;
        return result->status;
    }

    for (i = 0u; i < edge_count; ++i) {
        if (xb_image_lifecycle_add_dependency(
                &lifecycle, edges[i].dependent_index,
                edges[i].dependency_index) != XB_IMAGE_LIFECYCLE_OK) {
            result->status = XB_MACHO_RUNTIME_LIFECYCLE_ERROR;
            result->cause_status = result->status;
            result->failure_stage = XB_MACHO_RUNTIME_STAGE_GRAPH;
            return result->status;
        }
    }

    result->order_count = order_count;
    for (i = 0u; i < order_count; ++i)
        result->dependency_order[i] = order[i];

    /* Validate every image before any callback is allowed to map memory. */
    for (i = 0u; i < image_count; ++i) {
        if (ops->validate(operation_context, (uint32_t)i, &images[i]) == 0) {
            result->failure_stage = XB_MACHO_RUNTIME_STAGE_VALIDATE;
            result->failed_image_index = (uint32_t)i;
            result->cause_status = XB_MACHO_RUNTIME_VALIDATION_FAILED;
            result->status = result->cause_status;
            xb_runtime_capture_images(&lifecycle,
                handles, mapped, bound, rolled_back, partially_mapped,
                result);
            return result->status;
        }
        if (xb_image_lifecycle_advance(&lifecycle, (uint32_t)i,
                                       XB_IMAGE_VALIDATED) !=
            XB_IMAGE_LIFECYCLE_OK) {
            result->failure_stage = XB_MACHO_RUNTIME_STAGE_GRAPH;
            result->failed_image_index = (uint32_t)i;
            result->cause_status = XB_MACHO_RUNTIME_LIFECYCLE_ERROR;
            result->status = result->cause_status;
            xb_runtime_capture_images(&lifecycle,
                handles, mapped, bound, rolled_back, partially_mapped,
                result);
            return result->status;
        }
        ++result->validated_count;
    }

    /* Map dependencies before their dependents. */
    for (i = 0u; i < order_count; ++i) {
        uint32_t index = order[i];
        void *handle = NULL;
        int map_outcome = ops->map(
            operation_context, index, &images[index], &handle);

        if (map_outcome != XB_MACHO_RUNTIME_MAP_COMPLETE ||
            handle == NULL) {
            /*
             * A callback that returns a handle on failure may have acquired
             * memory before it discovered the mapping error. Conservatively
             * retain and roll back every such handle, even for an invalid
             * outcome value, so callback contract violations do not leak it.
             */
            if (handle != NULL) {
                handles[index] = handle;
                mapped[index] = 1u;
                partially_mapped[index] = 1u;
                ++result->partial_map_count;
                xb_runtime_rollback(
                    images, ops, operation_context, order, i + 1u,
                    handles, mapped, bound, rolled_back,
                    partially_mapped, result);
            } else {
                xb_runtime_rollback(
                    images, ops, operation_context, order, i,
                    handles, mapped, bound, rolled_back,
                    partially_mapped, result);
            }
            return xb_runtime_finish_failure(
                XB_MACHO_RUNTIME_MAP_FAILED, XB_MACHO_RUNTIME_STAGE_MAP,
                index, &lifecycle, handles, mapped, bound, rolled_back,
                partially_mapped, result);
        }

        handles[index] = handle;
        mapped[index] = 1u;
        ++result->mapped_count;
        if (xb_image_lifecycle_advance(&lifecycle, index, XB_IMAGE_MAPPED) !=
            XB_IMAGE_LIFECYCLE_OK) {
            xb_runtime_rollback(
                images, ops, operation_context, order, i + 1u,
                handles, mapped, bound, rolled_back, partially_mapped, result);
            return xb_runtime_finish_failure(
                XB_MACHO_RUNTIME_LIFECYCLE_ERROR,
                XB_MACHO_RUNTIME_STAGE_MAP, index, &lifecycle,
                handles, mapped, bound, rolled_back, partially_mapped,
                result);
        }
    }

    /* Bind only after every image has a mapping. */
    for (i = 0u; i < order_count; ++i) {
        uint32_t index = order[i];
        if (ops->bind(operation_context, index, &images[index],
                      handles[index]) == 0) {
            xb_runtime_rollback(images, ops, operation_context, order,
                order_count, handles, mapped, bound, rolled_back,
                partially_mapped, result);
            return xb_runtime_finish_failure(
                XB_MACHO_RUNTIME_BIND_FAILED, XB_MACHO_RUNTIME_STAGE_BIND,
                index, &lifecycle, handles,
                mapped, bound, rolled_back, partially_mapped, result);
        }
        bound[index] = 1u;
        ++result->bound_count;
        if (xb_image_lifecycle_advance(&lifecycle, index, XB_IMAGE_BOUND) !=
            XB_IMAGE_LIFECYCLE_OK) {
            xb_runtime_rollback(images, ops, operation_context, order,
                order_count, handles, mapped, bound, rolled_back,
                partially_mapped, result);
            return xb_runtime_finish_failure(
                XB_MACHO_RUNTIME_LIFECYCLE_ERROR,
                XB_MACHO_RUNTIME_STAGE_BIND, index, &lifecycle,
                handles, mapped, bound, rolled_back, partially_mapped,
                result);
        }
    }

    result->status = XB_MACHO_RUNTIME_OK;
    result->cause_status = XB_MACHO_RUNTIME_OK;
    result->failure_stage = XB_MACHO_RUNTIME_STAGE_NONE;
    xb_runtime_capture_images(&lifecycle, handles,
                              mapped, bound, rolled_back,
                              partially_mapped, result);
    return result->status;
}

const char *xb_macho_runtime_status_name(xb_macho_runtime_status status) {
    switch (status) {
    case XB_MACHO_RUNTIME_OK: return "ok";
    case XB_MACHO_RUNTIME_INVALID_ARGUMENT: return "invalid_argument";
    case XB_MACHO_RUNTIME_MALFORMED: return "malformed";
    case XB_MACHO_RUNTIME_CAPACITY_EXCEEDED: return "capacity_exceeded";
    case XB_MACHO_RUNTIME_DEPENDENCY_GRAPH_ERROR: return "dependency_graph_error";
    case XB_MACHO_RUNTIME_LIFECYCLE_ERROR: return "lifecycle_error";
    case XB_MACHO_RUNTIME_VALIDATION_FAILED: return "validation_failed";
    case XB_MACHO_RUNTIME_MAP_FAILED: return "map_failed";
    case XB_MACHO_RUNTIME_BIND_FAILED: return "bind_failed";
    case XB_MACHO_RUNTIME_ROLLBACK_FAILED: return "rollback_failed";
    default: return "unknown";
    }
}

const char *xb_macho_runtime_stage_name(xb_macho_runtime_stage stage) {
    switch (stage) {
    case XB_MACHO_RUNTIME_STAGE_NONE: return "none";
    case XB_MACHO_RUNTIME_STAGE_INPUT: return "input";
    case XB_MACHO_RUNTIME_STAGE_GRAPH: return "graph";
    case XB_MACHO_RUNTIME_STAGE_VALIDATE: return "validate";
    case XB_MACHO_RUNTIME_STAGE_MAP: return "map";
    case XB_MACHO_RUNTIME_STAGE_BIND: return "bind";
    case XB_MACHO_RUNTIME_STAGE_ROLLBACK: return "rollback";
    default: return "unknown";
    }
}
